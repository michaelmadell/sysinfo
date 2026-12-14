#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace sysinfo::smbios::test {

class SmbiosBuilder {
public:
    SmbiosBuilder& add(uint8_t type,
                       std::vector<uint8_t> formatted_after_header,
                       std::vector<std::string> strings) {
        entries_.push_back(Entry{type, std::move(formatted_after_header), std::move(strings)});
        return *this;
    }

    std::vector<uint8_t> bytes() const {
        std::vector<uint8_t> out;
        uint16_t handle = 1;
        auto append_struct = [&](uint8_t type,
                                 const std::vector<uint8_t>& after_hdr,
                                 const std::vector<std::string>& strs) {
            const auto length = static_cast<uint8_t>(4 + after_hdr.size());
            out.push_back(type);
            out.push_back(length);
            out.push_back(static_cast<uint8_t>(handle & 0xFF));
            out.push_back(static_cast<uint8_t>((handle >> 8) & 0xFF));
            ++handle;

            out.insert(out.end(), after_hdr.begin(), after_hdr.end());
            if (strs.empty()) {
                out.push_back(0);
                out.push_back(0);
            } else {
                for (const auto& s : strs) {
                    out.insert(out.end(), s.begin(), s.end());
                    out.push_back(0);
                }
                out.push_back(0);
            }
        };

        for (const auto& e : entries_) {
            append_struct(e.type, e.formatted_after_header, e.strings);
        }
        append_struct(127, {}, {});
        return out;
    }

private:
    struct Entry {
        uint8_t type = 0;
        std::vector<uint8_t> formatted_after_header;
        std::vector<std::string> strings;
    };

    std::vector<Entry> entries_;
};

}  // namespace sysinfo::smbios::test
