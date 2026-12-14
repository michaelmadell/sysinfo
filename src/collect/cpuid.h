#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace sysinfo {

struct CpuidInfo {
    std::string vendor;
    std::string brand;
    uint32_t family = 0;
    uint32_t model = 0;
    uint32_t stepping = 0;
    std::vector<std::string> features;
    bool valid = false;
};

CpuidInfo read_cpuid();

}  // namespace sysinfo
