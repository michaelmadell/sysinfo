#pragma once

#include <optional>
#include <vector>

#include "collect/sources.h"

namespace sysinfo::win {

ReportHeader read_header();
std::optional<RawSmbios> read_smbios(Diagnostics& diag);
void read_firmware_mode(BiosInfo& bios);
OsInfo read_os();
CpuInfo read_cpu();
MemoryInfo read_memory_totals();
std::vector<Disk> read_disks();
std::vector<Volume> read_volumes();
std::vector<GpuInfo> read_gpus();
std::vector<NetAdapter> read_adapters();

}  // namespace sysinfo::win
