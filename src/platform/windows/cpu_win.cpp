#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

#include "collect/cpuid.h"
#include "platform/windows/win_internal.h"
#include "util/format.h"

namespace sysinfo::win {
namespace {

std::optional<uint32_t> read_base_clock_mhz() {
    HKEY key = nullptr;
    if (::RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                        L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
                        0,
                        KEY_READ,
                        &key) != ERROR_SUCCESS) {
        return std::nullopt;
    }
    DWORD val = 0;
    DWORD type = 0;
    DWORD size = sizeof(val);
    const LSTATUS st = ::RegQueryValueExW(
        key, L"~MHz", nullptr, &type, reinterpret_cast<LPBYTE>(&val), &size);
    ::RegCloseKey(key);
    if (st == ERROR_SUCCESS && type == REG_DWORD && val > 0) {
        return static_cast<uint32_t>(val);
    }
    return std::nullopt;
}

}  // namespace

CpuInfo read_cpu() {
    CpuInfo cpu;

    const CpuidInfo cpuid = read_cpuid();
    if (cpuid.valid) {
        cpu.vendor = Field::clean(cpuid.vendor);
        cpu.brand = Field::clean(cpuid.brand);
        cpu.family_model_stepping = Field::of(
            "Family " + std::to_string(cpuid.family) +
            ", Model " + std::to_string(cpuid.model) +
            ", Stepping " + std::to_string(cpuid.stepping));
        if (!cpuid.features.empty()) {
            std::string feats;
            for (std::size_t i = 0; i < cpuid.features.size(); ++i) {
                if (i > 0) {
                    feats.append(", ");
                }
                feats.append(cpuid.features[i]);
            }
            cpu.features = Field::of(std::move(feats));
        }
    }

    DWORD len = 0;
    ::GetLogicalProcessorInformationEx(RelationAll, nullptr, &len);
    if (::GetLastError() == ERROR_INSUFFICIENT_BUFFER && len > 0) {
        std::vector<uint8_t> buf(len);
        auto* info = reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buf.data());
        if (::GetLogicalProcessorInformationEx(RelationAll, info, &len) != 0) {
            uint32_t cores = 0;
            uint32_t packages = 0;
            uint64_t l1_bytes = 0;
            uint64_t l2_bytes = 0;
            uint64_t l3_bytes = 0;

            DWORD offset = 0;
            while (offset < len) {
                const auto* entry = reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(
                    buf.data() + offset);
                if (entry->Size == 0 || offset + entry->Size > len) {
                    break;
                }
                switch (entry->Relationship) {
                    case RelationProcessorCore:
                        ++cores;
                        break;
                    case RelationProcessorPackage:
                        ++packages;
                        break;
                    case RelationCache:
                        if (entry->Cache.Level == 1) {
                            l1_bytes += entry->Cache.CacheSize;
                        } else if (entry->Cache.Level == 2) {
                            l2_bytes += entry->Cache.CacheSize;
                        } else if (entry->Cache.Level == 3) {
                            l3_bytes += entry->Cache.CacheSize;
                        }
                        break;
                    default:
                        break;
                }
                offset += entry->Size;
            }

            if (cores > 0) {
                cpu.physical_cores = Field::of(std::to_string(cores));
            }
            if (packages > 0) {
                cpu.sockets = Field::of(std::to_string(packages));
            }
            if (l1_bytes > 0) {
                cpu.l1_cache = Field::of(format_bytes_iec(l1_bytes));
            }
            if (l2_bytes > 0) {
                cpu.l2_cache = Field::of(format_bytes_iec(l2_bytes));
            }
            if (l3_bytes > 0) {
                cpu.l3_cache = Field::of(format_bytes_iec(l3_bytes));
            }
        }
    }

    const DWORD logical = ::GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    if (logical > 0) {
        cpu.logical_processors = Field::of(std::to_string(logical));
    }

    if (const auto mhz = read_base_clock_mhz(); mhz.has_value()) {
        cpu.base_clock = Field::of(format_mhz(*mhz));
    }

    return cpu;
}

}  // namespace sysinfo::win
