#include "ui/interactive.h"

#include <ctime>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "output/save.h"
#include "render/text_report.h"
#include "ui/terminal.h"
#include "ui/viewer.h"

#ifdef _WIN32
#include "util/win_utf8.h"
#endif

namespace sysinfo::ui {

namespace {

std::tm local_time_now() {
    const std::time_t now = std::time(nullptr);
    std::tm tm_val{};
#ifdef _WIN32
    localtime_s(&tm_val, &now);
#else
    localtime_r(&now, &tm_val);
#endif
    return tm_val;
}

std::string path_to_utf8(const std::filesystem::path& p) {
#ifdef _WIN32
    return sysinfo::wide_to_utf8(p.wstring());
#else
    return p.string();
#endif
}

}  // namespace

int run_interactive(const PlatformSources& sources, const CollectConfig& config) {
    Terminal term;
    ViewState state;
    Size cur_size = term.size();
    SystemReport report;
    std::vector<ReportLine> lines;

    auto draw = [&]() {
        term.write(render_frame(lines, state, cur_size, term.color()));
    };

    auto collect_and_draw = [&]() {
        state.status = "Collecting system information...";
        draw();
        report = collect_report(sources, config);
        lines = render_report(report);
        state.status.clear();
        cur_size = term.size();
        handle_key(Key::Resize, state, lines.size(), cur_size);
        draw();
    };

    collect_and_draw();

    for (;;) {
        const Key key = term.read_key(200);
        const Size new_size = term.size();
        const bool resized = (new_size.cols != cur_size.cols || new_size.rows != cur_size.rows);
        if (resized) {
            cur_size = new_size;
        }

        if (key == Key::None && !resized) {
            continue;
        }

        if (key == Key::Resize || resized) {
            handle_key(Key::Resize, state, lines.size(), cur_size);
        }

        if (key != Key::None && key != Key::Resize) {
            const std::size_t prev_top = state.top;
            const Action action = handle_key(key, state, lines.size(), cur_size);
            if (action == Action::Quit) {
                break;
            }
            if (action == Action::Save) {
                const std::string text = to_plain_text(lines);
                const std::string filename = build_filename(report, local_time_now());
                const auto dirs = default_save_dirs(config.exe_dir);
                const SaveResult res = save_report(text, std::nullopt, dirs, filename);
                if (res.ok) {
                    state.status = "Saved: " + path_to_utf8(res.path);
                } else {
                    state.status = "Save failed: " + res.error;
                }
                draw();
                continue;
            }
            if (action == Action::Refresh) {
                collect_and_draw();
                continue;
            }
            if (state.top != prev_top || !state.status.empty() || resized) {
                if (state.top != prev_top) {
                    state.status.clear();
                }
                draw();
            }
        } else if (resized || key == Key::Resize) {
            draw();
        }
    }

    return 0;
}

}  // namespace sysinfo::ui
