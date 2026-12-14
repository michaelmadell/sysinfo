#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <vector>

#include "model/diagnostics.h"
#include "model/report.h"

namespace sysinfo {

struct RawSmbios {
    std::vector<uint8_t> table;
    uint8_t major = 0;
    uint8_t minor = 0;
};

struct PlatformSources {
    std::function<ReportHeader()> header;
    std::function<std::optional<RawSmbios>(Diagnostics&)> smbios;
    std::function<SystemInfo()> system_fallback;
    std::function<std::vector<BaseboardInfo>()> baseboards_fallback;
    std::function<BiosInfo()> bios_fallback;
    std::function<void(BiosInfo&)> firmware_mode;
    std::function<OsInfo()> os;
    std::function<CpuInfo()> cpu;
    std::function<MemoryInfo()> memory_totals;
    std::function<std::vector<Disk>()> disks;
    std::function<std::vector<Volume>()> volumes;
    std::function<std::vector<GpuInfo>()> gpus;
    std::function<std::vector<NetAdapter>()> adapters;
    std::function<void(SystemReport&, Diagnostics&)> vendor;
};

PlatformSources make_platform_sources();
std::filesystem::path executable_dir();

}  // namespace sysinfo
