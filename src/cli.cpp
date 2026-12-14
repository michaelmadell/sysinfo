#include "cli.h"

#include "build_info.h"
#include "version.h"

namespace sysinfo {

ParseResult parse_args(const std::vector<std::string>& args) {
    bool has_print = false;
    bool has_save = false;
    bool has_help = false;
    bool has_version = false;
    std::optional<std::string> save_path;

    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string& arg = args[i];
        if (arg == "-h" || arg == "--help") {
            has_help = true;
        } else if (arg == "--version") {
            has_version = true;
        } else if (arg == "--print") {
            has_print = true;
        } else if (arg == "--save") {
            if (has_save) {
                return {std::nullopt, "Duplicate option: --save"};
            }
            has_save = true;
            if (i + 1 < args.size() && !args[i + 1].empty() && args[i + 1][0] != '-') {
                save_path = args[i + 1];
                ++i;
            }
        } else if (!arg.empty() && arg[0] == '-') {
            return {std::nullopt, "Unknown option: " + arg};
        } else {
            return {std::nullopt, "Unexpected argument: " + arg};
        }
    }

    if (has_help) {
        return {Options{Mode::Help, std::nullopt}, ""};
    }
    if (has_version) {
        return {Options{Mode::Version, std::nullopt}, ""};
    }
    if (has_print && has_save) {
        return {std::nullopt, "Options --print and --save are mutually exclusive"};
    }
    if (has_print) {
        return {Options{Mode::Print, std::nullopt}, ""};
    }
    if (has_save) {
        return {Options{Mode::Save, save_path}, ""};
    }
    return {Options{Mode::Interactive, std::nullopt}, ""};
}

std::string help_text() {
    return
        "Usage: sysinfo [OPTIONS]\n"
        "\n"
        "Collect and display system, hardware, and module information.\n"
        "\n"
        "Options:\n"
        "  (no flags)      Open interactive scrollable viewer\n"
        "  --print         Print report to stdout and exit\n"
        "  --save [PATH]   Save report to PATH (or default directory) and exit\n"
        "  -h, --help      Show this help message and exit\n"
        "  --version       Show version information and exit\n";
}

std::string version_line() {
    return std::string("sysinfo ") + SYSINFO_VERSION + " (" + SYSINFO_GIT_HASH + ")";
}

}  // namespace sysinfo
