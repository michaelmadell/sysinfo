#include "smbios/decode.h"

#include <cstdio>
#include <span>

#include "util/format.h"

namespace sysinfo::smbios {
namespace {

struct CodeName {
    uint8_t code;
    const char* name;
};

std::string lookup_code_name(std::span<const CodeName> entries, uint8_t code) {
    for (const auto& entry : entries) {
        if (entry.code == code) {
            return entry.name;
        }
    }
    char buf[32];
    std::snprintf(buf, sizeof(buf), "Unknown (0x%02X)", static_cast<unsigned>(code));
    return std::string(buf);
}

std::string memory_form_factor_name(uint8_t code) {
    static constexpr CodeName kTable[] = {
        {0x01, "Other"},
        {0x02, "Unknown"},
        {0x03, "SIMM"},
        {0x04, "SIP"},
        {0x05, "Chip"},
        {0x06, "DIP"},
        {0x07, "ZIP"},
        {0x08, "Proprietary Card"},
        {0x09, "DIMM"},
        {0x0A, "TSOP"},
        {0x0B, "Row of chips (soldered)"},
        {0x0C, "RIMM"},
        {0x0D, "SODIMM"},
        {0x0E, "SRIMM"},
        {0x0F, "FB-DIMM"},
        {0x10, "Die"},
    };
    return lookup_code_name(kTable, code);
}

const Structure* find_first(const Table& table, uint8_t type) {
    for (const auto& s : table.structures) {
        if (s.type == type) {
            return &s;
        }
    }
    return nullptr;
}

Field decode_uuid(const Structure& s, uint8_t major, uint8_t minor) {
    if (s.formatted.size() < 0x18) {
        return Field::na("not reported");
    }
    const uint8_t* p = s.formatted.data() + 0x08;
    bool all_zero = true;
    bool all_ff = true;
    for (size_t i = 0; i < 16; ++i) {
        if (p[i] != 0x00) {
            all_zero = false;
        }
        if (p[i] != 0xFF) {
            all_ff = false;
        }
    }
    if (all_zero || all_ff) {
        return Field::na("not reported");
    }

    // SMBIOS >= 2.6 stores the first 3 UUID fields in little-endian order.
    const bool le = (major > 2) || (major == 2 && minor >= 6);
    uint8_t b[16];
    if (le) {
        b[0] = p[3]; b[1] = p[2]; b[2] = p[1]; b[3] = p[0];
        b[4] = p[5]; b[5] = p[4];
        b[6] = p[7]; b[7] = p[6];
    } else {
        for (size_t i = 0; i < 8; ++i) {
            b[i] = p[i];
        }
    }
    for (size_t i = 8; i < 16; ++i) {
        b[i] = p[i];
    }

    char buf[40];
    std::snprintf(
        buf, sizeof(buf),
        "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
        b[0], b[1], b[2], b[3],
        b[4], b[5],
        b[6], b[7],
        b[8], b[9],
        b[10], b[11], b[12], b[13], b[14], b[15]);
    return Field::of(std::string(buf));
}

Field decode_mt_s(const Structure& s, size_t off, size_t ext_off) {
    const auto sp = s.u16(off);
    if (!sp.has_value() || *sp == 0) {
        return Field::na("not reported");
    }
    if (*sp == 0xFFFFu) {
        const auto ext = s.u32(ext_off);
        if (!ext.has_value() || *ext == 0) {
            return Field::na("not reported");
        }
        return Field::of(std::to_string(*ext) + " MT/s");
    }
    return Field::of(std::to_string(*sp) + " MT/s");
}

Field decode_proc_count(const Structure& s, size_t off8, size_t off16) {
    const auto v8 = s.u8(off8);
    if (!v8.has_value() || *v8 == 0) {
        return Field::na("not reported");
    }
    if (*v8 == 0xFFu) {
        const auto v16 = s.u16(off16);
        if (v16.has_value() && *v16 > 0) {
            return Field::of(std::to_string(*v16));
        }
    }
    return Field::of(std::to_string(*v8));
}

}  // namespace

std::string chassis_type_name(uint8_t code) {
    static constexpr CodeName kTable[] = {
        {0x01, "Other"},
        {0x02, "Unknown"},
        {0x03, "Desktop"},
        {0x04, "Low Profile Desktop"},
        {0x05, "Pizza Box"},
        {0x06, "Mini Tower"},
        {0x07, "Tower"},
        {0x08, "Portable"},
        {0x09, "Laptop"},
        {0x0A, "Notebook"},
        {0x0B, "Hand Held"},
        {0x0C, "Docking Station"},
        {0x0D, "All in One"},
        {0x0E, "Sub Notebook"},
        {0x0F, "Space-saving"},
        {0x10, "Lunch Box"},
        {0x11, "Main Server Chassis"},
        {0x12, "Expansion Chassis"},
        {0x13, "SubChassis"},
        {0x14, "Bus Expansion Chassis"},
        {0x15, "Peripheral Chassis"},
        {0x16, "RAID Chassis"},
        {0x17, "Rack Mount Chassis"},
        {0x18, "Sealed-case PC"},
        {0x19, "Multi-system chassis"},
        {0x1A, "Compact PCI"},
        {0x1B, "Advanced TCA"},
        {0x1C, "Blade"},
        {0x1D, "Blade Enclosure"},
        {0x1E, "Tablet"},
        {0x1F, "Convertible"},
        {0x20, "Detachable"},
        {0x21, "IoT Gateway"},
        {0x22, "Embedded PC"},
        {0x23, "Mini PC"},
        {0x24, "Stick PC"},
    };
    return lookup_code_name(kTable, code);
}

std::string board_type_name(uint8_t code) {
    static constexpr CodeName kTable[] = {
        {0x01, "Unknown"},
        {0x02, "Other"},
        {0x03, "Server Blade"},
        {0x04, "Connectivity Switch"},
        {0x05, "System Management Module"},
        {0x06, "Processor Module"},
        {0x07, "I/O Module"},
        {0x08, "Memory Module"},
        {0x09, "Daughter board"},
        {0x0A, "Motherboard"},
        {0x0B, "Processor/Memory Module"},
        {0x0C, "Processor/IO Module"},
        {0x0D, "Interconnect Board"},
    };
    return lookup_code_name(kTable, code);
}

std::string memory_type_name(uint8_t code) {
    static constexpr CodeName kTable[] = {
        {0x01, "Other"},
        {0x02, "Unknown"},
        {0x03, "DRAM"},
        {0x04, "EDRAM"},
        {0x05, "VRAM"},
        {0x06, "SRAM"},
        {0x07, "RAM"},
        {0x08, "ROM"},
        {0x09, "FLASH"},
        {0x0A, "EEPROM"},
        {0x0B, "FEPROM"},
        {0x0C, "EPROM"},
        {0x0D, "CDRAM"},
        {0x0E, "3DRAM"},
        {0x0F, "SDRAM"},
        {0x10, "SGRAM"},
        {0x11, "RDRAM"},
        {0x12, "DDR"},
        {0x13, "DDR2"},
        {0x14, "DDR2 FB-DIMM"},
        {0x18, "DDR3"},
        {0x19, "FBD2"},
        {0x1A, "DDR4"},
        {0x1B, "LPDDR"},
        {0x1C, "LPDDR2"},
        {0x1D, "LPDDR3"},
        {0x1E, "LPDDR4"},
        {0x1F, "Logical non-volatile device"},
        {0x20, "HBM"},
        {0x21, "HBM2"},
        {0x22, "DDR5"},
        {0x23, "LPDDR5"},
        {0x24, "HBM3"},
    };
    return lookup_code_name(kTable, code);
}

SystemInfo decode_system(const Table& table) {
    SystemInfo info;
    info.manufacturer = Field::na("not reported");
    info.product = Field::na("not reported");
    info.version = Field::na("not reported");
    info.serial = Field::na("not reported");
    info.uuid = Field::na("not reported");
    info.sku = Field::na("not reported");
    info.family = Field::na("not reported");
    info.chassis_type = Field::na("not reported");
    info.chassis_manufacturer = Field::na("not reported");
    info.chassis_serial = Field::na("not reported");

    if (const Structure* t1 = find_first(table, 1)) {
        info.manufacturer = Field::clean(t1->str(0x04));
        info.product = Field::clean(t1->str(0x05));
        info.version = Field::clean(t1->str(0x06));
        info.serial = Field::clean(t1->str(0x07));
        info.uuid = decode_uuid(*t1, table.major, table.minor);
        info.sku = Field::clean(t1->str(0x19));
        info.family = Field::clean(t1->str(0x1A));
    }

    if (const Structure* t3 = find_first(table, 3)) {
        info.chassis_manufacturer = Field::clean(t3->str(0x04));
        if (const auto ct = t3->u8(0x05)) {
            info.chassis_type = Field::of(chassis_type_name(static_cast<uint8_t>(*ct & 0x7Fu)));
        }
        info.chassis_serial = Field::clean(t3->str(0x07));
    }

    return info;
}

std::vector<BaseboardInfo> decode_baseboards(const Table& table) {
    std::vector<BaseboardInfo> boards;
    for (const auto& s : table.structures) {
        if (s.type != 2) {
            continue;
        }
        BaseboardInfo b;
        b.manufacturer = Field::clean(s.str(0x04));
        b.product = Field::clean(s.str(0x05));
        b.version = Field::clean(s.str(0x06));
        b.serial = Field::clean(s.str(0x07));
        b.asset_tag = Field::clean(s.str(0x08));
        if (const auto bt = s.u8(0x0D)) {
            b.board_type = Field::of(board_type_name(*bt));
        } else {
            b.board_type = Field::na("not reported");
        }
        boards.push_back(std::move(b));
    }
    return boards;
}

BiosInfo decode_bios(const Table& table) {
    BiosInfo bios;
    bios.vendor = Field::na("not reported");
    bios.version = Field::na("not reported");
    bios.release_date = Field::na("not reported");
    bios.boot_mode = Field::na("not reported");
    bios.secure_boot = Field::na("not reported");

    if (const Structure* t0 = find_first(table, 0)) {
        bios.vendor = Field::clean(t0->str(0x04));
        bios.version = Field::clean(t0->str(0x05));
        bios.release_date = Field::clean(t0->str(0x08));
    }
    return bios;
}

ProcessorSmbios decode_processors(const Table& table) {
    ProcessorSmbios proc;
    proc.socket = Field::na("not reported");
    proc.manufacturer = Field::na("not reported");
    proc.version = Field::na("not reported");
    proc.max_speed = Field::na("not reported");
    proc.current_speed = Field::na("not reported");
    proc.core_count = Field::na("not reported");
    proc.thread_count = Field::na("not reported");

    const Structure* first_populated = nullptr;
    for (const auto& s : table.structures) {
        if (s.type != 4) {
            continue;
        }
        const auto status = s.u8(0x18);
        if (status.has_value() && (*status & 0x40u) != 0) {
            ++proc.sockets;
            if (first_populated == nullptr) {
                first_populated = &s;
            }
        }
    }

    if (first_populated != nullptr) {
        const Structure& s = *first_populated;
        proc.socket = Field::clean(s.str(0x04));
        proc.manufacturer = Field::clean(s.str(0x07));
        proc.version = Field::clean(s.str(0x10));
        if (const auto max_mhz = s.u16(0x14); max_mhz.has_value() && *max_mhz > 0) {
            proc.max_speed = Field::of(format_mhz(*max_mhz));
        }
        if (const auto cur_mhz = s.u16(0x16); cur_mhz.has_value() && *cur_mhz > 0) {
            proc.current_speed = Field::of(format_mhz(*cur_mhz));
        }
        proc.core_count = decode_proc_count(s, 0x23, 0x2A);
        proc.thread_count = decode_proc_count(s, 0x25, 0x2E);
    }

    return proc;
}

std::vector<MemoryModule> decode_memory(const Table& table) {
    std::vector<MemoryModule> modules;
    for (const auto& s : table.structures) {
        if (s.type != 17) {
            continue;
        }
        MemoryModule m;
        m.locator = Field::clean(s.str(0x10));
        if (!m.locator.ok()) {
            m.locator = Field::clean(s.str(0x11));
        }

        const auto raw_size = s.u16(0x0C);
        if (!raw_size.has_value()) {
            m.size = Field::na("not reported");
        } else if (*raw_size == 0) {
            m.empty = true;
            m.size = Field::na("empty");
        } else if (*raw_size == 0xFFFFu) {
            m.size = Field::na("not reported");
        } else if (*raw_size == 0x7FFFu) {
            const auto ext_mb = s.u32(0x1C);
            if (ext_mb.has_value() && (*ext_mb & 0x7FFFFFFFu) > 0) {
                const uint64_t bytes = static_cast<uint64_t>(*ext_mb & 0x7FFFFFFFu) * 1024ull * 1024ull;
                m.size = Field::of(format_bytes_iec(bytes));
            } else {
                m.size = Field::na("not reported");
            }
        } else if ((*raw_size & 0x8000u) != 0) {
            const uint64_t bytes = static_cast<uint64_t>(*raw_size & 0x7FFFu) * 1024ull;
            m.size = Field::of(format_bytes_iec(bytes));
        } else {
            const uint64_t bytes = static_cast<uint64_t>(*raw_size) * 1024ull * 1024ull;
            m.size = Field::of(format_bytes_iec(bytes));
        }

        if (const auto ff = s.u8(0x0E)) {
            m.form_factor = Field::of(memory_form_factor_name(*ff));
        } else {
            m.form_factor = Field::na("not reported");
        }

        if (const auto mt = s.u8(0x12)) {
            m.type = Field::of(memory_type_name(*mt));
        } else {
            m.type = Field::na("not reported");
        }

        m.speed = decode_mt_s(s, 0x15, 0x54);
        m.configured_speed = decode_mt_s(s, 0x20, 0x58);
        m.manufacturer = Field::clean(s.str(0x17));
        m.serial = Field::clean(s.str(0x18));
        m.part_number = Field::clean(s.str(0x1A));

        modules.push_back(std::move(m));
    }
    return modules;
}

}  // namespace sysinfo::smbios
