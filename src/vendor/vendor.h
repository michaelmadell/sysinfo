#pragma once

#include <filesystem>

#include "model/diagnostics.h"
#include "model/report.h"

namespace sysinfo {

VendorModuleInfo merge_modules(const VendorModuleInfo& cgos, const VendorModuleInfo& eapi);

void collect_vendor(SystemReport& report,
                    Diagnostics& diag,
                    const std::filesystem::path& exe_dir);

}  // namespace sysinfo
