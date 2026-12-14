#include "ui/viewer.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>

namespace sysinfo::ui {

namespace {

std::size_t max_top_for(std::size_t line_count, Size size) {
    const std::size_t body = static_cast<std::size_t>(body_rows(size));
    return line_count > body ? (line_count - body) : 0;
}

std::size_t utf8_sequence_length(std::string_view text, std::size_t pos) {
    const auto b = static_cast<std::uint8_t>(text[pos]);
    std::size_t expected = 1;
    if ((b & 0x80u) == 0x00u) {
        expected = 1;
    } else if ((b & 0xE0u) == 0xC0u) {
        expected = 2;
    } else if ((b & 0xF0u) == 0xE0u) {
        expected = 3;
    } else if ((b & 0xF8u) == 0xF0u) {
        expected = 4;
    } else {
        return 1;
    }

    if (pos + expected > text.size()) {
        return 0;  // Incomplete trailing sequence; do not include partial bytes.
    }
    for (std::size_t i = 1; i < expected; ++i) {
        const auto cont = static_cast<std::uint8_t>(text[pos + i]);
        if ((cont & 0xC0u) != 0x80u) {
            return 1;
        }
    }
    return expected;
}

}  // namespace

int body_rows(Size s) {
    return s.rows > 3 ? (s.rows - 2) : 1;
}

Action handle_key(Key key, ViewState& state, std::size_t line_count, Size size) {
    const std::size_t max_top = max_top_for(line_count, size);
    const std::size_t page = static_cast<std::size_t>(body_rows(size));

    if (state.top > max_top) {
        state.top = max_top;
    }

    switch (key) {
        case Key::Save:
            return Action::Save;
        case Key::Refresh:
            return Action::Refresh;
        case Key::Quit:
            return Action::Quit;
        case Key::Up:
            if (state.top > 0) {
                --state.top;
            }
            return Action::None;
        case Key::Down:
            if (state.top < max_top) {
                ++state.top;
            }
            return Action::None;
        case Key::PageUp:
            state.top = state.top > page ? (state.top - page) : 0;
            return Action::None;
        case Key::PageDown:
            if (state.top >= max_top || max_top - state.top <= page) {
                state.top = max_top;
            } else {
                state.top += page;
            }
            return Action::None;
        case Key::Home:
            state.top = 0;
            return Action::None;
        case Key::End:
            state.top = max_top;
            return Action::None;
        case Key::Resize:
        case Key::None:
        case Key::Other:
            return Action::None;
    }
    return Action::None;
}

std::string truncate_utf8(std::string_view text, int cols) {
    if (cols <= 0 || text.empty()) {
        return {};
    }

    int count = 0;
    std::size_t pos = 0;
    while (pos < text.size() && count < cols) {
        const std::size_t len = utf8_sequence_length(text, pos);
        if (len == 0) {
            break;
        }
        pos += len;
        ++count;
    }
    return std::string(text.substr(0, pos));
}

std::string render_frame(const std::vector<ReportLine>& lines,
                         const ViewState& state,
                         Size size,
                         bool color) {
    const int body = body_rows(size);
    const std::size_t max_top = max_top_for(lines.size(), size);
    const std::size_t top = std::min(state.top, max_top);

    std::string out;
    out.reserve(static_cast<std::size_t>(std::max(size.cols, 1)) *
                static_cast<std::size_t>(body + 2) + 256);

    out.append("\x1b[H");

    for (int row = 0; row < body; ++row) {
        const std::size_t idx = top + static_cast<std::size_t>(row);
        if (idx < lines.size()) {
            const std::string text = truncate_utf8(lines[idx].text, size.cols);
            if (color && lines[idx].kind == LineKind::Heading) {
                out.append("\x1b[1;36m");
                out.append(text);
                out.append("\x1b[0m");
            } else if (color && lines[idx].kind == LineKind::Title) {
                out.append("\x1b[1m");
                out.append(text);
                out.append("\x1b[0m");
            } else {
                out.append(text);
            }
        }
        out.append("\x1b[K\r\n");
    }

    std::string status_text;
    if (!state.status.empty()) {
        status_text = state.status;
    } else if (lines.empty()) {
        status_text = "Lines 0-0 of 0";
    } else {
        const std::size_t first = top + 1;
        const std::size_t last = std::min(lines.size(), top + static_cast<std::size_t>(body));
        status_text = "Lines " + std::to_string(first) + "-" + std::to_string(last) + " of " +
                      std::to_string(lines.size());
    }

    const std::string truncated_status = truncate_utf8(status_text, size.cols);
    if (color) {
        out.append("\x1b[7m");
        out.append(truncated_status);
        out.append("\x1b[K\x1b[0m\r\n");
    } else {
        out.append("\x1b[K");
        out.append(truncated_status);
        out.append("\r\n");
    }

    out.append("\x1b[K");
    out.append(truncate_utf8(kFooter, size.cols));
    return out;
}

}  // namespace sysinfo::ui
