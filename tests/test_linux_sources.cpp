#include <gtest/gtest.h>
#include <unistd.h>

#include <filesystem>
#include <string>

#include "collect/sources.h"
#include "model/diagnostics.h"
#include "util/strings.h"

namespace sysinfo {
namespace {

TEST(LinuxSourcesTest, OsNameNotEmpty) {
    auto src = make_platform_sources();
    ASSERT_TRUE(static_cast<bool>(src.os));
    auto os = src.os();
    EXPECT_TRUE(os.name.ok());
    EXPECT_TRUE(os.kernel.ok());
    EXPECT_TRUE(os.architecture.ok());
    EXPECT_TRUE(os.uptime.ok());
}

TEST(LinuxSourcesTest, MemoryTotalPresent) {
    auto src = make_platform_sources();
    ASSERT_TRUE(static_cast<bool>(src.memory_totals));
    auto mem = src.memory_totals();
    EXPECT_TRUE(mem.total.ok());
    EXPECT_TRUE(mem.available.ok());
}

TEST(LinuxSourcesTest, SmbiosOrFallback) {
    auto src = make_platform_sources();
    ASSERT_TRUE(static_cast<bool>(src.smbios));
    ASSERT_TRUE(static_cast<bool>(src.system_fallback));
    ASSERT_TRUE(static_cast<bool>(src.baseboards_fallback));
    ASSERT_TRUE(static_cast<bool>(src.bios_fallback));

    Diagnostics diag;
    auto smbios = src.smbios(diag);

    std::error_code ec;
    const bool has_dmi_table =
        std::filesystem::exists("/sys/firmware/dmi/tables/smbios_entry_point", ec);
    if (has_dmi_table) {
        if (::geteuid() == 0) {
            EXPECT_TRUE(smbios.has_value());
        } else {
            EXPECT_FALSE(smbios.has_value());
            bool found_requires_root = false;
            for (const auto& entry : diag.entries()) {
                if (entry.source == "SMBIOS" && icontains(entry.status, "requires root")) {
                    found_requires_root = true;
                }
            }
            EXPECT_TRUE(found_requires_root);
        }
    } else {
        EXPECT_FALSE(smbios.has_value());
        bool found_smbios_diag = false;
        for (const auto& entry : diag.entries()) {
            if (entry.source == "SMBIOS" && !entry.status.empty()) {
                found_smbios_diag = true;
            }
        }
        EXPECT_TRUE(found_smbios_diag);
    }

    auto sys = src.system_fallback();
    const std::string mfg_text = sys.manufacturer.text();
    EXPECT_TRUE(sys.manufacturer.ok() || mfg_text.starts_with("n/a ("));
}

TEST(LinuxSourcesTest, HeaderCpuVolumesFirmwareAndExeDirPopulated) {
    auto src = make_platform_sources();

    ASSERT_TRUE(static_cast<bool>(src.header));
    const auto hdr = src.header();
    EXPECT_TRUE(hdr.hostname.ok());
    ASSERT_TRUE(hdr.elevated.ok());
    EXPECT_TRUE(*hdr.elevated.value == "yes" || *hdr.elevated.value == "no");

    ASSERT_TRUE(static_cast<bool>(src.cpu));
    const auto cpu = src.cpu();
    EXPECT_TRUE(cpu.logical_processors.ok());

    ASSERT_TRUE(static_cast<bool>(src.volumes));
    const auto vols = src.volumes();
    EXPECT_FALSE(vols.empty());

    ASSERT_TRUE(static_cast<bool>(src.firmware_mode));
    BiosInfo bios;
    src.firmware_mode(bios);
    EXPECT_TRUE(bios.boot_mode.ok());

    EXPECT_FALSE(executable_dir().empty());
}

}  // namespace
}  // namespace sysinfo
