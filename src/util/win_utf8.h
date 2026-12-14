#pragma once

#ifdef _WIN32

#include <string>
#include <string_view>

namespace sysinfo {

std::string wide_to_utf8(std::wstring_view ws);
std::wstring utf8_to_wide(std::string_view s);

}  // namespace sysinfo

#endif
