#include "platform/linux/parsers.h"

#include <charconv>
#include <cstddef>
#include <tuple>
#include <utility>

#include "smbios/decode.h"
#include "util/format.h"

namespace sysinfo::linuxp {
namespace {

std::string_view trim_sv(std::string_view sv) {
    const auto first = sv.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos) {
        return {};
    }
    const auto last = sv.find_last_not_of(" \t\r\n");
    return sv.substr(first, last - first + 1);
}

template <class Fn>
void for_each_line(std::string_view text, Fn&& fn) {
    std::size_t pos = 0;
    while (pos <= text.size()) {
        const std::size_t nl = text.find('\n', pos);
        std::string_view line =
            (nl == std::string_view::npos) ? text.substr(pos) : text.substr(pos, nl - pos);
        if (!line.empty() && line.back() == '\r') {
            line.remove_suffix(1);
        }
        fn(line);
        if (nl == std::string_view::npos) {
            break;
        }
        pos = nl + 1;
    }
}

template <typename Int>
std::optional<Int> parse_int_type_sv(std::string_view sv) {
    if (sv.empty()) {
        return std::nullopt;
    }
    Int val{};
    const char* begin = sv.data();
    const char* end = sv.data() + sv.size();
    const auto [ptr, ec] = std::from_chars(begin, end, val);
    if (ec != std::errc{} || ptr != end) {
        return std::nullopt;
    }
    return val;
}

std::string unquote_os_release_value(std::string_view val) {
    if (val.size() >= 2 && val.front() == '"' && val.back() == '"') {
        const std::string_view inner = val.substr(1, val.size() - 2);
        std::string out;
        out.reserve(inner.size());
        for (std::size_t i = 0; i < inner.size(); ++i) {
            if (inner[i] == '\\' && i + 1 < inner.size()) {
                const char next = inner[i + 1];
                if (next == '"' || next == '\\' || next == '$' || next == '`') {
                    out.push_back(next);
                    ++i;
                    continue;
                }
            }
            out.push_back(inner[i]);
        }
        return out;
    }
    if (val.size() >= 2 && val.front() == '\'' && val.back() == '\'') {
        return std::string(val.substr(1, val.size() - 2));
    }
    return std::string(val);
}

bool is_octal_digit(char c) {
    return c >= '0' && c <= '7';
}

std::string unescape_mount_field(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    for (std::size_t i = 0; i < sv.size(); ++i) {
        if (sv[i] == '\\' && i + 3 < sv.size() &&
            is_octal_digit(sv[i + 1]) &&
            is_octal_digit(sv[i + 2]) &&
            is_octal_digit(sv[i + 3])) {
            const unsigned int code =
                (static_cast<unsigned int>(sv[i + 1] - '0') << 6) |
                (static_cast<unsigned int>(sv[i + 2] - '0') << 3) |
                static_cast<unsigned int>(sv[i + 3] - '0');
            out.push_back(static_cast<char>(code));
            i += 3;
            continue;
        }
        out.push_back(sv[i]);
    }
    return out;
}

std::string join_sysfs_path(const std::string& dir, std::string_view name) {
    if (dir.empty()) {
        return std::string(name);
    }
    if (dir.back() == '/') {
        return dir + std::string(name);
    }
    return dir + "/" + std::string(name);
}

ReadResult read_sysfs_raw(const FileReader& reader, const std::string& dir, std::string_view name) {
    if (!reader) {
        return {ReadStatus::Error, {}};
    }
    return reader(join_sysfs_path(dir, name));
}

Field sysfs_result_to_field(const ReadResult& res) {
    switch (res.status) {
        case ReadStatus::Ok:
            return Field::clean(res.data);
        case ReadStatus::PermissionDenied:
            return Field::na("requires root");
        case ReadStatus::NotFound:
            return Field::na("not reported");
        case ReadStatus::Error:
            return Field::na("read error");
    }
    return Field::na("not reported");
}

Field read_dmi_field(const FileReader& reader, const std::string& dir, std::string_view name) {
    return sysfs_result_to_field(read_sysfs_raw(reader, dir, name));
}

}  // namespace

std::map<std::string, std::string> parse_os_release(std::string_view text) {
    std::map<std::string, std::string> result;
    for_each_line(text, [&](std::string_view line) {
        const std::string_view trimmed = trim_sv(line);
        if (trimmed.empty() || trimmed.front() == '#') {
            return;
        }
        const std::size_t eq = trimmed.find('=');
        if (eq == std::string_view::npos) {
            return;
        }
        const std::string_view key = trim_sv(trimmed.substr(0, eq));
        if (key.empty()) {
            return;
        }
        const std::string_view val = trim_sv(trimmed.substr(eq + 1));
        result[std::string(key)] = unquote_os_release_value(val);
    });
    return result;
}

std::optional<uint64_t> meminfo_kb(std::string_view text, std::string_view key) {
    std::optional<uint64_t> found;
    for_each_line(text, [&](std::string_view line) {
        if (found.has_value()) {
            return;
        }
        const std::size_t colon = line.find(':');
        if (colon == std::string_view::npos) {
            return;
        }
        const std::string_view line_key = trim_sv(line.substr(0, colon));
        if (line_key != key) {
            return;
        }
        const std::string_view rest = trim_sv(line.substr(colon + 1));
        const std::size_t ws = rest.find_first_of(" \t");
        const std::string_view token = (ws == std::string_view::npos) ? rest : rest.substr(0, ws);
        found = parse_int_type_sv<uint64_t>(token);
    });
    return found;
}

CpuinfoSummary parse_cpuinfo(std::string_view text) {
    CpuinfoSummary summary;
    bool in_block = false;
    std::optional<int> phys_id;
    std::optional<int> core_id;

    auto flush_block = [&]() {
        if (!in_block) {
            return;
        }
        if (core_id.has_value()) {
            summary.cores.emplace(phys_id.value_or(0), *core_id);
        }
        in_block = false;
        phys_id.reset();
        core_id.reset();
    };

    for_each_line(text, [&](std::string_view line) {
        const std::string_view trimmed = trim_sv(line);
        if (trimmed.empty()) {
            flush_block();
            return;
        }
        const std::size_t colon = trimmed.find(':');
        if (colon == std::string_view::npos) {
            return;
        }
        const std::string_view key = trim_sv(trimmed.substr(0, colon));
        const std::string_view val = trim_sv(trimmed.substr(colon + 1));

        if (key == "processor") {
            in_block = true;
            ++summary.logical;
        } else if (key == "vendor_id") {
            in_block = true;
            if (summary.vendor.empty() && !val.empty()) {
                summary.vendor = std::string(val);
            }
        } else if (key == "model name") {
            in_block = true;
            if (summary.model_name.empty() && !val.empty()) {
                summary.model_name = std::string(val);
            }
        } else if (key == "physical id") {
            in_block = true;
            if (const auto parsed = parse_int_type_sv<int>(val)) {
                phys_id = *parsed;
                summary.packages.insert(*parsed);
            }
        } else if (key == "core id") {
            in_block = true;
            if (const auto parsed = parse_int_type_sv<int>(val)) {
                core_id = *parsed;
            }
        }
    });

    flush_block();
    return summary;
}

std::vector<MountEntry> parse_mounts(std::string_view text) {
    std::vector<MountEntry> entries;
    for_each_line(text, [&](std::string_view line) {
        const std::string_view trimmed = trim_sv(line);
        if (trimmed.empty() || trimmed.front() == '#') {
            return;
        }

        std::string_view fields[3];
        std::size_t count = 0;
        std::size_t pos = 0;
        while (pos < trimmed.size() && count < 3) {
            const std::size_t start = trimmed.find_first_not_of(" \t", pos);
            if (start == std::string_view::npos) {
                break;
            }
            const std::size_t end = trimmed.find_first_of(" \t", start);
            if (end == std::string_view::npos) {
                fields[count++] = trimmed.substr(start);
                break;
            }
            fields[count++] = trimmed.substr(start, end - start);
            pos = end + 1;
        }
        if (count < 3) {
            return;
        }

        std::string device = unescape_mount_field(fields[0]);
        if (!device.starts_with("/dev/") || device.starts_with("/dev/loop")) {
            return;
        }

        MountEntry entry;
        entry.device = std::move(device);
        entry.mount = unescape_mount_field(fields[1]);
        entry.fstype = unescape_mount_field(fields[2]);
        entries.push_back(std::move(entry));
    });
    return entries;
}

std::optional<uint64_t> parse_uptime_seconds(std::string_view text) {
    const std::string_view trimmed = trim_sv(text);
    if (trimmed.empty()) {
        return std::nullopt;
    }
    const std::size_t ws = trimmed.find_first_of(" \t");
    const std::string_view token = (ws == std::string_view::npos) ? trimmed : trimmed.substr(0, ws);
    const std::size_t dot = token.find('.');
    const std::string_view whole = (dot == std::string_view::npos) ? token : token.substr(0, dot);
    if (dot != std::string_view::npos) {
        const std::string_view frac = token.substr(dot + 1);
        if (frac.empty()) {
            return std::nullopt;
        }
        for (char c : frac) {
            if (c < '0' || c > '9') {
                return std::nullopt;
            }
        }
    }
    return parse_int_type_sv<uint64_t>(whole);
}

std::map<int, uint64_t> sum_caches(const std::vector<CacheEntry>& entries) {
    std::set<std::tuple<int, std::string, std::string>> seen;
    std::map<int, uint64_t> totals;
    for (const auto& entry : entries) {
        if (entry.level <= 0) {
            continue;
        }
        std::string type_clean(trim_sv(entry.type));
        std::string shared_clean(trim_sv(entry.shared_cpu_list));
        if (seen.emplace(entry.level, std::move(type_clean), std::move(shared_clean)).second) {
            totals[entry.level] += entry.size_kb;
        }
    }
    return totals;
}

std::string classify_block_bus(std::string_view devname,
                               std::string_view resolved_sys_path,
                               std::string_view mmc_type) {
    if (devname.starts_with("nvme")) {
        return "NVMe";
    }
    if (devname.starts_with("mmcblk")) {
        const std::string_view mmc = trim_sv(mmc_type);
        if (mmc == "MMC") {
            return "eMMC";
        }
        if (mmc == "SD") {
            return "SD";
        }
        return "Other";
    }
    if (resolved_sys_path.find("/usb") != std::string_view::npos) {
        return "USB";
    }
    if (resolved_sys_path.find("/ata") != std::string_view::npos) {
        return "SATA";
    }
    return "Other";
}

bool skip_block_device(std::string_view devname) {
    static constexpr std::string_view kSkipPrefixes[] = {
        "loop", "ram", "zram", "dm-", "sr", "fd",
    };
    for (std::string_view prefix : kSkipPrefixes) {
        if (devname.starts_with(prefix)) {
            return true;
        }
    }
    return false;
}

std::optional<bool> parse_secure_boot_efivar(std::span<const uint8_t> data) {
    if (data.size() < 5) {
        return std::nullopt;
    }
    if (data[4] == 1) {
        return true;
    }
    if (data[4] == 0) {
        return false;
    }
    return std::nullopt;
}

std::string pci_vendor_name(uint16_t id) {
    return ::sysinfo::pci_vendor_name(id);
}

SystemInfo read_dmi_sysfs_system(const FileReader& reader, const std::string& dir) {
    SystemInfo sys;
    sys.manufacturer = read_dmi_field(reader, dir, "sys_vendor");
    sys.product = read_dmi_field(reader, dir, "product_name");
    sys.version = read_dmi_field(reader, dir, "product_version");
    sys.serial = read_dmi_field(reader, dir, "product_serial");
    sys.uuid = read_dmi_field(reader, dir, "product_uuid");
    sys.sku = read_dmi_field(reader, dir, "product_sku");
    sys.family = read_dmi_field(reader, dir, "product_family");

    const ReadResult chassis_res = read_sysfs_raw(reader, dir, "chassis_type");
    if (chassis_res.status == ReadStatus::Ok) {
        const std::string_view trimmed = trim_sv(chassis_res.data);
        if (const auto code = parse_int_type_sv<int>(trimmed);
            code.has_value() && *code >= 0 && *code <= 255) {
            sys.chassis_type =
                Field::of(smbios::chassis_type_name(static_cast<uint8_t>(*code & 0x7Fu)));
        } else {
            sys.chassis_type = Field::na("not reported");
        }
    } else {
        sys.chassis_type = sysfs_result_to_field(chassis_res);
    }

    sys.chassis_manufacturer = read_dmi_field(reader, dir, "chassis_vendor");
    sys.chassis_serial = read_dmi_field(reader, dir, "chassis_serial");
    return sys;
}

std::vector<BaseboardInfo> read_dmi_sysfs_board(const FileReader& reader, const std::string& dir) {
    const ReadResult vendor = read_sysfs_raw(reader, dir, "board_vendor");
    const ReadResult name = read_sysfs_raw(reader, dir, "board_name");
    const ReadResult version = read_sysfs_raw(reader, dir, "board_version");
    const ReadResult serial = read_sysfs_raw(reader, dir, "board_serial");
    const ReadResult asset = read_sysfs_raw(reader, dir, "board_asset_tag");

    if (vendor.status == ReadStatus::NotFound &&
        name.status == ReadStatus::NotFound &&
        version.status == ReadStatus::NotFound &&
        serial.status == ReadStatus::NotFound &&
        asset.status == ReadStatus::NotFound) {
        return {};
    }

    BaseboardInfo board;
    board.manufacturer = sysfs_result_to_field(vendor);
    board.product = sysfs_result_to_field(name);
    board.version = sysfs_result_to_field(version);
    board.serial = sysfs_result_to_field(serial);
    board.asset_tag = sysfs_result_to_field(asset);
    board.board_type = Field::na("not reported");
    return {std::move(board)};
}

BiosInfo read_dmi_sysfs_bios(const FileReader& reader, const std::string& dir) {
    BiosInfo bios;
    bios.vendor = read_dmi_field(reader, dir, "bios_vendor");
    bios.version = read_dmi_field(reader, dir, "bios_version");
    bios.release_date = read_dmi_field(reader, dir, "bios_date");
    bios.boot_mode = Field::na("not reported");
    bios.secure_boot = Field::na("not reported");
    return bios;
}

}  // namespace sysinfo::linuxp
