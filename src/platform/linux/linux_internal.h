#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "collect/sources.h"
#include "model/diagnostics.h"
#include "model/report.h"
#include "platform/linux/parsers.h"

namespace sysinfo::linux_src {

linuxp::ReadResult read_file_status(const std::string& path);
std::optional<std::string> read_text_file(const std::string& path);
bool read_binary_file(const std::string& path, std::vector<uint8_t>& out, int& err_out);

ReportHeader read_header();
std::optional<RawSmbios> read_smbios(Diagnostics& diag);
SystemInfo read_system_fallback();
std::vector<BaseboardInfo> read_baseboards_fallback();
BiosInfo read_bios_fallback();
void read_firmware_mode(BiosInfo& bios);
OsInfo read_os();
CpuInfo read_cpu();
MemoryInfo read_memory_totals();
std::vector<Disk> read_disks();
std::vector<Volume> read_volumes();
std::vector<GpuInfo> read_gpus();
std::vector<NetAdapter> read_adapters();

}  // namespace sysinfo::linux_src
