#include "util/format.h"

#include <cstddef>
#include <cstdio>

namespace sysinfo {
namespace {

template <std::size_t N>
std::string format_scaled_bytes(uint64_t bytes, double base, const char* const (&units)[N]) {
    if (bytes < static_cast<uint64_t>(base)) {
        return std::to_string(bytes) + " B";
    }
    double val = static_cast<double>(bytes);
    std::size_t idx = 0;
    while (val >= base && idx + 1 < N) {
        val /= base;
        ++idx;
    }
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.1f %s", val, units[idx]);
    return std::string(buf);
}

}  // namespace

std::string format_bytes_iec(uint64_t bytes) {
    static constexpr const char* kUnits[] = {"B", "KiB", "MiB", "GiB", "TiB", "PiB", "EiB"};
    return format_scaled_bytes(bytes, 1024.0, kUnits);
}

std::string format_bytes_si(uint64_t bytes) {
    static constexpr const char* kUnits[] = {"B", "KB", "MB", "GB", "TB", "PB", "EB"};
    return format_scaled_bytes(bytes, 1000.0, kUnits);
}

std::string format_mhz(uint32_t mhz) {
    if (mhz < 1000) {
        return std::to_string(mhz) + " MHz";
    }
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.2f GHz", static_cast<double>(mhz) / 1000.0);
    return std::string(buf);
}

std::string format_duration(uint64_t seconds) {
    const unsigned long long days = seconds / 86400;
    const unsigned long long rem = seconds % 86400;
    const unsigned long long hours = rem / 3600;
    const unsigned long long mins = (rem % 3600) / 60;
    const unsigned long long secs = rem % 60;
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%llud %02llu:%02llu:%02llu", days, hours, mins, secs);
    return std::string(buf);
}

std::string pci_vendor_name(uint16_t id) {
    switch (id) {
        case 0x8086:
            return "Intel";
        case 0x1002:
            return "AMD";
        case 0x10de:
            return "NVIDIA";
        case 0x1a03:
            return "ASPEED";
        case 0x102b:
            return "Matrox";
        case 0x15ad:
            return "VMware";
        case 0x1234:
            return "QEMU";
        case 0x1414:
            return "Microsoft";
        default: {
            char buf[16];
            std::snprintf(buf, sizeof(buf), "0x%04x", static_cast<unsigned int>(id));
            return std::string(buf);
        }
    }
}

}  // namespace sysinfo
