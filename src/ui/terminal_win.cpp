#include "ui/terminal.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <string>

#include "util/win_utf8.h"

namespace sysinfo::ui {

namespace {

std::atomic<bool> g_quit_requested{false};
std::atomic<HANDLE> g_stdout_handle{INVALID_HANDLE_VALUE};
std::atomic<bool> g_vt_active{false};

void write_raw_bytes(HANDLE h, std::string_view data) {
    if (h == INVALID_HANDLE_VALUE || h == nullptr) {
        return;
    }
    std::size_t offset = 0;
    while (offset < data.size()) {
        const DWORD chunk = static_cast<DWORD>(
            std::min<std::size_t>(data.size() - offset, 65536u));
        DWORD written = 0;
        if (!::WriteFile(h, data.data() + offset, chunk, &written, nullptr) || written == 0) {
            break;
        }
        offset += written;
    }
}

BOOL WINAPI console_ctrl_handler(DWORD ctrl_type) {
    switch (ctrl_type) {
        case CTRL_C_EVENT:
        case CTRL_BREAK_EVENT:
            g_quit_requested.store(true, std::memory_order_relaxed);
            return TRUE;
        case CTRL_CLOSE_EVENT:
        case CTRL_LOGOFF_EVENT:
        case CTRL_SHUTDOWN_EVENT:
            g_quit_requested.store(true, std::memory_order_relaxed);
            if (g_vt_active.load(std::memory_order_relaxed)) {
                write_raw_bytes(g_stdout_handle.load(std::memory_order_relaxed),
                                "\x1b[?25h\x1b[?1049l");
            }
            return FALSE;
        default:
            return FALSE;
    }
}

bool env_no_color_set() {
    wchar_t buf[2]{};
    const DWORD len = ::GetEnvironmentVariableW(L"NO_COLOR", buf, 2);
    return len > 0;
}

std::string strip_csi_sequences(std::string_view data) {
    std::string out;
    out.reserve(data.size());
    for (std::size_t i = 0; i < data.size(); ++i) {
        if (data[i] == '\x1b' && i + 1 < data.size() && data[i + 1] == '[') {
            i += 2;
            while (i < data.size()) {
                const auto ch = static_cast<unsigned char>(data[i]);
                if (ch >= 0x40u && ch <= 0x7Eu) {
                    break;
                }
                ++i;
            }
            continue;
        }
        out.push_back(data[i]);
    }
    return out;
}

}  // namespace

struct Terminal::Impl {
    HANDLE in_handle = INVALID_HANDLE_VALUE;
    HANDLE out_handle = INVALID_HANDLE_VALUE;
    DWORD orig_in_mode = 0;
    DWORD orig_out_mode = 0;
    UINT orig_out_cp = 0;
    CONSOLE_CURSOR_INFO orig_cursor_info{};
    bool has_in_mode = false;
    bool has_out_mode = false;
    bool has_cursor_info = false;
    bool ctrl_handler_installed = false;
    bool vt_enabled = false;
    bool color = false;
};

Terminal::Terminal() : impl_(std::make_unique<Impl>()) {
    g_quit_requested.store(false, std::memory_order_relaxed);

    impl_->in_handle = ::GetStdHandle(STD_INPUT_HANDLE);
    impl_->out_handle = ::GetStdHandle(STD_OUTPUT_HANDLE);

    impl_->orig_out_cp = ::GetConsoleOutputCP();
    ::SetConsoleOutputCP(CP_UTF8);

    if (impl_->in_handle != INVALID_HANDLE_VALUE && impl_->in_handle != nullptr) {
        if (::GetConsoleMode(impl_->in_handle, &impl_->orig_in_mode) != 0) {
            impl_->has_in_mode = true;
            DWORD raw_in = impl_->orig_in_mode;
            raw_in &= ~static_cast<DWORD>(ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT);
            raw_in |= static_cast<DWORD>(ENABLE_WINDOW_INPUT | ENABLE_PROCESSED_INPUT);
            ::SetConsoleMode(impl_->in_handle, raw_in);
        }
    }

    if (impl_->out_handle != INVALID_HANDLE_VALUE && impl_->out_handle != nullptr) {
        if (::GetConsoleMode(impl_->out_handle, &impl_->orig_out_mode) != 0) {
            impl_->has_out_mode = true;
            const DWORD vt_mode = impl_->orig_out_mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING;
            if (::SetConsoleMode(impl_->out_handle, vt_mode) != 0) {
                impl_->vt_enabled = true;
                impl_->color = !env_no_color_set();
            }
        }
    }

    g_stdout_handle.store(impl_->out_handle, std::memory_order_relaxed);
    g_vt_active.store(impl_->vt_enabled, std::memory_order_relaxed);
    if (::SetConsoleCtrlHandler(console_ctrl_handler, TRUE) != 0) {
        impl_->ctrl_handler_installed = true;
    }

    if (impl_->vt_enabled) {
        write_raw_bytes(impl_->out_handle, "\x1b[?1049h\x1b[?25l");
    } else if (impl_->out_handle != INVALID_HANDLE_VALUE && impl_->out_handle != nullptr) {
        if (::GetConsoleCursorInfo(impl_->out_handle, &impl_->orig_cursor_info) != 0) {
            impl_->has_cursor_info = true;
            CONSOLE_CURSOR_INFO hidden = impl_->orig_cursor_info;
            hidden.bVisible = FALSE;
            ::SetConsoleCursorInfo(impl_->out_handle, &hidden);
        }
    }
}

Terminal::~Terminal() {
    if (!impl_) {
        return;
    }

    if (impl_->vt_enabled) {
        write_raw_bytes(impl_->out_handle, "\x1b[?25h\x1b[?1049l");
    } else if (impl_->has_cursor_info && impl_->out_handle != INVALID_HANDLE_VALUE) {
        ::SetConsoleCursorInfo(impl_->out_handle, &impl_->orig_cursor_info);
    }

    g_vt_active.store(false, std::memory_order_relaxed);
    g_stdout_handle.store(INVALID_HANDLE_VALUE, std::memory_order_relaxed);

    if (impl_->ctrl_handler_installed) {
        ::SetConsoleCtrlHandler(console_ctrl_handler, FALSE);
    }

    if (impl_->has_in_mode && impl_->in_handle != INVALID_HANDLE_VALUE) {
        ::SetConsoleMode(impl_->in_handle, impl_->orig_in_mode);
    }
    if (impl_->has_out_mode && impl_->out_handle != INVALID_HANDLE_VALUE) {
        ::SetConsoleMode(impl_->out_handle, impl_->orig_out_mode);
    }
    if (impl_->orig_out_cp != 0) {
        ::SetConsoleOutputCP(impl_->orig_out_cp);
    }
}

Size Terminal::size() const {
    if (impl_->out_handle == INVALID_HANDLE_VALUE || impl_->out_handle == nullptr) {
        return {};
    }
    CONSOLE_SCREEN_BUFFER_INFO csbi{};
    if (::GetConsoleScreenBufferInfo(impl_->out_handle, &csbi) == 0) {
        return {};
    }
    const int cols = static_cast<int>(csbi.srWindow.Right - csbi.srWindow.Left + 1);
    const int rows = static_cast<int>(csbi.srWindow.Bottom - csbi.srWindow.Top + 1);
    return {cols > 0 ? cols : 80, rows > 0 ? rows : 25};
}

Key Terminal::read_key(int timeout_ms) {
    if (g_quit_requested.load(std::memory_order_relaxed)) {
        return Key::Quit;
    }
    if (impl_->in_handle == INVALID_HANDLE_VALUE || impl_->in_handle == nullptr) {
        return Key::None;
    }

    const ULONGLONG deadline =
        ::GetTickCount64() + static_cast<ULONGLONG>(timeout_ms > 0 ? timeout_ms : 0);

    for (;;) {
        if (g_quit_requested.load(std::memory_order_relaxed)) {
            return Key::Quit;
        }

        const ULONGLONG now = ::GetTickCount64();
        const DWORD wait_ms = (now >= deadline) ? 0u : static_cast<DWORD>(deadline - now);

        const DWORD wait_res = ::WaitForSingleObject(impl_->in_handle, wait_ms);
        if (g_quit_requested.load(std::memory_order_relaxed)) {
            return Key::Quit;
        }
        if (wait_res == WAIT_TIMEOUT) {
            return Key::None;
        }
        if (wait_res != WAIT_OBJECT_0) {
            return Key::None;
        }

        INPUT_RECORD rec{};
        DWORD count = 0;
        if (::ReadConsoleInputW(impl_->in_handle, &rec, 1, &count) == 0 || count == 0) {
            return Key::None;
        }

        if (rec.EventType == WINDOW_BUFFER_SIZE_EVENT) {
            return Key::Resize;
        }
        if (rec.EventType != KEY_EVENT || rec.Event.KeyEvent.bKeyDown == 0) {
            continue;
        }

        const WORD vk = rec.Event.KeyEvent.wVirtualKeyCode;
        switch (vk) {
            case VK_UP:
                return Key::Up;
            case VK_DOWN:
                return Key::Down;
            case VK_PRIOR:
                return Key::PageUp;
            case VK_NEXT:
                return Key::PageDown;
            case VK_HOME:
                return Key::Home;
            case VK_END:
                return Key::End;
            case VK_ESCAPE:
                return Key::Quit;
            default:
                break;
        }

        const WCHAR ch = rec.Event.KeyEvent.uChar.UnicodeChar;
        if (ch == L's' || ch == L'S') {
            return Key::Save;
        }
        if (ch == L'r' || ch == L'R') {
            return Key::Refresh;
        }
        if (ch == L'q' || ch == L'Q' || ch == 0x03) {
            return Key::Quit;
        }
        if (ch != 0) {
            return Key::Other;
        }
    }
}

void Terminal::write(std::string_view data) {
    if (impl_->out_handle == INVALID_HANDLE_VALUE || impl_->out_handle == nullptr) {
        return;
    }
    if (impl_->vt_enabled) {
        write_raw_bytes(impl_->out_handle, data);
        return;
    }

    CONSOLE_SCREEN_BUFFER_INFO csbi{};
    if (::GetConsoleScreenBufferInfo(impl_->out_handle, &csbi) != 0) {
        const COORD origin{csbi.srWindow.Left, csbi.srWindow.Top};
        const DWORD width =
            static_cast<DWORD>(std::max<int>(1, csbi.srWindow.Right - csbi.srWindow.Left + 1));
        const DWORD height =
            static_cast<DWORD>(std::max<int>(1, csbi.srWindow.Bottom - csbi.srWindow.Top + 1));
        DWORD written = 0;
        ::FillConsoleOutputCharacterW(impl_->out_handle, L' ', width * height, origin, &written);
        ::SetConsoleCursorPosition(impl_->out_handle, origin);
    }

    const std::string plain = strip_csi_sequences(data);
    const std::wstring wide = sysinfo::utf8_to_wide(plain);
    std::size_t offset = 0;
    while (offset < wide.size()) {
        const DWORD chunk = static_cast<DWORD>(
            std::min<std::size_t>(wide.size() - offset, 32768u));
        DWORD written = 0;
        if (::WriteConsoleW(impl_->out_handle, wide.data() + offset, chunk, &written, nullptr) == 0 ||
            written == 0) {
            break;
        }
        offset += written;
    }
}

bool Terminal::color() const {
    return impl_->color;
}

}  // namespace sysinfo::ui
