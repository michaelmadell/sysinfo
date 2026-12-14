#pragma once

#include <cstdint>
#include <string>

namespace sysinfo {

std::string format_bytes_iec(uint64_t bytes);
std::string format_bytes_si(uint64_t bytes);
std::string format_mhz(uint32_t mhz);
std::string format_duration(uint64_t seconds);
std::string pci_vendor_name(uint16_t id);

}  // namespace sysinfo
