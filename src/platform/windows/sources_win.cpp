#include "collect/sources.h"
#include "platform/windows/win_internal.h"
#include "vendor/vendor.h"

namespace sysinfo {

PlatformSources make_platform_sources() {
    PlatformSources src;
    src.header = win::read_header;
    src.smbios = win::read_smbios;
    src.firmware_mode = win::read_firmware_mode;
    src.os = win::read_os;
    src.cpu = win::read_cpu;
    src.memory_totals = win::read_memory_totals;
    src.disks = win::read_disks;
    src.volumes = win::read_volumes;
    src.gpus = win::read_gpus;
    src.adapters = win::read_adapters;
    src.vendor = [](SystemReport& r, Diagnostics& d) {
        collect_vendor(r, d, executable_dir());
    };
    return src;
}

}  // namespace sysinfo
