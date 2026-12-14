#include "render/text_report.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "util/strings.h"

namespace sysinfo {
namespace {

constexpr std::size_t kHeadingWidth = 64;
constexpr std::size_t kColonColumn = 22;
constexpr std::size_t kSectionIndent = 2;
constexpr std::size_t kItemIndent = 4;

std::string field_text(const Field& f) {
    if (f.ok()) {
        return *f.value;
    }
    if (f.reason.empty()) {
        return "n/a (not reported)";
    }
    return f.text();
}

std::string_view non_empty_or_na(const std::string& s) {
    return s.empty() ? std::string_view{"n/a (not reported)"} : std::string_view{s};
}

std::string join_or_none(const std::vector<std::string>& items) {
    if (items.empty()) {
        return "n/a (none)";
    }
    std::string out;
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (i > 0) {
            out.append(", ");
        }
        out.append(items[i]);
    }
    return out;
}

void add_heading(std::vector<ReportLine>& lines, std::string_view title) {
    lines.push_back(ReportLine{LineKind::Blank, {}});
    std::string heading = "== ";
    heading.append(title);
    heading.push_back(' ');
    if (heading.size() < kHeadingWidth) {
        heading.append(kHeadingWidth - heading.size(), '=');
    }
    lines.push_back(ReportLine{LineKind::Heading, std::move(heading)});
}

void add_item(std::vector<ReportLine>& lines, std::string_view label) {
    std::string text = "  [";
    text.append(label);
    text.push_back(']');
    lines.push_back(ReportLine{LineKind::Item, std::move(text)});
}

void add_kv(std::vector<ReportLine>& lines,
            std::size_t indent,
            std::string_view key,
            std::string_view value) {
    std::string line;
    line.reserve(indent + key.size() + 24 + value.size());
    line.append(indent, ' ');
    line.append(key);
    if (indent + key.size() < kColonColumn) {
        line.append(kColonColumn - (indent + key.size()), ' ');
    } else {
        line.push_back(' ');
    }
    line.append(": ");
    line.append(value);
    lines.push_back(ReportLine{LineKind::Field, std::move(line)});
}

void add_section_field(std::vector<ReportLine>& lines,
                       std::string_view key,
                       const Field& f) {
    add_kv(lines, kSectionIndent, key, field_text(f));
}

void add_item_field(std::vector<ReportLine>& lines,
                    std::string_view key,
                    const Field& f) {
    add_kv(lines, kItemIndent, key, field_text(f));
}

void render_report_section(std::vector<ReportLine>& lines, const ReportHeader& h) {
    add_heading(lines, "Report");
    add_kv(lines, kSectionIndent, "Collected (local)", non_empty_or_na(h.collected_local));
    add_kv(lines, kSectionIndent, "Collected (UTC)", non_empty_or_na(h.collected_utc));
    add_section_field(lines, "Hostname", h.hostname);
    add_section_field(lines, "Elevated", h.elevated);
}

void render_system_section(std::vector<ReportLine>& lines, const SystemReport& report) {
    add_heading(lines, "System / Device");
    add_kv(lines, kSectionIndent, "Device type", device_type_summary(report));
    add_section_field(lines, "Manufacturer", report.system.manufacturer);
    add_section_field(lines, "Product", report.system.product);
    add_section_field(lines, "Version", report.system.version);
    add_section_field(lines, "Serial number", report.system.serial);
    add_section_field(lines, "UUID", report.system.uuid);
    add_section_field(lines, "SKU", report.system.sku);
    add_section_field(lines, "Family", report.system.family);
    add_section_field(lines, "Chassis type", report.system.chassis_type);
    add_section_field(lines, "Chassis manufacturer", report.system.chassis_manufacturer);
    add_section_field(lines, "Chassis serial", report.system.chassis_serial);
}

void render_module_board_section(std::vector<ReportLine>& lines, const SystemReport& report) {
    add_heading(lines, "Module / Board");
    if (!report.module.has_value() && report.baseboards.empty()) {
        add_kv(lines, kSectionIndent, "Boards", "n/a (not reported)");
        return;
    }

    if (report.module.has_value()) {
        const VendorModuleInfo& mod = *report.module;
        std::string label = "Module";
        if (!mod.source.empty()) {
            label += " (" + mod.source + ")";
        }
        add_item(lines, label);
        add_item_field(lines, "Manufacturer", mod.manufacturer);
        add_item_field(lines, "Board name", mod.board_name);
        add_item_field(lines, "Serial number", mod.serial);
        add_item_field(lines, "Part number", mod.part_number);
        add_item_field(lines, "EAN", mod.ean);
        add_item_field(lines, "Hardware revision", mod.hw_revision);
        add_item_field(lines, "BIOS revision", mod.bios_revision);
        add_item_field(lines, "BC FW revision", mod.bc_fw_revision);
        add_item_field(lines, "Platform type", mod.platform_type);
        add_item_field(lines, "Spec version", mod.spec_version);
        add_item_field(lines, "Mfg date", mod.mfg_date);
        add_item_field(lines, "Repair date", mod.repair_date);
        add_item_field(lines, "Boot counter", mod.boot_counter);
        add_item_field(lines, "Running time", mod.running_time);
    }

    for (std::size_t i = 0; i < report.baseboards.size(); ++i) {
        const BaseboardInfo& bb = report.baseboards[i];
        std::string label = "Baseboard " + std::to_string(i + 1);
        if (is_carrier(bb, report.module)) {
            label += " (carrier)";
        }
        add_item(lines, label);
        add_item_field(lines, "Manufacturer", bb.manufacturer);
        add_item_field(lines, "Product", bb.product);
        add_item_field(lines, "Version", bb.version);
        add_item_field(lines, "Serial number", bb.serial);
        add_item_field(lines, "Asset tag", bb.asset_tag);
        add_item_field(lines, "Board type", bb.board_type);
    }
}

void render_bios_section(std::vector<ReportLine>& lines, const BiosInfo& bios) {
    add_heading(lines, "BIOS / Firmware");
    add_section_field(lines, "Vendor", bios.vendor);
    add_section_field(lines, "Version", bios.version);
    add_section_field(lines, "Release date", bios.release_date);
    add_section_field(lines, "Boot mode", bios.boot_mode);
    add_section_field(lines, "Secure Boot", bios.secure_boot);
}

void render_os_section(std::vector<ReportLine>& lines, const OsInfo& os) {
    add_heading(lines, "Operating System");
    add_section_field(lines, "Name", os.name);
    add_section_field(lines, "Version", os.version);
    add_section_field(lines, "Kernel", os.kernel);
    add_section_field(lines, "Architecture", os.architecture);
    add_section_field(lines, "Uptime", os.uptime);
}

void render_cpu_section(std::vector<ReportLine>& lines, const CpuInfo& cpu) {
    add_heading(lines, "CPU");
    add_section_field(lines, "Vendor", cpu.vendor);
    add_section_field(lines, "Brand", cpu.brand);
    add_section_field(lines, "Family/Model/Stepping", cpu.family_model_stepping);
    add_section_field(lines, "Physical cores", cpu.physical_cores);
    add_section_field(lines, "Logical processors", cpu.logical_processors);
    add_section_field(lines, "Sockets", cpu.sockets);
    add_section_field(lines, "Socket designation", cpu.socket_designation);
    add_section_field(lines, "Base clock", cpu.base_clock);
    add_section_field(lines, "Max clock", cpu.max_clock);
    add_section_field(lines, "L1 cache", cpu.l1_cache);
    add_section_field(lines, "L2 cache", cpu.l2_cache);
    add_section_field(lines, "L3 cache", cpu.l3_cache);
    add_section_field(lines, "Features", cpu.features);
}

void render_memory_section(std::vector<ReportLine>& lines, const MemoryInfo& mem) {
    add_heading(lines, "Memory");
    add_section_field(lines, "Total", mem.total);
    add_section_field(lines, "Available", mem.available);
    if (mem.modules.empty()) {
        add_kv(lines, kSectionIndent, "Modules", field_text(mem.modules_status));
        return;
    }

    for (std::size_t i = 0; i < mem.modules.size(); ++i) {
        const MemoryModule& mod = mem.modules[i];
        std::string label = mod.locator.ok() ? *mod.locator.value : ("Slot " + std::to_string(i + 1));
        if (mod.empty) {
            label += " (empty)";
        }
        add_item(lines, label);
        add_item_field(lines, "Size", mod.size);
        add_item_field(lines, "Type", mod.type);
        add_item_field(lines, "Form factor", mod.form_factor);
        add_item_field(lines, "Speed", mod.speed);
        add_item_field(lines, "Configured speed", mod.configured_speed);
        add_item_field(lines, "Manufacturer", mod.manufacturer);
        add_item_field(lines, "Part number", mod.part_number);
        add_item_field(lines, "Serial number", mod.serial);
    }
}

void render_storage_section(std::vector<ReportLine>& lines, const SystemReport& report) {
    add_heading(lines, "Storage");
    if (report.disks.empty() && report.volumes.empty()) {
        add_kv(lines, kSectionIndent, "Devices", "n/a (not reported)");
        return;
    }

    for (std::size_t i = 0; i < report.disks.size(); ++i) {
        const Disk& disk = report.disks[i];
        add_item(lines, "Disk " + std::to_string(i + 1));
        add_item_field(lines, "Model", disk.model);
        add_item_field(lines, "Serial number", disk.serial);
        add_item_field(lines, "Firmware", disk.firmware);
        add_item_field(lines, "Capacity", disk.capacity);
        add_item_field(lines, "Bus", disk.bus);
        add_item_field(lines, "Media", disk.media);
    }

    for (std::size_t i = 0; i < report.volumes.size(); ++i) {
        const Volume& vol = report.volumes[i];
        const std::string mount = vol.mount.ok() ? *vol.mount.value : std::to_string(i + 1);
        add_item(lines, "Volume " + mount);
        add_item_field(lines, "Filesystem", vol.filesystem);
        add_item_field(lines, "Label", vol.label);
        add_item_field(lines, "Size", vol.size);
        add_item_field(lines, "Free", vol.free);
    }
}

void render_graphics_section(std::vector<ReportLine>& lines, const std::vector<GpuInfo>& gpus) {
    add_heading(lines, "Graphics");
    if (gpus.empty()) {
        add_kv(lines, kSectionIndent, "Adapters", "n/a (not reported)");
        return;
    }
    for (std::size_t i = 0; i < gpus.size(); ++i) {
        add_item(lines, "GPU " + std::to_string(i + 1));
        add_item_field(lines, "Name", gpus[i].name);
        add_item_field(lines, "Vendor", gpus[i].vendor);
    }
}

void render_network_section(std::vector<ReportLine>& lines,
                            const std::vector<NetAdapter>& adapters) {
    add_heading(lines, "Network");
    if (adapters.empty()) {
        add_kv(lines, kSectionIndent, "Adapters", "n/a (not reported)");
        return;
    }
    for (std::size_t i = 0; i < adapters.size(); ++i) {
        const NetAdapter& a = adapters[i];
        const std::string label = a.name.ok() ? *a.name.value : ("Adapter " + std::to_string(i + 1));
        add_item(lines, label);
        add_item_field(lines, "Description", a.description);
        add_item_field(lines, "MAC", a.mac);
        add_item_field(lines, "State", a.state);
        add_item_field(lines, "Speed", a.speed);
        add_kv(lines, kItemIndent, "IPv4", join_or_none(a.ipv4));
        add_kv(lines, kItemIndent, "IPv6", join_or_none(a.ipv6));
    }
}

void render_sensors_section(std::vector<ReportLine>& lines, const std::vector<Sensor>& sensors) {
    if (sensors.empty()) {
        return;
    }
    add_heading(lines, "Sensors");
    for (const Sensor& s : sensors) {
        add_kv(lines, kSectionIndent, s.name, s.value);
    }
}

void render_diagnostics_section(std::vector<ReportLine>& lines,
                                const std::vector<DiagEntry>& diagnostics) {
    add_heading(lines, "Diagnostics");
    if (diagnostics.empty()) {
        add_kv(lines, kSectionIndent, "Entries", "n/a (none)");
        return;
    }
    for (const DiagEntry& d : diagnostics) {
        add_kv(lines, kSectionIndent, d.source, d.status);
    }
}

std::string join_space(std::string_view a, std::string_view b) {
    if (a.empty()) {
        return std::string(b);
    }
    if (b.empty()) {
        return std::string(a);
    }
    std::string out;
    out.reserve(a.size() + 1 + b.size());
    out.append(a);
    out.push_back(' ');
    out.append(b);
    return out;
}

}  // namespace

std::vector<ReportLine> render_report(const SystemReport& report) {
    std::vector<ReportLine> lines;
    lines.push_back(ReportLine{LineKind::Title, report.header.version_line});

    render_report_section(lines, report.header);
    render_system_section(lines, report);
    render_module_board_section(lines, report);
    render_bios_section(lines, report.bios);
    render_os_section(lines, report.os);
    render_cpu_section(lines, report.cpu);
    render_memory_section(lines, report.memory);
    render_storage_section(lines, report);
    render_graphics_section(lines, report.gpus);
    render_network_section(lines, report.adapters);
    render_sensors_section(lines, report.sensors);
    render_diagnostics_section(lines, report.diagnostics);

    return lines;
}

std::string to_plain_text(const std::vector<ReportLine>& lines) {
    std::string out;
    for (const auto& l : lines) {
        out.append(l.text);
        out.push_back('\n');
    }
    return out;
}

std::string device_type_summary(const SystemReport& report) {
    const std::string_view chassis =
        report.system.chassis_type.ok() ? std::string_view{*report.system.chassis_type.value}
                                        : std::string_view{};
    const std::string_view sys_mfr =
        report.system.manufacturer.ok() ? std::string_view{*report.system.manufacturer.value}
                                        : std::string_view{};
    const std::string_view sys_prod =
        report.system.product.ok() ? std::string_view{*report.system.product.value}
                                   : std::string_view{};

    const std::string sys_ident = join_space(sys_mfr, sys_prod);
    std::string base;
    if (!chassis.empty() && !sys_ident.empty()) {
        base.reserve(chassis.size() + 3 + sys_ident.size());
        base.append(chassis);
        base.append(" - ");
        base.append(sys_ident);
    } else if (!chassis.empty()) {
        base.assign(chassis);
    } else {
        base = sys_ident;
    }

    std::string mod_part;
    if (report.module.has_value() && report.module->board_name.ok()) {
        const std::string_view mod_mfr =
            report.module->manufacturer.ok() ? std::string_view{*report.module->manufacturer.value}
                                             : std::string_view{};
        const std::string_view board_name = *report.module->board_name.value;
        mod_part = "module: " + join_space(mod_mfr, board_name);
        if (report.module->platform_type.ok()) {
            mod_part.append(" (");
            mod_part.append(*report.module->platform_type.value);
            mod_part.push_back(')');
        }
    }

    if (base.empty() && mod_part.empty()) {
        return "n/a (not reported)";
    }
    if (base.empty()) {
        return mod_part;
    }
    if (mod_part.empty()) {
        return base;
    }
    return base + ", " + mod_part;
}

bool is_carrier(const BaseboardInfo& bb, const std::optional<VendorModuleInfo>& mod) {
    if (!mod.has_value() || !mod->board_name.ok() || !bb.product.ok()) {
        return false;
    }
    return !icontains(*bb.product.value, *mod->board_name.value) &&
           !icontains(*mod->board_name.value, *bb.product.value);
}

}  // namespace sysinfo
