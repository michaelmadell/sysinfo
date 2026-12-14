#pragma once

#include <optional>
#include <string>
#include <vector>

namespace sysinfo {

enum class Mode { Interactive, Print, Save, Help, Version };

struct Options {
    Mode mode = Mode::Interactive;
    std::optional<std::string> save_path;
};

struct ParseResult {
    std::optional<Options> options;
    std::string error;
};

ParseResult parse_args(const std::vector<std::string>& args);  // args exclude argv[0]
std::string help_text();
std::string version_line();  // "sysinfo 0.1.0 (<hash>)"

}  // namespace sysinfo
