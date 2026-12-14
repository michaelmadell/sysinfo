#include <gtest/gtest.h>

#include <filesystem>

#include "collect/sources.h"
#include "model/diagnostics.h"
#include "util/strings.h"

namespace sysinfo {
namespace {

TEST(WinSourcesTest, SmbiosTableReadable) {
    Diagnostics d;
    auto src = make_platform_sources();
    ASSERT_TRUE(static_cast<bool>(src.smbios));
    auto s = src.smbios(d);
    ASSERT_TRUE(s.has_value());
    EXPECT_GE(s->major, 2u);
    EXPECT_FALSE(s->table.empty());
}

TEST(WinSourcesTest, AtLeastOneDiskWithCapacity) {
    auto src = make_platform_sources();
    ASSERT_TRUE(static_cast<bool>(src.disks));
    auto disks = src.disks();
    ASSERT_FALSE(disks.empty());
    EXPECT_TRUE(disks[0].capacity.ok());
}

TEST(WinSourcesTest, OsNameMentionsWindows) {
    auto src = make_platform_sources();
    ASSERT_TRUE(static_cast<bool>(src.os));
    auto os = src.os();
    ASSERT_TRUE(os.name.ok());
    EXPECT_TRUE(icontains(*os.name.value, "Windows"));
    EXPECT_TRUE(os.version.ok());
    EXPECT_TRUE(os.kernel.ok());
    EXPECT_TRUE(os.architecture.ok());
    EXPECT_TRUE(os.uptime.ok());
}

TEST(WinSourcesTest, HeaderMemoryCpuVolumesNetworkPopulated) {
    auto src = make_platform_sources();

    ASSERT_TRUE(static_cast<bool>(src.header));
    const auto hdr = src.header();
    EXPECT_TRUE(hdr.hostname.ok());
    ASSERT_TRUE(hdr.elevated.ok());
    EXPECT_TRUE(*hdr.elevated.value == "yes" || *hdr.elevated.value == "no");

    ASSERT_TRUE(static_cast<bool>(src.memory_totals));
    const auto mem = src.memory_totals();
    EXPECT_TRUE(mem.total.ok());
    EXPECT_TRUE(mem.available.ok());

    ASSERT_TRUE(static_cast<bool>(src.cpu));
    const auto cpu = src.cpu();
    EXPECT_TRUE(cpu.logical_processors.ok());
    EXPECT_TRUE(cpu.physical_cores.ok());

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
