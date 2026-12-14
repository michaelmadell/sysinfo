#include "platform/linux/linux_internal.h"

#include <fcntl.h>
#include <sys/utsname.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "collect/cpuid.h"
#include "platform/linux/parsers.h"
#include "smbios/parser.h"
#include "util/format.h"
#include "util/strings.h"

namespace sysinfo::linux_src {
namespace {

constexpr const char* kSmbiosEntryPointPath = "/sys/firmware/dmi/tables/smbios_entry_point";
constexpr const char* kSmbiosDmiTablePath = "/sys/firmware/dmi/tables/DMI";
constexpr const char* kSecureBootEfivarPath =
    "/sys/firmware/efi/efivars/SecureBoot-8be4df61-93ca-11d2-aa0d-00e098032b8c";

std::string_view trim_sv(std::string_view sv) {
    const auto first = sv.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos) {
        return {};
    }
    const auto last = sv.find_last_not_of(" \t\r\n");
    return sv.substr(first, last - first + 1);
}

template <typename Int>
std::optional<Int> parse_int_sv(std::string_view sv) {
    const std::string_view t = trim_sv(sv);
    if (t.empty()) {
        return std::nullopt;
    }
    Int val{};
    const auto [ptr, ec] = std::from_chars(t.data(), t.data() + t.size(), val);
    if (ec != std::errc{} || ptr != t.data() + t.size()) {
        return std::nullopt;
    }
    return val;
}

bool is_prefixed_digits(std::string_view name, std::string_view prefix) {
    if (name.size() <= prefix.size() || !name.starts_with(prefix)) {
        return false;
    }
    for (std::size_t i = prefix.size(); i < name.size(); ++i) {
        if (name[i] < '0' || name[i] > '9') {
            return false;
        }
    }
    return true;
}

std::optional<uint64_t> parse_cache_size_kb(std::string_view text) {
    std::string_view t = trim_sv(text);
    if (t.empty()) {
        return std::nullopt;
    }
    uint64_t mult = 1;
    const char suffix = t.back();
    if (suffix == 'K' || suffix == 'k') {
        t.remove_suffix(1);
        mult = 1;
    } else if (suffix == 'M' || suffix == 'm') {
        t.remove_suffix(1);
        mult = 1024;
    } else if (suffix == 'G' || suffix == 'g') {
        t.remove_suffix(1);
        mult = 1024ULL * 1024ULL;
    } else if (suffix == 'B' || suffix == 'b') {
        t.remove_suffix(1);
        const auto bytes = parse_int_sv<uint64_t>(t);
        if (!bytes.has_value()) {
            return std::nullopt;
        }
        return *bytes / 1024ULL;
    }
    const auto val = parse_int_sv<uint64_t>(t);
    if (!val.has_value()) {
        return std::nullopt;
    }
    return *val * mult;
}

std::optional<uint32_t> read_khz_as_mhz(const std::string& path) {
    const auto text = read_text_file(path);
    if (!text.has_value()) {
        return std::nullopt;
    }
    const auto khz = parse_int_sv<uint64_t>(*text);
    if (!khz.has_value() || *khz == 0) {
        return std::nullopt;
    }
    return static_cast<uint32_t>(*khz / 1000ULL);
}

}  // namespace

bool read_binary_file(const std::string& path, std::vector<uint8_t>& out, int& err_out) {
    out.clear();
    err_out = 0;

    const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        err_out = errno;
        return false;
    }

    uint8_t buf[4096];
    while (true) {
        const ssize_t n = ::read(fd, buf, sizeof(buf));
        if (n > 0) {
            out.insert(out.end(), buf, buf + n);
        } else if (n == 0) {
            break;
        } else {
            if (errno == EINTR) {
                continue;
            }
            err_out = errno;
            ::close(fd);
            out.clear();
            return false;
        }
    }

    ::close(fd);
    return true;
}

linuxp::ReadResult read_file_status(const std::string& path) {
    std::vector<uint8_t> bytes;
    int err = 0;
    if (!read_binary_file(path, bytes, err)) {
        if (err == ENOENT || err == ENOTDIR) {
            return {linuxp::ReadStatus::NotFound, {}};
        }
        if (err == EACCES || err == EPERM) {
            return {linuxp::ReadStatus::PermissionDenied, {}};
        }
        return {linuxp::ReadStatus::Error, {}};
    }
    std::string text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    return {linuxp::ReadStatus::Ok, std::move(text)};
}

std::optional<std::string> read_text_file(const std::string& path) {
    const linuxp::ReadResult res = read_file_status(path);
    if (res.status != linuxp::ReadStatus::Ok) {
        return std::nullopt;
    }
    return res.data;
}

ReportHeader read_header() {
    ReportHeader h;
    std::array<char, 256> buf{};
    if (::gethostname(buf.data(), buf.size() - 1) == 0) {
        buf.back() = '\0';
        h.hostname = Field::clean(buf.data());
    } else {
        h.hostname = Field::na("not reported");
    }
    h.elevated = (::geteuid() == 0) ? Field::of("yes") : Field::of("no");
    return h;
}

std::optional<RawSmbios> read_smbios(Diagnostics& diag) {
    std::vector<uint8_t> ep_bytes;
    int err = 0;
    if (!read_binary_file(kSmbiosEntryPointPath, ep_bytes, err)) {
        if (err == EACCES || err == EPERM) {
            diag.add("SMBIOS", "requires root (using /sys/class/dmi/id)");
        } else if (err == ENOENT || err == ENOTDIR) {
            diag.add("SMBIOS", "not available (no SMBIOS table)");
        } else {
            diag.add("SMBIOS", std::string("not available (") + std::strerror(err) + ")");
        }
        return std::nullopt;
    }

    std::vector<uint8_t> dmi_bytes;
    if (!read_binary_file(kSmbiosDmiTablePath, dmi_bytes, err)) {
        if (err == EACCES || err == EPERM) {
            diag.add("SMBIOS", "requires root (using /sys/class/dmi/id)");
        } else if (err == ENOENT || err == ENOTDIR) {
            diag.add("SMBIOS", "not available (no SMBIOS table)");
        } else {
            diag.add("SMBIOS", std::string("not available (") + std::strerror(err) + ")");
        }
        return std::nullopt;
    }

    const auto version = smbios::parse_entry_point(ep_bytes);
    if (!version.has_value() || dmi_bytes.empty()) {
        diag.add("SMBIOS", "invalid SMBIOS entry point");
        return std::nullopt;
    }

    RawSmbios raw;
    raw.table = std::move(dmi_bytes);
    raw.major = version->first;
    raw.minor = version->second;
    return raw;
}

SystemInfo read_system_fallback() {
    return linuxp::read_dmi_sysfs_system(read_file_status);
}

std::vector<BaseboardInfo> read_baseboards_fallback() {
    return linuxp::read_dmi_sysfs_board(read_file_status);
}

BiosInfo read_bios_fallback() {
    return linuxp::read_dmi_sysfs_bios(read_file_status);
}

void read_firmware_mode(BiosInfo& bios) {
    std::error_code ec;
    const bool is_uefi = std::filesystem::exists("/sys/firmware/efi", ec);
    if (is_uefi) {
        bios.boot_mode = Field::of("UEFI");
        std::vector<uint8_t> data;
        int err = 0;
        if (read_binary_file(kSecureBootEfivarPath, data, err)) {
            if (const auto sb = linuxp::parse_secure_boot_efivar(data); sb.has_value()) {
                bios.secure_boot = *sb ? Field::of("enabled") : Field::of("disabled");
            } else {
                bios.secure_boot = Field::na("not reported");
            }
        } else if (err == EACCES || err == EPERM) {
            bios.secure_boot = Field::na("requires root");
        } else {
            bios.secure_boot = Field::na("not reported");
        }
    } else {
        bios.boot_mode = Field::of("Legacy BIOS");
        bios.secure_boot = Field::na("not reported");
    }
}

OsInfo read_os() {
    OsInfo os;

    auto os_rel_text = read_text_file("/etc/os-release");
    if (!os_rel_text.has_value()) {
        os_rel_text = read_text_file("/usr/lib/os-release");
    }
    if (os_rel_text.has_value()) {
        const auto kv = linuxp::parse_os_release(*os_rel_text);
        if (const auto it = kv.find("PRETTY_NAME"); it != kv.end() && !it->second.empty()) {
            os.name = Field::clean(it->second);
        } else {
            std::string combined;
            if (const auto name_it = kv.find("NAME"); name_it != kv.end()) {
                combined = name_it->second;
            }
            if (const auto ver_it = kv.find("VERSION"); ver_it != kv.end() && !ver_it->second.empty()) {
                if (!combined.empty()) {
                    combined.push_back(' ');
                }
                combined.append(ver_it->second);
            }
            if (!combined.empty()) {
                os.name = Field::clean(combined);
            }
        }
        if (const auto it = kv.find("VERSION_ID"); it != kv.end() && !it->second.empty()) {
            os.version = Field::clean(it->second);
        }
    }

    struct utsname u {};
    if (::uname(&u) == 0) {
        if (!os.name.ok()) {
            os.name = Field::clean(u.sysname);
        }
        std::string kernel = clean_string(u.release);
        const std::string kver = clean_string(u.version);
        if (!kver.empty()) {
            if (!kernel.empty()) {
                kernel.push_back(' ');
            }
            kernel.append(kver);
        }
        os.kernel = Field::clean(kernel);
        os.architecture = Field::clean(u.machine);
    }

    if (const auto uptime_text = read_text_file("/proc/uptime"); uptime_text.has_value()) {
        if (const auto secs = linuxp::parse_uptime_seconds(*uptime_text); secs.has_value()) {
            os.uptime = Field::of(format_duration(*secs));
        }
    }

    return os;
}

CpuInfo read_cpu() {
    CpuInfo cpu;

    const CpuidInfo cpuid = read_cpuid();
    if (cpuid.valid) {
        cpu.vendor = Field::clean(cpuid.vendor);
        cpu.brand = Field::clean(cpuid.brand);
        cpu.family_model_stepping = Field::of(
            "Family " + std::to_string(cpuid.family) +
            ", Model " + std::to_string(cpuid.model) +
            ", Stepping " + std::to_string(cpuid.stepping));
        if (!cpuid.features.empty()) {
            std::string feats;
            for (std::size_t i = 0; i < cpuid.features.size(); ++i) {
                if (i > 0) {
                    feats.append(", ");
                }
                feats.append(cpuid.features[i]);
            }
            cpu.features = Field::of(std::move(feats));
        }
    }

    if (const auto cpuinfo_text = read_text_file("/proc/cpuinfo"); cpuinfo_text.has_value()) {
        const auto ci = linuxp::parse_cpuinfo(*cpuinfo_text);
        if (!cpu.vendor.ok() && !ci.vendor.empty()) {
            cpu.vendor = Field::clean(ci.vendor);
        }
        if (!cpu.brand.ok() && !ci.model_name.empty()) {
            cpu.brand = Field::clean(ci.model_name);
        }
        if (!ci.cores.empty()) {
            cpu.physical_cores = Field::of(std::to_string(ci.cores.size()));
        }
        if (ci.logical > 0) {
            cpu.logical_processors = Field::of(std::to_string(ci.logical));
        }
        if (!ci.packages.empty()) {
            cpu.sockets = Field::of(std::to_string(ci.packages.size()));
        }
    }

    if (!cpu.logical_processors.ok()) {
        const long nproc = ::sysconf(_SC_NPROCESSORS_ONLN);
        if (nproc > 0) {
            cpu.logical_processors = Field::of(std::to_string(nproc));
        }
    }

    if (const auto base_mhz =
            read_khz_as_mhz("/sys/devices/system/cpu/cpu0/cpufreq/base_frequency");
        base_mhz.has_value()) {
        cpu.base_clock = Field::of(format_mhz(*base_mhz));
    }
    if (const auto max_mhz =
            read_khz_as_mhz("/sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq");
        max_mhz.has_value()) {
        cpu.max_clock = Field::of(format_mhz(*max_mhz));
    }

    std::vector<linuxp::CacheEntry> cache_entries;
    std::error_code ec;
    const std::filesystem::path cpu_root("/sys/devices/system/cpu");
    if (std::filesystem::exists(cpu_root, ec)) {
        for (const auto& cpu_dir : std::filesystem::directory_iterator(cpu_root, ec)) {
            if (ec) {
                break;
            }
            const std::string cpu_name = cpu_dir.path().filename().string();
            if (!is_prefixed_digits(cpu_name, "cpu")) {
                continue;
            }
            const std::filesystem::path cache_dir = cpu_dir.path() / "cache";
            std::error_code cache_ec;
            if (!std::filesystem::is_directory(cache_dir, cache_ec)) {
                continue;
            }
            for (const auto& idx_dir : std::filesystem::directory_iterator(cache_dir, cache_ec)) {
                if (cache_ec) {
                    break;
                }
                const std::string idx_name = idx_dir.path().filename().string();
                if (!is_prefixed_digits(idx_name, "index")) {
                    continue;
                }
                const auto level_text = read_text_file((idx_dir.path() / "level").string());
                const auto type_text = read_text_file((idx_dir.path() / "type").string());
                const auto size_text = read_text_file((idx_dir.path() / "size").string());
                const auto shared_text =
                    read_text_file((idx_dir.path() / "shared_cpu_list").string());
                if (!level_text.has_value() || !size_text.has_value()) {
                    continue;
                }
                const auto level = parse_int_sv<int>(*level_text);
                const auto size_kb = parse_cache_size_kb(*size_text);
                if (!level.has_value() || !size_kb.has_value() || *size_kb == 0) {
                    continue;
                }
                linuxp::CacheEntry entry;
                entry.level = *level;
                entry.type = type_text.has_value() ? std::string(trim_sv(*type_text)) : "";
                entry.size_kb = *size_kb;
                entry.shared_cpu_list =
                    shared_text.has_value() ? std::string(trim_sv(*shared_text)) : cpu_name;
                cache_entries.push_back(std::move(entry));
            }
        }
    }

    const auto summed = linuxp::sum_caches(cache_entries);
    if (const auto it = summed.find(1); it != summed.end() && it->second > 0) {
        cpu.l1_cache = Field::of(format_bytes_iec(it->second * 1024ULL));
    }
    if (const auto it = summed.find(2); it != summed.end() && it->second > 0) {
        cpu.l2_cache = Field::of(format_bytes_iec(it->second * 1024ULL));
    }
    if (const auto it = summed.find(3); it != summed.end() && it->second > 0) {
        cpu.l3_cache = Field::of(format_bytes_iec(it->second * 1024ULL));
    }

    return cpu;
}

MemoryInfo read_memory_totals() {
    MemoryInfo mem;
    if (const auto text = read_text_file("/proc/meminfo"); text.has_value()) {
        if (const auto total_kb = linuxp::meminfo_kb(*text, "MemTotal"); total_kb.has_value()) {
            mem.total = Field::of(format_bytes_iec(*total_kb * 1024ULL));
        }
        if (const auto avail_kb = linuxp::meminfo_kb(*text, "MemAvailable"); avail_kb.has_value()) {
            mem.available = Field::of(format_bytes_iec(*avail_kb * 1024ULL));
        }
    }
    return mem;
}

}  // namespace sysinfo::linux_src
