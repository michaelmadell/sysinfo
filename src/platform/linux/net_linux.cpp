#include "platform/linux/linux_internal.h"

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <sys/socket.h>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "util/strings.h"

namespace sysinfo::linux_src {
namespace {

std::string_view trim_sv(std::string_view sv) {
    const auto first = sv.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos) {
        return {};
    }
    const auto last = sv.find_last_not_of(" \t\r\n");
    return sv.substr(first, last - first + 1);
}

std::optional<int64_t> parse_i64_sv(std::string_view sv) {
    const std::string_view t = trim_sv(sv);
    if (t.empty()) {
        return std::nullopt;
    }
    int64_t val = 0;
    const auto [ptr, ec] = std::from_chars(t.data(), t.data() + t.size(), val);
    if (ec != std::errc{} || ptr != t.data() + t.size()) {
        return std::nullopt;
    }
    return val;
}

Field format_link_speed_mbps(int64_t mbps) {
    if (mbps <= 0) {
        return Field::na("not reported");
    }
    const uint64_t bps = static_cast<uint64_t>(mbps) * 1000000ULL;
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
    std::snprintf(buf, sizeof(buf), "%lld Mbit/s", static_cast<long long>(mbps));
    return Field::of(buf);
}

Field format_mac_str(std::string_view raw) {
    const std::string_view t = trim_sv(raw);
    if (t.empty() || t == "00:00:00:00:00:00") {
        return Field::na("not reported");
    }
    std::string out(t);
    for (char& ch : out) {
        ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    }
    return Field::clean(out);
}

std::string parse_uevent_driver(std::string_view text) {
    std::size_t pos = 0;
    while (pos <= text.size()) {
        const std::size_t nl = text.find('\n', pos);
        const std::string_view line =
            (nl == std::string_view::npos) ? text.substr(pos) : text.substr(pos, nl - pos);
        const std::string_view trimmed = trim_sv(line);
        if (trimmed.starts_with("DRIVER=")) {
            return std::string(trimmed.substr(7));
        }
        if (nl == std::string_view::npos) {
            break;
        }
        pos = nl + 1;
    }
    return {};
}

void push_unique(std::vector<std::string>& vec, const std::string& val) {
    if (std::find(vec.begin(), vec.end(), val) == vec.end()) {
        vec.push_back(val);
    }
}

}  // namespace

std::vector<NetAdapter> read_adapters() {
    std::vector<NetAdapter> result;

    struct ifaddrs* ifap = nullptr;
    if (::getifaddrs(&ifap) != 0 || ifap == nullptr) {
        return result;
    }

    std::vector<std::string> order;
    std::map<std::string, NetAdapter> by_name;

    for (const struct ifaddrs* ifa = ifap; ifa != nullptr; ifa = ifa->ifa_next) {
        if (ifa->ifa_name == nullptr) {
            continue;
        }
        const std::string name(ifa->ifa_name);
        if (name == "lo") {
            continue;
        }

        auto it = by_name.find(name);
        if (it == by_name.end()) {
            order.push_back(name);
            NetAdapter adapter;
            adapter.name = Field::of(name);
            it = by_name.emplace(name, std::move(adapter)).first;
        }

        if (ifa->ifa_addr == nullptr) {
            continue;
        }

        if (ifa->ifa_addr->sa_family == AF_INET) {
            const auto* sin = reinterpret_cast<const struct sockaddr_in*>(ifa->ifa_addr);
            char ip_buf[INET_ADDRSTRLEN] = {};
            if (::inet_ntop(AF_INET, &sin->sin_addr, ip_buf, sizeof(ip_buf)) != nullptr) {
                push_unique(it->second.ipv4, ip_buf);
            }
        } else if (ifa->ifa_addr->sa_family == AF_INET6) {
            const auto* sin6 = reinterpret_cast<const struct sockaddr_in6*>(ifa->ifa_addr);
            char ip_buf[INET6_ADDRSTRLEN] = {};
            if (::inet_ntop(AF_INET6, &sin6->sin6_addr, ip_buf, sizeof(ip_buf)) != nullptr) {
                push_unique(it->second.ipv6, ip_buf);
            }
        }
    }

    ::freeifaddrs(ifap);

    for (const auto& name : order) {
        NetAdapter& adapter = by_name[name];
        const std::string sys_dir = "/sys/class/net/" + name;

        if (const auto uevent = read_text_file(sys_dir + "/device/uevent"); uevent.has_value()) {
            const std::string drv = parse_uevent_driver(*uevent);
            if (!drv.empty()) {
                adapter.description = Field::clean(drv);
            }
        }
        if (!adapter.description.ok()) {
            adapter.description = Field::na("not reported");
        }

        if (const auto mac_text = read_text_file(sys_dir + "/address"); mac_text.has_value()) {
            adapter.mac = format_mac_str(*mac_text);
        } else {
            adapter.mac = Field::na("not reported");
        }

        if (const auto state_text = read_text_file(sys_dir + "/operstate"); state_text.has_value()) {
            adapter.state = Field::clean(*state_text);
        } else {
            adapter.state = Field::na("not reported");
        }

        if (const auto speed_text = read_text_file(sys_dir + "/speed"); speed_text.has_value()) {
            if (const auto mbps = parse_i64_sv(*speed_text); mbps.has_value()) {
                adapter.speed = format_link_speed_mbps(*mbps);
            } else {
                adapter.speed = Field::na("not reported");
            }
        } else {
            adapter.speed = Field::na("not reported");
        }

        result.push_back(std::move(adapter));
    }

    return result;
}

}  // namespace sysinfo::linux_src
