#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "platform/windows/win_internal.h"

namespace sysinfo::win {

std::optional<RawSmbios> read_smbios(Diagnostics& diag) {
    constexpr DWORD kRsmbSignature = 0x52534D42u;  // 'RSMB'

    const UINT needed = ::GetSystemFirmwareTable(kRsmbSignature, 0, nullptr, 0);
    if (needed == 0) {
        diag.add("SMBIOS",
                 "GetSystemFirmwareTable failed (err " + std::to_string(::GetLastError()) + ")");
        return std::nullopt;
    }

    std::vector<uint8_t> blob(needed);
    const UINT written = ::GetSystemFirmwareTable(kRsmbSignature, 0, blob.data(), needed);
    if (written == 0) {
        diag.add("SMBIOS",
                 "GetSystemFirmwareTable failed (err " + std::to_string(::GetLastError()) + ")");
        return std::nullopt;
    }
    blob.resize(written);

    if (blob.size() < 8) {
        diag.add("SMBIOS", "SMBIOS RSMB table header truncated");
        return std::nullopt;
    }

    const uint8_t major = blob[1];
    const uint8_t minor = blob[2];
    const uint32_t declared_len = static_cast<uint32_t>(blob[4]) |
                                  (static_cast<uint32_t>(blob[5]) << 8) |
                                  (static_cast<uint32_t>(blob[6]) << 16) |
                                  (static_cast<uint32_t>(blob[7]) << 24);
    const std::size_t avail = blob.size() - 8;
    const std::size_t use_len = std::min<std::size_t>(avail, declared_len);

    RawSmbios raw;
    raw.major = major;
    raw.minor = minor;
    raw.table.assign(blob.begin() + 8,
                     blob.begin() + 8 + static_cast<std::ptrdiff_t>(use_len));
    return raw;
}

}  // namespace sysinfo::win
