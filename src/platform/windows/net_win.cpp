#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

#include "platform/windows/win_internal.h"
#include "util/win_utf8.h"

namespace sysinfo::win {
namespace {

Field format_mac(const BYTE* addr, ULONG len) {
    if (addr == nullptr || len == 0) {
        return Field::na("not reported");
    }
    std::string out;
    out.reserve(len * 3);
    char byte_buf[4];
    for (ULONG i = 0; i < len; ++i) {
        if (i > 0) {
            out.push_back(':');
        }
        std::snprintf(byte_buf, sizeof(byte_buf), "%02X", static_cast<unsigned int>(addr[i]));
        out.append(byte_buf);
    }
    return Field::of(std::move(out));
}

Field format_link_speed(ULONG64 bps) {
    if (bps == 0 || bps == (std::numeric_limits<ULONG64>::max)()) {
        return Field::na("not reported");
    }
    char buf[64];
    if (bps >= 1000000000ULL) {
        if (bps % 1000000000ULL == 0) {
            std::snprintf(buf, sizeof(buf), "%llu Gbit/s",
                          static_cast<unsigned long long>(bps / 1000000000ULL));
        } else {
            std::snprintf(buf, sizeof(buf), "%.1f Gbit/s",
                          static_cast<double>(bps) / 1000000000.0);
        }
        return Field::of(buf);
    }
    if (bps >= 1000000ULL) {
        if (bps % 1000000ULL == 0) {
            std::snprintf(buf, sizeof(buf), "%llu Mbit/s",
                          static_cast<unsigned long long>(bps / 1000000ULL));
        } else {
            std::snprintf(buf, sizeof(buf), "%.1f Mbit/s",
                          static_cast<double>(bps) / 1000000.0);
        }
        return Field::of(buf);
    }
    if (bps >= 1000ULL) {
        std::snprintf(buf, sizeof(buf), "%llu Kbit/s",
                      static_cast<unsigned long long>(bps / 1000ULL));
        return Field::of(buf);
    }
    std::snprintf(buf, sizeof(buf), "%llu bit/s", static_cast<unsigned long long>(bps));
    return Field::of(buf);
}

}  // namespace

std::vector<NetAdapter> read_adapters() {
    std::vector<NetAdapter> result;

    ULONG buf_len = 16384;
    std::vector<uint8_t> buf;
    ULONG ret = ERROR_BUFFER_OVERFLOW;

    for (int attempt = 0; attempt < 4 && ret == ERROR_BUFFER_OVERFLOW; ++attempt) {
        buf.resize(buf_len);
        auto* addrs = reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buf.data());
        ret = ::GetAdaptersAddresses(
            AF_UNSPEC, GAA_FLAG_INCLUDE_PREFIX, nullptr, addrs, &buf_len);
    }

    if (ret != ERROR_SUCCESS) {
        return result;
    }

    for (const IP_ADAPTER_ADDRESSES* a = reinterpret_cast<const IP_ADAPTER_ADDRESSES*>(buf.data());
         a != nullptr;
         a = a->Next) {
        if (a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) {
            continue;
        }

        NetAdapter out;
        out.name = Field::clean(wide_to_utf8(a->FriendlyName ? a->FriendlyName : L""));
        out.description = Field::clean(wide_to_utf8(a->Description ? a->Description : L""));
        out.mac = format_mac(a->PhysicalAddress, a->PhysicalAddressLength);
        out.state = (a->OperStatus == IfOperStatusUp) ? Field::of("up") : Field::of("down");
        out.speed = format_link_speed(a->TransmitLinkSpeed);

        for (const IP_ADAPTER_UNICAST_ADDRESS* ua = a->FirstUnicastAddress;
             ua != nullptr;
             ua = ua->Next) {
            const SOCKADDR* sa = ua->Address.lpSockaddr;
            if (sa == nullptr) {
                continue;
            }
            if (sa->sa_family == AF_INET) {
                const auto* sin = reinterpret_cast<const sockaddr_in*>(sa);
                char ip_buf[INET_ADDRSTRLEN] = {};
                if (::inet_ntop(AF_INET, &sin->sin_addr, ip_buf, sizeof(ip_buf)) != nullptr) {
                    out.ipv4.emplace_back(ip_buf);
                }
            } else if (sa->sa_family == AF_INET6) {
                const auto* sin6 = reinterpret_cast<const sockaddr_in6*>(sa);
                char ip_buf[INET6_ADDRSTRLEN] = {};
                if (::inet_ntop(AF_INET6, &sin6->sin6_addr, ip_buf, sizeof(ip_buf)) != nullptr) {
                    out.ipv6.emplace_back(ip_buf);
                }
            }
        }

        result.push_back(std::move(out));
    }

    return result;
}

}  // namespace sysinfo::win
