#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "collect/cpuid.h"

namespace sysinfo {
namespace {

TEST(CpuidTest, ValidOnX86Host) {
    const auto c = read_cpuid();
#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
    EXPECT_TRUE(c.valid);
    EXPECT_FALSE(c.vendor.empty());
    EXPECT_FALSE(c.brand.empty());
    EXPECT_GT(c.family, 0u);
#else
    EXPECT_FALSE(c.valid);
#endif
}

TEST(CpuidTest, FeaturesFollowCanonicalOrder) {
    const auto c = read_cpuid();
    const std::vector<std::string> canonical = {
        "SSE4.2", "AES-NI", "AVX", "AVX2", "AVX-512F",
        "SHA", "VT-x", "AMD-V", "RDRAND", "Hypervisor"
    };
    std::size_t last_idx = 0;
    bool first = true;
    for (const auto& f : c.features) {
        const auto it = std::find(canonical.begin(), canonical.end(), f);
        ASSERT_NE(it, canonical.end()) << "Unexpected feature name: " << f;
        const std::size_t idx = static_cast<std::size_t>(it - canonical.begin());
        if (!first) {
            EXPECT_GT(idx, last_idx) << "Feature out of order: " << f;
        }
        last_idx = idx;
        first = false;
    }
}

}  // namespace
}  // namespace sysinfo
