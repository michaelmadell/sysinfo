#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "render/text_report.h"

namespace sysinfo::ui {

enum class Key {
    None,
    Up,
    Down,
    PageUp,
    PageDown,
    Home,
    End,
    Save,
    Refresh,
    Quit,
    Resize,
    Other,
};

enum class Action {
    None,
    Save,
    Refresh,
    Quit,
};

struct Size {
    int cols = 80;
    int rows = 25;
};

struct ViewState {
    std::size_t top = 0;
    std::string status;
};

constexpr const char* kFooter =
    "[S] Save  [R] Refresh  [Q] Quit   Up/Down PgUp/PgDn Home/End: scroll";

int body_rows(Size s);
Action handle_key(Key key, ViewState& state, std::size_t line_count, Size size);
std::string truncate_utf8(std::string_view text, int cols);
std::string render_frame(const std::vector<ReportLine>& lines,
                         const ViewState& state,
                         Size size,
                         bool color);

}  // namespace sysinfo::ui
