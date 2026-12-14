#include "collect/cpuid.h"

#include <cstring>

#include "util/strings.h"

#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
#define SYSINFO_X86 1
#if defined(_MSC_VER)
#include <intrin.h>
#else
#include <cpuid.h>
#endif
#else
#define SYSINFO_X86 0
#endif

namespace sysinfo {

#if SYSINFO_X86
namespace {

void cpuid_query(uint32_t leaf, uint32_t subleaf, uint32_t regs[4]) {
#if defined(_MSC_VER)
    int r[4] = {0, 0, 0, 0};
    __cpuidex(r, static_cast<int>(leaf), static_cast<int>(subleaf));
    regs[0] = static_cast<uint32_t>(r[0]);
    regs[1] = static_cast<uint32_t>(r[1]);
    regs[2] = static_cast<uint32_t>(r[2]);
    regs[3] = static_cast<uint32_t>(r[3]);
#else
    __cpuid_count(leaf, subleaf, regs[0], regs[1], regs[2], regs[3]);
#endif
}

}  // namespace
#endif

CpuidInfo read_cpuid() {
    CpuidInfo info;
#if SYSINFO_X86
    uint32_t regs[4] = {0, 0, 0, 0};

    // Leaf 0: max basic leaf and vendor ID (EBX, EDX, ECX)
    cpuid_query(0, 0, regs);
    const uint32_t max_basic = regs[0];
    char vendor_buf[13] = {};
    std::memcpy(vendor_buf + 0, &regs[1], 4);
    std::memcpy(vendor_buf + 4, &regs[3], 4);
    std::memcpy(vendor_buf + 8, &regs[2], 4);
    info.vendor = clean_string(vendor_buf);

    bool has_sse42 = false;
    bool has_aesni = false;
    bool has_avx = false;
    bool has_avx2 = false;
    bool has_avx512f = false;
    bool has_sha = false;
    bool has_vtx = false;
    bool has_amdv = false;
    bool has_rdrand = false;
    bool has_hypervisor = false;

    if (max_basic >= 1) {
        cpuid_query(1, 0, regs);
        const uint32_t eax = regs[0];
        const uint32_t ecx = regs[2];

        const uint32_t stepping = eax & 0xFu;
        const uint32_t base_model = (eax >> 4) & 0xFu;
        const uint32_t base_family = (eax >> 8) & 0xFu;
        const uint32_t ext_model = (eax >> 16) & 0xFu;
        const uint32_t ext_family = (eax >> 20) & 0xFFu;

        info.stepping = stepping;
        info.family = (base_family == 0xFu) ? (base_family + ext_family) : base_family;
        info.model = (base_family == 0x6u || base_family == 0xFu)
                         ? ((ext_model << 4) | base_model)
                         : base_model;

        has_sse42 = (ecx & (1u << 20)) != 0;
        has_aesni = (ecx & (1u << 25)) != 0;
        has_avx = (ecx & (1u << 28)) != 0;
        has_vtx = (ecx & (1u << 5)) != 0;
        has_rdrand = (ecx & (1u << 30)) != 0;
        has_hypervisor = (ecx & (1u << 31)) != 0;
    }

    if (max_basic >= 7) {
        cpuid_query(7, 0, regs);
        const uint32_t ebx = regs[1];
        has_avx2 = (ebx & (1u << 5)) != 0;
        has_avx512f = (ebx & (1u << 16)) != 0;
        has_sha = (ebx & (1u << 29)) != 0;
    }

    // Extended leaves
    cpuid_query(0x80000000u, 0, regs);
    const uint32_t max_ext = regs[0];

    if (max_ext >= 0x80000001u) {
        cpuid_query(0x80000001u, 0, regs);
        const uint32_t ecx = regs[2];
        has_amdv = (ecx & (1u << 2)) != 0;
    }

    if (max_ext >= 0x80000004u) {
        char brand_buf[49] = {};
        for (uint32_t i = 0; i < 3; ++i) {
            cpuid_query(0x80000002u + i, 0, regs);
            std::memcpy(brand_buf + i * 16, regs, 16);
        }
        info.brand = clean_string(brand_buf);
    }

    // Exact canonical order: SSE4.2, AES-NI, AVX, AVX2, AVX-512F, SHA, VT-x, AMD-V, RDRAND, Hypervisor
    if (has_sse42) info.features.emplace_back("SSE4.2");
    if (has_aesni) info.features.emplace_back("AES-NI");
    if (has_avx) info.features.emplace_back("AVX");
    if (has_avx2) info.features.emplace_back("AVX2");
    if (has_avx512f) info.features.emplace_back("AVX-512F");
    if (has_sha) info.features.emplace_back("SHA");
    if (has_vtx) info.features.emplace_back("VT-x");
    if (has_amdv) info.features.emplace_back("AMD-V");
    if (has_rdrand) info.features.emplace_back("RDRAND");
    if (has_hypervisor) info.features.emplace_back("Hypervisor");

    info.valid = true;
#endif
    return info;
}

}  // namespace sysinfo
