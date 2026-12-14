#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "model/report.h"

namespace sysinfo::linuxp {

std::map<std::string, std::string> parse_os_release(std::string_view text);

std::optional<uint64_t> meminfo_kb(std::string_view text, std::string_view key);

struct CpuinfoSummary {
    std::string vendor;
    std::string model_name;
    std::set<std::pair<int, int>> cores;
    std::set<int> packages;
    int logical = 0;
};

CpuinfoSummary parse_cpuinfo(std::string_view text);

struct MountEntry {
    std::string device;
    std::string mount;
    std::string fstype;
};

std::vector<MountEntry> parse_mounts(std::string_view text);

std::optional<uint64_t> parse_uptime_seconds(std::string_view text);

struct CacheEntry {
    int level = 0;
    std::string type;
    uint64_t size_kb = 0;
    std::string shared_cpu_list;
};

std::map<int, uint64_t> sum_caches(const std::vector<CacheEntry>& entries);

std::string classify_block_bus(std::string_view devname,
                               std::string_view resolved_sys_path,
                               std::string_view mmc_type);

bool skip_block_device(std::string_view devname);

std::optional<bool> parse_secure_boot_efivar(std::span<const uint8_t> data);

std::string pci_vendor_name(uint16_t id);

enum class ReadStatus { Ok, NotFound, PermissionDenied, Error };

struct ReadResult {
    ReadStatus status = ReadStatus::NotFound;
    std::string data;
};

using FileReader = std::function<ReadResult(const std::string& path)>;

SystemInfo read_dmi_sysfs_system(const FileReader& reader,
                                 const std::string& dir = "/sys/class/dmi/id");
std::vector<BaseboardInfo> read_dmi_sysfs_board(const FileReader& reader,
                                                const std::string& dir = "/sys/class/dmi/id");
BiosInfo read_dmi_sysfs_bios(const FileReader& reader,
                             const std::string& dir = "/sys/class/dmi/id");

}  // namespace sysinfo::linuxp
