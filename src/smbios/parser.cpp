#include "smbios/parser.h"

#include <algorithm>
#include <cstddef>

namespace sysinfo::smbios {

std::string Structure::str(uint8_t offset) const {
    const auto idx = u8(offset);
    if (!idx.has_value() || *idx == 0 || *idx > strings.size()) {
        return {};
    }
    return strings[*idx - 1];
}

std::optional<uint8_t> Structure::u8(size_t off) const {
    if (off >= formatted.size()) {
        return std::nullopt;
    }
    return formatted[off];
}

std::optional<uint16_t> Structure::u16(size_t off) const {
    if (off > formatted.size() || formatted.size() - off < 2) {
        return std::nullopt;
    }
    return static_cast<uint16_t>(
        static_cast<uint16_t>(formatted[off]) |
        (static_cast<uint16_t>(formatted[off + 1]) << 8));
}

std::optional<uint32_t> Structure::u32(size_t off) const {
    if (off > formatted.size() || formatted.size() - off < 4) {
        return std::nullopt;
    }
    return static_cast<uint32_t>(formatted[off]) |
           (static_cast<uint32_t>(formatted[off + 1]) << 8) |
           (static_cast<uint32_t>(formatted[off + 2]) << 16) |
           (static_cast<uint32_t>(formatted[off + 3]) << 24);
}

Table parse_table(std::span<const uint8_t> data, uint8_t major, uint8_t minor) {
    Table table;
    table.major = major;
    table.minor = minor;

    size_t pos = 0;
    while (pos < data.size()) {
        if (data.size() - pos < 4) {
            table.truncated = true;
            break;
        }

        const uint8_t type = data[pos];
        const uint8_t length = data[pos + 1];
        const uint16_t handle = static_cast<uint16_t>(data[pos + 2]) |
                                (static_cast<uint16_t>(data[pos + 3]) << 8);

        if (length < 4 || data.size() - pos < length) {
            table.truncated = true;
            break;
        }

        Structure s;
        s.type = type;
        s.length = length;
        s.handle = handle;
        s.formatted.assign(data.begin() + static_cast<std::ptrdiff_t>(pos),
                           data.begin() + static_cast<std::ptrdiff_t>(pos + length));
        pos += length;

        bool string_section_ok = false;
        if (pos < data.size()) {
            if (data[pos] == 0 && pos + 1 >= data.size()) {
                pos = data.size();
            } else if (data[pos] == 0 && data[pos + 1] == 0) {
                pos += 2;
                string_section_ok = true;
            } else {
                while (pos < data.size()) {
                    size_t end = pos;
                    while (end < data.size() && data[end] != 0) {
                        ++end;
                    }
                    if (end >= data.size()) {
                        pos = data.size();
                        break;
                    }
                    s.strings.emplace_back(
                        reinterpret_cast<const char*>(data.data() + pos),
                        end - pos);
                    pos = end + 1;
                    if (pos < data.size() && data[pos] == 0) {
                        ++pos;
                        string_section_ok = true;
                        break;
                    }
                }
            }
        }

        table.structures.push_back(std::move(s));
        if (!string_section_ok) {
            table.truncated = true;
            break;
        }
        if (type == 127) {
            break;
        }
    }

    return table;
}

std::optional<Table> parse_windows_rsmb(std::span<const uint8_t> blob) {
    if (blob.size() < 8) {
        return std::nullopt;
    }
    const uint8_t major = blob[1];
    const uint8_t minor = blob[2];
    const uint32_t length = static_cast<uint32_t>(blob[4]) |
                            (static_cast<uint32_t>(blob[5]) << 8) |
                            (static_cast<uint32_t>(blob[6]) << 16) |
                            (static_cast<uint32_t>(blob[7]) << 24);
    const size_t avail = blob.size() - 8;
    const size_t use_len = std::min<size_t>(avail, length);
    Table table = parse_table(blob.subspan(8, use_len), major, minor);
    if (avail < length) {
        table.truncated = true;
    }
    return table;
}

std::optional<std::pair<uint8_t, uint8_t>> parse_entry_point(std::span<const uint8_t> ep) {
    if (ep.size() >= 9 &&
        ep[0] == '_' && ep[1] == 'S' && ep[2] == 'M' && ep[3] == '3' && ep[4] == '_') {
        return std::make_pair(ep[7], ep[8]);
    }
    if (ep.size() >= 8 &&
        ep[0] == '_' && ep[1] == 'S' && ep[2] == 'M' && ep[3] == '_') {
        return std::make_pair(ep[6], ep[7]);
    }
    return std::nullopt;
}

}  // namespace sysinfo::smbios
