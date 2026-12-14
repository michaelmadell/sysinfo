#include "util/strings.h"

#include <cstddef>

namespace sysinfo {
namespace {

unsigned char ascii_lower(char c) {
    const auto u = static_cast<unsigned char>(c);
    if (u >= 'A' && u <= 'Z') {
        return static_cast<unsigned char>(u + ('a' - 'A'));
    }
    return u;
}

bool is_allowed_filename_char(unsigned char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
           (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
}

}  // namespace

std::string clean_string(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (char ch : s) {
        const auto u = static_cast<unsigned char>(ch);
        if (u < 0x20 || u == 0x7F) {
            continue;
        }
        out.push_back(ch);
    }
    const auto first = out.find_first_not_of(' ');
    if (first == std::string::npos) {
        return {};
    }
    const auto last = out.find_last_not_of(' ');
    return out.substr(first, last - first + 1);
}

bool is_placeholder(std::string_view s) {
    const std::string cleaned = clean_string(s);
    if (cleaned.empty()) {
        return true;
    }

    static constexpr std::string_view kPlaceholders[] = {
        "",
        "To Be Filled By O.E.M.",
        "To be filled by O.E.M.",
        "Default string",
        "Not Specified",
        "Not Applicable",
        "None",
        "N/A",
        "System Product Name",
        "System manufacturer",
        "System Serial Number",
        "System Version",
        "Base Board Serial Number",
        "Chassis Serial Number",
        "0",
        "00000000",
        "0123456789",
        "123456789",
        "OEM",
        "O.E.M.",
        "xxxxx",
    };

    for (std::string_view p : kPlaceholders) {
        if (iequals(cleaned, p)) {
            return true;
        }
    }

    for (char ch : cleaned) {
        if (ch != '0' && ch != 'F' && ch != 'f' && ch != ' ' && ch != '-') {
            return false;
        }
    }
    return true;
}

std::string sanitize_filename_component(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    bool prev_underscore = false;
    for (char ch : s) {
        const char mapped = is_allowed_filename_char(static_cast<unsigned char>(ch)) ? ch : '_';
        if (mapped == '_') {
            if (!prev_underscore) {
                out.push_back('_');
                prev_underscore = true;
            }
        } else {
            out.push_back(mapped);
            prev_underscore = false;
        }
    }
    const auto first = out.find_first_not_of('_');
    if (first == std::string::npos) {
        return {};
    }
    const auto last = out.find_last_not_of('_');
    out = out.substr(first, last - first + 1);
    if (out.size() > 40) {
        out.resize(40);
    }
    return out;
}

bool iequals(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (ascii_lower(a[i]) != ascii_lower(b[i])) {
            return false;
        }
    }
    return true;
}

bool icontains(std::string_view haystack, std::string_view needle) {
    if (needle.empty()) {
        return true;
    }
    if (needle.size() > haystack.size()) {
        return false;
    }
    for (std::size_t i = 0; i <= haystack.size() - needle.size(); ++i) {
        if (iequals(haystack.substr(i, needle.size()), needle)) {
            return true;
        }
    }
    return false;
}

}  // namespace sysinfo
