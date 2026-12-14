#include "platform/linux/linux_internal.h"

#include <limits.h>
#include <stdlib.h>
#include <sys/statvfs.h>

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "platform/linux/parsers.h"
#include "util/format.h"
#include "util/strings.h"

namespace sysinfo::linux_src {
namespace {

std::string_view trim_sv(std::string_view sv) {
    const auto first = sv.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos) {
        return {};
    }
    const auto last = sv.find_last_not_of(" \t\r\n");
    return sv.substr(first, last - first + 1);
}

std::optional<uint64_t> parse_u64_sv(std::string_view sv) {
    const std::string_view t = trim_sv(sv);
    if (t.empty()) {
        return std::nullopt;
    }
    uint64_t val = 0;
    const auto [ptr, ec] = std::from_chars(t.data(), t.data() + t.size(), val);
    if (ec != std::errc{} || ptr != t.data() + t.size()) {
        return std::nullopt;
    }
    return val;
}

std::optional<uint16_t> parse_hex_u16(std::string_view sv) {
    std::string_view t = trim_sv(sv);
    if (t.starts_with("0x") || t.starts_with("0X")) {
        t.remove_prefix(2);
    }
    if (t.empty()) {
        return std::nullopt;
    }
    uint16_t val = 0;
    const auto [ptr, ec] = std::from_chars(t.data(), t.data() + t.size(), val, 16);
    if (ec != std::errc{} || ptr != t.data() + t.size()) {
        return std::nullopt;
    }
    return val;
}

std::string resolve_realpath(const std::string& path) {
    char resolved[PATH_MAX];
    if (::realpath(path.c_str(), resolved) != nullptr) {
        return std::string(resolved);
    }
    return {};
}

std::string unescape_udev_label(std::string_view name) {
    std::string out;
    out.reserve(name.size());
    for (std::size_t i = 0; i < name.size(); ++i) {
        if (name[i] == '\\' && i + 3 < name.size() && name[i + 1] == 'x') {
            uint8_t byte_val = 0;
            const auto [ptr, ec] =
                std::from_chars(name.data() + i + 2, name.data() + i + 4, byte_val, 16);
            if (ec == std::errc{} && ptr == name.data() + i + 4) {
                out.push_back(static_cast<char>(byte_val));
                i += 3;
                continue;
            }
        }
        out.push_back(name[i]);
    }
    return out;
}

std::map<std::string, std::string> read_device_labels() {
    std::map<std::string, std::string> labels;
    std::error_code ec;
    const std::filesystem::path by_label("/dev/disk/by-label");
    if (!std::filesystem::is_directory(by_label, ec)) {
        return labels;
    }
    for (const auto& entry : std::filesystem::directory_iterator(by_label, ec)) {
        if (ec) {
            break;
        }
        const std::string target = resolve_realpath(entry.path().string());
        if (target.empty()) {
            continue;
        }
        const std::string label = unescape_udev_label(entry.path().filename().string());
        if (!label.empty()) {
            labels[target] = label;
        }
    }
    return labels;
}

bool is_drm_card_name(std::string_view name) {
    if (name.size() <= 4 || !name.starts_with("card")) {
        return false;
    }
    if (name.find('-') != std::string_view::npos) {
        return false;
    }
    for (std::size_t i = 4; i < name.size(); ++i) {
        if (name[i] < '0' || name[i] > '9') {
            return false;
        }
    }
    return true;
}

std::string parse_uevent_driver(std::string_view text) {
    std::size_t pos = 0;
    while (pos <= text.size()) {
        const std::size_t nl = text.find('\n', pos);
        const std::string_view line =
            (nl == std::string_view::npos) ? text.substr(pos) : text.substr(pos, nl - pos);
        const std::string_view trimmed = trim_sv(line);
        if (trimmed.starts_with("DRIVER=")) {
            return std::string(trimmed.substr(7));
        }
        if (nl == std::string_view::npos) {
            break;
        }
        pos = nl + 1;
    }
    return {};
}

}  // namespace

std::vector<Disk> read_disks() {
    std::vector<Disk> disks;
    std::error_code ec;
    const std::filesystem::path block_root("/sys/block");
    if (!std::filesystem::is_directory(block_root, ec)) {
        return disks;
    }

    std::vector<std::string> names;
    for (const auto& entry : std::filesystem::directory_iterator(block_root, ec)) {
        if (ec) {
            break;
        }
        const std::string name = entry.path().filename().string();
        if (!linuxp::skip_block_device(name)) {
            names.push_back(name);
        }
    }
    std::sort(names.begin(), names.end());

    for (const auto& name : names) {
        const std::filesystem::path dev_dir = block_root / name;

        Disk disk;
        if (const auto size_text = read_text_file((dev_dir / "size").string());
            size_text.has_value()) {
            if (const auto sectors = parse_u64_sv(*size_text);
                sectors.has_value() && *sectors > 0) {
                const uint64_t bytes = *sectors * 512ULL;
                disk.capacity = Field::of(
                    format_bytes_si(bytes) + " (" + format_bytes_iec(bytes) + ")");
            }
        }
        if (!disk.capacity.ok()) {
            disk.capacity = Field::na("not reported");
        }

        if (const auto model_text = read_text_file((dev_dir / "device/model").string());
            model_text.has_value()) {
            disk.model = Field::clean(*model_text);
        } else {
            disk.model = Field::na("not reported");
        }

        if (const auto serial_text = read_text_file((dev_dir / "device/serial").string());
            serial_text.has_value()) {
            disk.serial = Field::clean(*serial_text);
        } else {
            disk.serial = Field::na("not reported");
        }

        if (const auto fw_text = read_text_file((dev_dir / "device/firmware_rev").string());
            fw_text.has_value()) {
            disk.firmware = Field::clean(*fw_text);
        } else if (const auto rev_text = read_text_file((dev_dir / "device/rev").string());
                   rev_text.has_value()) {
            disk.firmware = Field::clean(*rev_text);
        } else {
            disk.firmware = Field::na("not reported");
        }

        if (const auto rot_text = read_text_file((dev_dir / "queue/rotational").string());
            rot_text.has_value()) {
            const std::string_view rot = trim_sv(*rot_text);
            if (rot == "1") {
                disk.media = Field::of("HDD");
            } else if (rot == "0") {
                disk.media = Field::of("SSD");
            } else {
                disk.media = Field::na("not reported");
            }
        } else {
            disk.media = Field::na("not reported");
        }

        const std::string resolved = resolve_realpath(dev_dir.string());
        const auto mmc_type = read_text_file((dev_dir / "device/type").string());
        disk.bus = Field::of(linuxp::classify_block_bus(
            name, resolved, mmc_type.has_value() ? std::string_view(*mmc_type) : std::string_view{}));

        disks.push_back(std::move(disk));
    }

    return disks;
}

std::vector<Volume> read_volumes() {
    std::vector<Volume> volumes;
    const auto mounts_text = read_text_file("/proc/self/mounts");
    if (!mounts_text.has_value()) {
        return volumes;
    }

    const auto labels = read_device_labels();
    const auto mounts = linuxp::parse_mounts(*mounts_text);
    std::set<std::string> seen_mounts;

    for (const auto& m : mounts) {
        if (!seen_mounts.insert(m.mount).second) {
            continue;
        }

        struct statvfs st {};
        if (::statvfs(m.mount.c_str(), &st) != 0) {
            continue;
        }

        Volume v;
        v.mount = Field::clean(m.mount);
        v.filesystem = Field::clean(m.fstype);

        const std::string resolved_dev = resolve_realpath(m.device);
        if (!resolved_dev.empty()) {
            if (const auto it = labels.find(resolved_dev); it != labels.end()) {
                v.label = Field::clean(it->second);
            }
        }
        if (!v.label.ok()) {
            if (const auto it = labels.find(m.device); it != labels.end()) {
                v.label = Field::clean(it->second);
            } else {
                v.label = Field::na("not reported");
            }
        }

        const uint64_t frag = (st.f_frsize > 0) ? static_cast<uint64_t>(st.f_frsize)
                                                : static_cast<uint64_t>(st.f_bsize);
        const uint64_t total_bytes = static_cast<uint64_t>(st.f_blocks) * frag;
        const uint64_t free_bytes = static_cast<uint64_t>(st.f_bavail) * frag;
        if (total_bytes > 0) {
            v.size = Field::of(format_bytes_iec(total_bytes));
            v.free = Field::of(format_bytes_iec(free_bytes));
        }

        volumes.push_back(std::move(v));
    }

    return volumes;
}

std::vector<GpuInfo> read_gpus() {
    std::vector<GpuInfo> gpus;
    std::error_code ec;
    const std::filesystem::path drm_root("/sys/class/drm");
    if (!std::filesystem::is_directory(drm_root, ec)) {
        return gpus;
    }

    std::vector<std::string> cards;
    for (const auto& entry : std::filesystem::directory_iterator(drm_root, ec)) {
        if (ec) {
            break;
        }
        const std::string name = entry.path().filename().string();
        if (is_drm_card_name(name)) {
            cards.push_back(name);
        }
    }
    std::sort(cards.begin(), cards.end());

    for (const auto& card : cards) {
        const std::filesystem::path dev_dir = drm_root / card / "device";
        const auto vendor_text = read_text_file((dev_dir / "vendor").string());
        const auto device_text = read_text_file((dev_dir / "device").string());
        if (!vendor_text.has_value() && !device_text.has_value()) {
            continue;
        }

        std::string vendor_name = "Unknown";
        if (vendor_text.has_value()) {
            if (const auto ven_id = parse_hex_u16(*vendor_text); ven_id.has_value()) {
                vendor_name = pci_vendor_name(*ven_id);
            }
        }

        std::string device_hex = "0000";
        if (device_text.has_value()) {
            if (const auto dev_id = parse_hex_u16(*device_text); dev_id.has_value()) {
                char hex_buf[8];
                std::snprintf(hex_buf, sizeof(hex_buf), "%04x", static_cast<unsigned int>(*dev_id));
                device_hex = hex_buf;
            }
        }

        std::string driver;
        if (const auto uevent_text = read_text_file((dev_dir / "uevent").string());
            uevent_text.has_value()) {
            driver = parse_uevent_driver(*uevent_text);
        }

        std::string gpu_name = vendor_name + " device 0x" + device_hex;
        if (!driver.empty()) {
            gpu_name += " (" + driver + ")";
        }

        GpuInfo gpu;
        gpu.name = Field::clean(gpu_name);
        gpu.vendor = Field::clean(vendor_name);
        gpus.push_back(std::move(gpu));
    }

    return gpus;
}

}  // namespace sysinfo::linux_src
