#include "ui/terminal.h"

#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <poll.h>
#include <string_view>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

namespace sysinfo::ui {

namespace {

volatile sig_atomic_t g_sig_quit = 0;
volatile sig_atomic_t g_sig_resize = 0;

void handle_quit_signal(int /*sig*/) {
    g_sig_quit = 1;
}

void handle_winch_signal(int /*sig*/) {
    g_sig_resize = 1;
}

void write_all(int fd, std::string_view data) {
    std::size_t offset = 0;
    while (offset < data.size()) {
        const ssize_t n = ::write(fd, data.data() + offset, data.size() - offset);
        if (n > 0) {
            offset += static_cast<std::size_t>(n);
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else {
            break;
        }
    }
}

enum class ReadStatus { Ok, Timeout, Quit, Resize, Eof };

ReadStatus read_byte_timeout(int timeout_ms, unsigned char& out) {
    if (g_sig_quit != 0) {
        return ReadStatus::Quit;
    }
    if (g_sig_resize != 0) {
        g_sig_resize = 0;
        return ReadStatus::Resize;
    }

    struct pollfd pfd{};
    pfd.fd = STDIN_FILENO;
    pfd.events = POLLIN;

    const int rc = ::poll(&pfd, 1, timeout_ms);
    if (g_sig_quit != 0) {
        return ReadStatus::Quit;
    }
    if (g_sig_resize != 0) {
        g_sig_resize = 0;
        return ReadStatus::Resize;
    }
    if (rc == 0) {
        return ReadStatus::Timeout;
    }
    if (rc < 0) {
        return ReadStatus::Timeout;
    }
    if ((pfd.revents & (POLLHUP | POLLERR | POLLNVAL)) != 0 && (pfd.revents & POLLIN) == 0) {
        return ReadStatus::Eof;
    }

    const ssize_t n = ::read(STDIN_FILENO, &out, 1);
    if (n == 1) {
        return ReadStatus::Ok;
    }
    if (n == 0) {
        return ReadStatus::Eof;
    }
    if (g_sig_quit != 0) {
        return ReadStatus::Quit;
    }
    if (g_sig_resize != 0) {
        g_sig_resize = 0;
        return ReadStatus::Resize;
    }
    return ReadStatus::Timeout;
}

bool detect_color() {
    const char* no_color = std::getenv("NO_COLOR");
    if (no_color != nullptr && no_color[0] != '\0') {
        return false;
    }
    const char* term = std::getenv("TERM");
    if (term != nullptr && std::string_view(term) == "dumb") {
        return false;
    }
    return true;
}

}  // namespace

struct Terminal::Impl {
    termios orig_termios{};
    bool has_termios = false;
    struct sigaction prev_sigint{};
    struct sigaction prev_sigterm{};
    struct sigaction prev_sigwinch{};
    bool has_sigint = false;
    bool has_sigterm = false;
    bool has_sigwinch = false;
    bool color = true;
};

Terminal::Terminal() : impl_(std::make_unique<Impl>()) {
    g_sig_quit = 0;
    g_sig_resize = 0;
    impl_->color = detect_color();

    if (::tcgetattr(STDIN_FILENO, &impl_->orig_termios) == 0) {
        impl_->has_termios = true;
        termios raw = impl_->orig_termios;
        raw.c_lflag &= ~static_cast<tcflag_t>(ICANON | ECHO);
        raw.c_cc[VMIN] = 0;
        raw.c_cc[VTIME] = 0;
        ::tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
    }

    struct sigaction quit_sa{};
    quit_sa.sa_handler = handle_quit_signal;
    sigemptyset(&quit_sa.sa_mask);
    quit_sa.sa_flags = 0;
    if (::sigaction(SIGINT, &quit_sa, &impl_->prev_sigint) == 0) {
        impl_->has_sigint = true;
    }
    if (::sigaction(SIGTERM, &quit_sa, &impl_->prev_sigterm) == 0) {
        impl_->has_sigterm = true;
    }

    struct sigaction winch_sa{};
    winch_sa.sa_handler = handle_winch_signal;
    sigemptyset(&winch_sa.sa_mask);
    winch_sa.sa_flags = 0;
    if (::sigaction(SIGWINCH, &winch_sa, &impl_->prev_sigwinch) == 0) {
        impl_->has_sigwinch = true;
    }

    write_all(STDOUT_FILENO, "\x1b[?1049h\x1b[?25l");
}

Terminal::~Terminal() {
    if (!impl_) {
        return;
    }

    write_all(STDOUT_FILENO, "\x1b[?25h\x1b[?1049l");

    if (impl_->has_termios) {
        ::tcsetattr(STDIN_FILENO, TCSAFLUSH, &impl_->orig_termios);
    }
    if (impl_->has_sigint) {
        ::sigaction(SIGINT, &impl_->prev_sigint, nullptr);
    }
    if (impl_->has_sigterm) {
        ::sigaction(SIGTERM, &impl_->prev_sigterm, nullptr);
    }
    if (impl_->has_sigwinch) {
        ::sigaction(SIGWINCH, &impl_->prev_sigwinch, nullptr);
    }
}

Size Terminal::size() const {
    struct winsize ws{};
    if (::ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0 && ws.ws_row > 0) {
        return {static_cast<int>(ws.ws_col), static_cast<int>(ws.ws_row)};
    }
    return {};
}

Key Terminal::read_key(int timeout_ms) {
    unsigned char ch = 0;
    const ReadStatus st = read_byte_timeout(timeout_ms, ch);
    switch (st) {
        case ReadStatus::Quit:
        case ReadStatus::Eof:
            return Key::Quit;
        case ReadStatus::Resize:
            return Key::Resize;
        case ReadStatus::Timeout:
            return Key::None;
        case ReadStatus::Ok:
            break;
    }

    if (ch == 's' || ch == 'S') {
        return Key::Save;
    }
    if (ch == 'r' || ch == 'R') {
        return Key::Refresh;
    }
    if (ch == 'q' || ch == 'Q' || ch == 0x03) {
        return Key::Quit;
    }

    if (ch == 0x1b) {
        unsigned char b1 = 0;
        const ReadStatus st1 = read_byte_timeout(50, b1);
        if (st1 == ReadStatus::Timeout) {
            return Key::Quit;  // Bare Escape
        }
        if (st1 == ReadStatus::Quit || st1 == ReadStatus::Eof) {
            return Key::Quit;
        }
        if (st1 == ReadStatus::Resize) {
            return Key::Resize;
        }

        if (b1 == '[') {
            unsigned char b2 = 0;
            if (read_byte_timeout(50, b2) != ReadStatus::Ok) {
                return Key::Other;
            }
            switch (b2) {
                case 'A':
                    return Key::Up;
                case 'B':
                    return Key::Down;
                case 'H':
                    return Key::Home;
                case 'F':
                    return Key::End;
                case '1':
                case '4':
                case '5':
                case '6': {
                    unsigned char b3 = 0;
                    if (read_byte_timeout(50, b3) == ReadStatus::Ok && b3 == '~') {
                        switch (b2) {
                            case '1':
                                return Key::Home;
                            case '4':
                                return Key::End;
                            case '5':
                                return Key::PageUp;
                            case '6':
                                return Key::PageDown;
                            default:
                                break;
                        }
                    }
                    return Key::Other;
                }
                default:
                    return Key::Other;
            }
        }

        if (b1 == 'O') {
            unsigned char b2 = 0;
            if (read_byte_timeout(50, b2) != ReadStatus::Ok) {
                return Key::Other;
            }
            switch (b2) {
                case 'H':
                    return Key::Home;
                case 'F':
                    return Key::End;
                case 'A':
                    return Key::Up;
                case 'B':
                    return Key::Down;
                default:
                    return Key::Other;
            }
        }

        return Key::Other;
    }

    return Key::Other;
}

void Terminal::write(std::string_view data) {
    write_all(STDOUT_FILENO, data);
}

bool Terminal::color() const {
    return impl_->color;
}

}  // namespace sysinfo::ui
