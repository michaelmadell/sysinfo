#pragma once

#include <ctime>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "model/report.h"

namespace sysinfo {

Field best_serial(const SystemReport& report);
std::string build_filename(const SystemReport& report, const std::tm& local_time);
std::vector<std::filesystem::path> default_save_dirs(const std::filesystem::path& exe_dir);

struct SaveResult {
    bool ok = false;
    std::filesystem::path path;
    std::string error;
};

SaveResult save_report(const std::string& text,
                       const std::optional<std::string>& target,
                       const std::vector<std::filesystem::path>& dirs,
                       const std::string& filename);

}  // namespace sysinfo
