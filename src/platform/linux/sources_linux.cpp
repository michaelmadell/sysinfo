#include "collect/sources.h"

#include <unistd.h>

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

#include "platform/linux/linux_internal.h"
#include "vendor/vendor.h"

namespace sysinfo {

PlatformSources make_platform_sources() {
    PlatformSources src;
    src.header = linux_src::read_header;
    src.smbios = linux_src::read_smbios;
    src.system_fallback = linux_src::read_system_fallback;
    src.baseboards_fallback = linux_src::read_baseboards_fallback;
    src.bios_fallback = linux_src::read_bios_fallback;
    src.firmware_mode = linux_src::read_firmware_mode;
    src.os = linux_src::read_os;
    src.cpu = linux_src::read_cpu;
    src.memory_totals = linux_src::read_memory_totals;
    src.disks = linux_src::read_disks;
    src.volumes = linux_src::read_volumes;
    src.gpus = linux_src::read_gpus;
    src.adapters = linux_src::read_adapters;
    src.vendor = [](SystemReport& r, Diagnostics& d) {
        collect_vendor(r, d, executable_dir());
    };
    return src;
}

std::filesystem::path executable_dir() {
    std::vector<char> buf(4096, '\0');
    while (true) {
        const ssize_t len = ::readlink("/proc/self/exe", buf.data(), buf.size() - 1);
        if (len <= 0) {
            return {};
        }
        if (static_cast<std::size_t>(len) < buf.size() - 1) {
            return std::filesystem::path(std::string(buf.data(), static_cast<std::size_t>(len)))
                .parent_path();
        }
        if (buf.size() >= 65536) {
            return {};
        }
        buf.resize(buf.size() * 2, '\0');
    }
}

}  // namespace sysinfo
