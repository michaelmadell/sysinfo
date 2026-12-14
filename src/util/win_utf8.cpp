#include "util/win_utf8.h"

#ifdef _WIN32

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace sysinfo {

std::string wide_to_utf8(std::wstring_view ws) {
    if (ws.empty()) {
        return {};
    }
    const int src_len = static_cast<int>(ws.size());
    const int needed = ::WideCharToMultiByte(
        CP_UTF8, 0, ws.data(), src_len, nullptr, 0, nullptr, nullptr);
    if (needed <= 0) {
        return {};
    }
    std::string out(static_cast<std::size_t>(needed), '\0');
    const int written = ::WideCharToMultiByte(
        CP_UTF8, 0, ws.data(), src_len, out.data(), needed, nullptr, nullptr);
    if (written <= 0) {
        return {};
    }
    return out;
}

std::wstring utf8_to_wide(std::string_view s) {
    if (s.empty()) {
        return {};
    }
    const int src_len = static_cast<int>(s.size());
    const int needed = ::MultiByteToWideChar(
        CP_UTF8, 0, s.data(), src_len, nullptr, 0);
    if (needed <= 0) {
        return {};
    }
    std::wstring out(static_cast<std::size_t>(needed), L'\0');
    const int written = ::MultiByteToWideChar(
        CP_UTF8, 0, s.data(), src_len, out.data(), needed);
    if (written <= 0) {
        return {};
    }
    return out;
}

}  // namespace sysinfo

#endif
