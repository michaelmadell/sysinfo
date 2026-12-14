#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "platform/windows/win_internal.h"
#include "util/format.h"
#include "util/win_utf8.h"

namespace sysinfo::win {
namespace {

std::optional<std::string> reg_read_string(HKEY key, const wchar_t* name) {
    DWORD type = 0;
    DWORD bytes = 0;
    if (::RegQueryValueExW(key, name, nullptr, &type, nullptr, &bytes) != ERROR_SUCCESS) {
        return std::nullopt;
    }
    if ((type != REG_SZ && type != REG_EXPAND_SZ) || bytes < sizeof(wchar_t)) {
        return std::nullopt;
    }
    std::vector<wchar_t> buf((bytes / sizeof(wchar_t)) + 1, L'\0');
    if (::RegQueryValueExW(key, name, nullptr, &type,
                           reinterpret_cast<LPBYTE>(buf.data()), &bytes) != ERROR_SUCCESS) {
        return std::nullopt;
    }
    return wide_to_utf8(buf.data());
}

std::optional<uint32_t> reg_read_dword(HKEY key, const wchar_t* name) {
    DWORD type = 0;
    DWORD val = 0;
    DWORD bytes = sizeof(val);
    if (::RegQueryValueExW(key, name, nullptr, &type,
                           reinterpret_cast<LPBYTE>(&val), &bytes) != ERROR_SUCCESS) {
        return std::nullopt;
    }
    if (type != REG_DWORD) {
        return std::nullopt;
    }
    return static_cast<uint32_t>(val);
}

std::string architecture_name() {
    SYSTEM_INFO si{};
    ::GetNativeSystemInfo(&si);
    switch (si.wProcessorArchitecture) {
        case PROCESSOR_ARCHITECTURE_AMD64:
            return "x86_64";
        case PROCESSOR_ARCHITECTURE_ARM64:
            return "ARM64";
        case PROCESSOR_ARCHITECTURE_INTEL:
            return "x86";
        case PROCESSOR_ARCHITECTURE_ARM:
            return "ARM";
        default:
            return {};
    }
}

}  // namespace

OsInfo read_os() {
    OsInfo os;

    // 1. RtlGetVersion from ntdll.dll (unaffected by manifest version lies)
    using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
    OSVERSIONINFOW osvi{};
    osvi.dwOSVersionInfoSize = sizeof(osvi);
    bool have_rtl_ver = false;
    if (HMODULE ntdll = ::GetModuleHandleW(L"ntdll.dll")) {
        const auto fn = reinterpret_cast<RtlGetVersionFn>(
            reinterpret_cast<void*>(::GetProcAddress(ntdll, "RtlGetVersion")));
        if (fn != nullptr && fn(&osvi) == 0) {
            have_rtl_ver = true;
            os.kernel = Field::of(
                "NT " + std::to_string(osvi.dwMajorVersion) + "." +
                std::to_string(osvi.dwMinorVersion) + "." +
                std::to_string(osvi.dwBuildNumber));
        }
    }

    // 2. Registry CurrentVersion
    std::string product_name;
    std::string display_version;
    std::string current_build;
    std::optional<uint32_t> ubr;

    HKEY key = nullptr;
    if (::RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                        L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
                        0,
                        KEY_READ,
                        &key) == ERROR_SUCCESS) {
        if (auto s = reg_read_string(key, L"ProductName")) {
            product_name = std::move(*s);
        }
        if (auto s = reg_read_string(key, L"DisplayVersion")) {
            display_version = clean_string(*s);
        }
        if (display_version.empty()) {
            if (auto s = reg_read_string(key, L"ReleaseId")) {
                display_version = clean_string(*s);
            }
        }
        if (auto s = reg_read_string(key, L"CurrentBuild")) {
            current_build = clean_string(*s);
        }
        ubr = reg_read_dword(key, L"UBR");
        ::RegCloseKey(key);
    }

    uint32_t build_num = have_rtl_ver ? static_cast<uint32_t>(osvi.dwBuildNumber) : 0;
    if (build_num == 0 && !current_build.empty()) {
        try {
            build_num = static_cast<uint32_t>(std::stoul(current_build));
        } catch (...) {
            build_num = 0;
        }
    }
    if (current_build.empty() && build_num > 0) {
        current_build = std::to_string(build_num);
    }

    if (build_num >= 22000) {
        const std::size_t pos = product_name.find("Windows 10");
        if (pos != std::string::npos) {
            product_name.replace(pos, 10, "Windows 11");
        }
    }
    os.name = Field::clean(product_name);

    // version = "<DisplayVersion> (build <build>.<UBR>)"
    if (!current_build.empty()) {
        std::string build_part = current_build;
        if (ubr.has_value()) {
            build_part += "." + std::to_string(*ubr);
        }
        if (!display_version.empty()) {
            os.version = Field::clean(display_version + " (build " + build_part + ")");
        } else {
            os.version = Field::clean("build " + build_part);
        }
    } else if (!display_version.empty()) {
        os.version = Field::clean(display_version);
    }

    const std::string arch = architecture_name();
    if (!arch.empty()) {
        os.architecture = Field::of(arch);
    }

    os.uptime = Field::of(format_duration(::GetTickCount64() / 1000ULL));

    return os;
}

}  // namespace sysinfo::win
