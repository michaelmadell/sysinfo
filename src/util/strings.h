#pragma once

#include <string>
#include <string_view>

namespace sysinfo {

std::string clean_string(std::string_view s);
bool is_placeholder(std::string_view s);
std::string sanitize_filename_component(std::string_view s);
bool iequals(std::string_view a, std::string_view b);
bool icontains(std::string_view haystack, std::string_view needle);

}  // namespace sysinfo
