#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace sysinfo::smbios {

struct Structure {
    uint8_t type = 0;
    uint8_t length = 0;
    uint16_t handle = 0;
    std::vector<uint8_t> formatted;    // full formatted area incl. 4-byte header
    std::vector<std::string> strings;  // 1-based in SMBIOS -> strings[i-1]

    // String referenced by byte at offset; "" if 0, out of range, or offset beyond length.
    std::string str(uint8_t offset) const;
    std::optional<uint8_t> u8(size_t off) const;
    std::optional<uint16_t> u16(size_t off) const;
    std::optional<uint32_t> u32(size_t off) const;
};

struct Table {
    uint8_t major = 0;
    uint8_t minor = 0;
    std::vector<Structure> structures;
    bool truncated = false;
};

Table parse_table(std::span<const uint8_t> data, uint8_t major, uint8_t minor);
std::optional<Table> parse_windows_rsmb(std::span<const uint8_t> blob);
std::optional<std::pair<uint8_t, uint8_t>> parse_entry_point(std::span<const uint8_t> ep);

}  // namespace sysinfo::smbios
