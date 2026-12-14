#include "collect/sources.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <string>
#include <vector>

#include "util/win_utf8.h"
#else
#include <limits.h>
#include <unistd.h>

#include <array>
#endif

namespace sysinfo {
namespace {

Field read_hostname() {
#ifdef _WIN32
    wchar_t buf[MAX_COMPUTERNAME_LENGTH + 1];
    DWORD size = MAX_COMPUTERNAME_LENGTH + 1;
    if (::GetComputerNameW(buf, &size) != 0 && size > 0) {
        return Field::of(wide_to_utf8(std::wstring_view(buf, size)));
    }
    return Field::na("not available");
#else
    std::array<char, 256> buf{};
    if (::gethostname(buf.data(), buf.size() - 1) == 0) {
        buf.back() = '\0';
        std::string name(buf.data());
        if (!name.empty()) {
            return Field::of(std::move(name));
        }
    }
    return Field::na("not available");
#endif
}

}  // namespace

PlatformSources make_platform_sources() {
    PlatformSources src;
    src.header = []() -> ReportHeader {
        ReportHeader h;
        h.hostname = read_hostname();
        h.elevated = Field::na("not available");
        return h;
    };
    return src;
}

std::filesystem::path executable_dir() {
#ifdef _WIN32
    std::wstring buf(260, L'\0');
    while (true) {
        const DWORD len = ::GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
        if (len == 0) {
            return {};
        }
        if (len < buf.size()) {
            buf.resize(len);
            return std::filesystem::path(buf).parent_path();
        }
        if (buf.size() >= 32768) {
            return {};
        }
        buf.resize(buf.size() * 2);
    }
#else
    std::vector<char> buf(4096, '\0');
    const ssize_t len = ::readlink("/proc/self/exe", buf.data(), buf.size() - 1);
    if (len <= 0) {
        return {};
    }
    return std::filesystem::path(std::string(buf.data(), static_cast<std::size_t>(len)))
        .parent_path();
#endif
}

}  // namespace sysinfo
