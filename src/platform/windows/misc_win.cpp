#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "collect/sources.h"
#include "platform/windows/win_internal.h"
#include "util/format.h"
#include "util/win_utf8.h"

namespace sysinfo::win {
namespace {

std::optional<uint16_t> parse_pci_vendor_from_device_id(std::string_view dev_id) {
    // Search case-insensitively for "VEN_" followed by 4 hex digits
    if (dev_id.size() < 8) {
        return std::nullopt;
    }
    for (std::size_t i = 0; i + 8 <= dev_id.size(); ++i) {
        const unsigned char c0 = static_cast<unsigned char>(dev_id[i]);
        const unsigned char c1 = static_cast<unsigned char>(dev_id[i + 1]);
        const unsigned char c2 = static_cast<unsigned char>(dev_id[i + 2]);
        if ((c0 == 'V' || c0 == 'v') &&
            (c1 == 'E' || c1 == 'e') &&
            (c2 == 'N' || c2 == 'n') &&
            dev_id[i + 3] == '_') {
            uint16_t val = 0;
            bool ok = true;
            for (std::size_t j = 0; j < 4; ++j) {
                const unsigned char ch = static_cast<unsigned char>(dev_id[i + 4 + j]);
                uint16_t digit = 0;
                if (ch >= '0' && ch <= '9') {
                    digit = static_cast<uint16_t>(ch - '0');
                } else if (ch >= 'a' && ch <= 'f') {
                    digit = static_cast<uint16_t>(10 + (ch - 'a'));
                } else if (ch >= 'A' && ch <= 'F') {
                    digit = static_cast<uint16_t>(10 + (ch - 'A'));
                } else {
                    ok = false;
                    break;
                }
                val = static_cast<uint16_t>((val << 4) | digit);
            }
            if (ok) {
                return val;
            }
        }
    }
    return std::nullopt;
}

}  // namespace

ReportHeader read_header() {
    ReportHeader h;

    DWORD size = 0;
    ::GetComputerNameExW(ComputerNameDnsHostname, nullptr, &size);
    if (size > 0) {
        std::wstring buf(size, L'\0');
        if (::GetComputerNameExW(ComputerNameDnsHostname, buf.data(), &size) != 0 && size > 0) {
            h.hostname = Field::clean(wide_to_utf8(std::wstring_view(buf.data(), size)));
        }
    }
    if (!h.hostname.ok()) {
        h.hostname = Field::na("not reported");
    }

    HANDLE token = nullptr;
    if (::OpenProcessToken(::GetCurrentProcess(), TOKEN_QUERY, &token) != 0) {
        TOKEN_ELEVATION elev{};
        DWORD ret_len = 0;
        if (::GetTokenInformation(token, TokenElevation, &elev, sizeof(elev), &ret_len) != 0) {
            h.elevated = elev.TokenIsElevated ? Field::of("yes") : Field::of("no");
        }
        ::CloseHandle(token);
    }
    if (!h.elevated.ok()) {
        h.elevated = Field::na("not reported");
    }

    return h;
}

MemoryInfo read_memory_totals() {
    MemoryInfo mem;
    MEMORYSTATUSEX ms{};
    ms.dwLength = sizeof(ms);
    if (::GlobalMemoryStatusEx(&ms) != 0) {
        mem.total = Field::of(format_bytes_iec(ms.ullTotalPhys));
        mem.available = Field::of(format_bytes_iec(ms.ullAvailPhys));
    }
    return mem;
}

std::vector<GpuInfo> read_gpus() {
    std::vector<GpuInfo> gpus;
    std::set<std::string> seen;

    for (DWORD dev_num = 0; dev_num < 64; ++dev_num) {
        DISPLAY_DEVICEW dd{};
        dd.cb = sizeof(dd);
        if (::EnumDisplayDevicesW(nullptr, dev_num, &dd, 0) == 0) {
            break;
        }
        if ((dd.StateFlags & DISPLAY_DEVICE_MIRRORING_DRIVER) != 0) {
            continue;
        }

        Field name = Field::clean(wide_to_utf8(dd.DeviceString));
        if (!name.ok()) {
            continue;
        }
        if (!seen.insert(*name.value).second) {
            continue;
        }

        GpuInfo gpu;
        gpu.name = std::move(name);
        const std::string dev_id = wide_to_utf8(dd.DeviceID);
        if (const auto ven = parse_pci_vendor_from_device_id(dev_id); ven.has_value()) {
            gpu.vendor = Field::clean(pci_vendor_name(*ven));
        } else {
            gpu.vendor = Field::na("not reported");
        }
        gpus.push_back(std::move(gpu));
    }

    return gpus;
}

void read_firmware_mode(BiosInfo& bios) {
    FIRMWARE_TYPE fw_type = FirmwareTypeUnknown;
    if (::GetFirmwareType(&fw_type) != 0) {
        if (fw_type == FirmwareTypeUefi) {
            bios.boot_mode = Field::of("UEFI");
        } else if (fw_type == FirmwareTypeBios) {
            bios.boot_mode = Field::of("Legacy BIOS");
        } else {
            bios.boot_mode = Field::na("not reported");
        }
    } else {
        bios.boot_mode = Field::na("not reported");
    }

    HKEY key = nullptr;
    if (::RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                        L"SYSTEM\\CurrentControlSet\\Control\\SecureBoot\\State",
                        0,
                        KEY_READ,
                        &key) == ERROR_SUCCESS) {
        DWORD val = 0;
        DWORD type = 0;
        DWORD size = sizeof(val);
        const LSTATUS st = ::RegQueryValueExW(
            key, L"UEFISecureBootEnabled", nullptr, &type,
            reinterpret_cast<LPBYTE>(&val), &size);
        ::RegCloseKey(key);
        if (st == ERROR_SUCCESS && type == REG_DWORD) {
            bios.secure_boot = (val != 0) ? Field::of("enabled") : Field::of("disabled");
        } else {
            bios.secure_boot = Field::na("not reported");
        }
    } else {
        bios.secure_boot = Field::na("not reported");
    }
}

}  // namespace sysinfo::win

namespace sysinfo {

std::filesystem::path executable_dir() {
    std::wstring buf(260, L'\0');
    while (true) {
        const DWORD len = ::GetModuleFileNameW(
            nullptr, buf.data(), static_cast<DWORD>(buf.size()));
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
}

}  // namespace sysinfo
