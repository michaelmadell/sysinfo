#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "platform/linux/parsers.h"

namespace sysinfo::linuxp {
namespace {

std::string load_fixture(const std::string& name) {
    const std::filesystem::path path =
        std::filesystem::path(SYSINFO_TEST_FIXTURES_DIR) / "linux" / name;
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) {
        ADD_FAILURE() << "Failed to open fixture: " << path.string();
        return {};
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

TEST(LinuxParsersTest, OsRelease) {
    const std::string text = load_fixture("os-release");
    const auto kv = parse_os_release(text);
    ASSERT_TRUE(kv.count("PRETTY_NAME"));
    EXPECT_EQ(kv.at("PRETTY_NAME"), "Debian GNU/Linux 12 (bookworm)");
    ASSERT_TRUE(kv.count("NAME"));
    EXPECT_EQ(kv.at("NAME"), "Debian GNU/Linux");
    ASSERT_TRUE(kv.count("VERSION_CODENAME"));
    EXPECT_EQ(kv.at("VERSION_CODENAME"), "bookworm");
    ASSERT_TRUE(kv.count("SUPPORT_URL"));
    EXPECT_EQ(kv.at("SUPPORT_URL"), "https://www.debian.org/support");
    EXPECT_FALSE(kv.count("# Comment line should be ignored"));
}

TEST(LinuxParsersTest, Meminfo) {
    const std::string text = load_fixture("meminfo");
    EXPECT_EQ(meminfo_kb(text, "MemTotal"), std::optional<uint64_t>(16303864ull));
    EXPECT_EQ(meminfo_kb(text, "MemAvailable"), std::optional<uint64_t>(11234568ull));
    EXPECT_EQ(meminfo_kb(text, "SwapCached"), std::optional<uint64_t>(0ull));
    EXPECT_EQ(meminfo_kb(text, "DoesNotExist"), std::nullopt);
}

TEST(LinuxParsersTest, CpuinfoTopology) {
    const std::string text = load_fixture("cpuinfo");
    const CpuinfoSummary summary = parse_cpuinfo(text);
    EXPECT_EQ(summary.vendor, "GenuineIntel");
    EXPECT_EQ(summary.model_name, "11th Gen Intel(R) Core(TM) i5-1145GRE @ 2.60GHz");
    EXPECT_EQ(summary.cores.size(), 4u);
    EXPECT_EQ(summary.packages.size(), 1u);
    EXPECT_EQ(summary.logical, 8);
}

TEST(LinuxParsersTest, MountsFilterAndEscape) {
    const std::string text = load_fixture("mounts");
    const auto mounts = parse_mounts(text);
    ASSERT_EQ(mounts.size(), 3u);
    EXPECT_EQ(mounts[0].device, "/dev/sda1");
    EXPECT_EQ(mounts[0].mount, "/");
    EXPECT_EQ(mounts[0].fstype, "ext4");

    EXPECT_EQ(mounts[1].device, "/dev/sdb1");
    EXPECT_EQ(mounts[1].mount, "/mnt/my disk");
    EXPECT_EQ(mounts[1].fstype, "ext4");

    EXPECT_EQ(mounts[2].device, "/dev/nvme0n1p1");
    EXPECT_EQ(mounts[2].mount, "/boot/efi");
    EXPECT_EQ(mounts[2].fstype, "vfat");
}

TEST(LinuxParsersTest, Uptime) {
    const std::string text = load_fixture("uptime");
    EXPECT_EQ(parse_uptime_seconds(text), std::optional<uint64_t>(12345ull));
    EXPECT_EQ(parse_uptime_seconds("0.99 0.50\n"), std::optional<uint64_t>(0ull));
    EXPECT_EQ(parse_uptime_seconds(""), std::nullopt);
    EXPECT_EQ(parse_uptime_seconds("not_a_number 1.0"), std::nullopt);
}

TEST(LinuxParsersTest, CacheSumDedup) {
    std::vector<CacheEntry> entries;
    // 4 physical cores, 2 logical threads each sharing L1/L2 per core and L3 across 0-7.
    const char* core_lists[4] = {"0,4", "1,5", "2,6", "3,7"};
    for (int cpu = 0; cpu < 8; ++cpu) {
        const std::string core_list = core_lists[cpu % 4];
        entries.push_back({1, "Data", 48, core_list});
        entries.push_back({1, "Instruction", 32, core_list});
        entries.push_back({2, "Unified", 1280, core_list});
        entries.push_back({3, "Unified", 12288, "0-7"});
    }
    const auto sums = sum_caches(entries);
    ASSERT_TRUE(sums.count(1));
    ASSERT_TRUE(sums.count(2));
    ASSERT_TRUE(sums.count(3));
    EXPECT_EQ(sums.at(1), 320ull);
    EXPECT_EQ(sums.at(2), 5120ull);
    EXPECT_EQ(sums.at(3), 12288ull);
}

TEST(LinuxParsersTest, BusClassification) {
    EXPECT_EQ(classify_block_bus("nvme0n1", "", ""), "NVMe");
    EXPECT_EQ(classify_block_bus("mmcblk0", "", "MMC"), "eMMC");
    EXPECT_EQ(classify_block_bus("mmcblk1", "", "SD"), "SD");
    EXPECT_EQ(classify_block_bus(
                  "sdb",
                  "/sys/devices/pci0000:00/0000:00:14.0/usb2/2-1/2-1:1.0/host0/target0:0:0/0:0:0:0/block/sdb",
                  ""),
              "USB");
    EXPECT_EQ(classify_block_bus(
                  "sda",
                  "/sys/devices/pci0000:00/0000:00:17.0/ata1/host0/target0:0:0/0:0:0:0/block/sda",
                  ""),
              "SATA");
    EXPECT_EQ(classify_block_bus(
                  "vda",
                  "/sys/devices/pci0000:00/0000:00:03.0/virtio1/block/vda",
                  ""),
              "Other");
}

TEST(LinuxParsersTest, SkipVirtualBlockDevices) {
    EXPECT_TRUE(skip_block_device("loop0"));
    EXPECT_TRUE(skip_block_device("ram0"));
    EXPECT_TRUE(skip_block_device("zram0"));
    EXPECT_TRUE(skip_block_device("dm-1"));
    EXPECT_TRUE(skip_block_device("sr0"));
    EXPECT_TRUE(skip_block_device("fd0"));

    EXPECT_FALSE(skip_block_device("sda"));
    EXPECT_FALSE(skip_block_device("nvme0n1"));
    EXPECT_FALSE(skip_block_device("mmcblk0"));
}

TEST(LinuxParsersTest, SecureBootEfivar) {
    const std::vector<uint8_t> enabled = {7, 0, 0, 0, 1};
    const std::vector<uint8_t> disabled = {7, 0, 0, 0, 0};
    const std::vector<uint8_t> truncated = {7};
    const std::vector<uint8_t> empty = {};

    EXPECT_EQ(parse_secure_boot_efivar(enabled), std::optional<bool>(true));
    EXPECT_EQ(parse_secure_boot_efivar(disabled), std::optional<bool>(false));
    EXPECT_EQ(parse_secure_boot_efivar(truncated), std::nullopt);
    EXPECT_EQ(parse_secure_boot_efivar(empty), std::nullopt);
}

TEST(LinuxParsersTest, DmiSysfsPermissionDeniedGivesRequiresRoot) {
    const std::map<std::string, ReadResult> files = {
        {"/sys/class/dmi/id/sys_vendor", {ReadStatus::Ok, "congatec\n"}},
        {"/sys/class/dmi/id/product_serial", {ReadStatus::PermissionDenied, ""}},
        {"/sys/class/dmi/id/chassis_type", {ReadStatus::Ok, "34\n"}},
        {"/sys/class/dmi/id/board_vendor", {ReadStatus::Ok, "congatec\n"}},
        {"/sys/class/dmi/id/board_name", {ReadStatus::Ok, "conga-TC675\n"}},
        {"/sys/class/dmi/id/board_serial", {ReadStatus::PermissionDenied, ""}},
        {"/sys/class/dmi/id/bios_vendor", {ReadStatus::Ok, "American Megatrends Inc.\n"}},
        {"/sys/class/dmi/id/bios_version", {ReadStatus::Ok, "TC675R100\n"}},
        {"/sys/class/dmi/id/bios_date", {ReadStatus::Ok, "05/12/2025\n"}},
    };
    const FileReader reader = [&](const std::string& path) -> ReadResult {
        auto it = files.find(path);
        if (it != files.end()) {
            return it->second;
        }
        return {ReadStatus::NotFound, ""};
    };

    const SystemInfo sys = read_dmi_sysfs_system(reader);
    EXPECT_EQ(sys.manufacturer.text(), "congatec");
    EXPECT_EQ(sys.serial.text(), "n/a (requires root)");
    EXPECT_EQ(sys.chassis_type.text(), "Embedded PC");
    EXPECT_EQ(sys.product.text(), "n/a (not reported)");

    const auto boards = read_dmi_sysfs_board(reader);
    ASSERT_EQ(boards.size(), 1u);
    EXPECT_EQ(boards[0].manufacturer.text(), "congatec");
    EXPECT_EQ(boards[0].product.text(), "conga-TC675");
    EXPECT_EQ(boards[0].serial.text(), "n/a (requires root)");
    EXPECT_EQ(boards[0].asset_tag.text(), "n/a (not reported)");

    const BiosInfo bios = read_dmi_sysfs_bios(reader);
    EXPECT_EQ(bios.vendor.text(), "American Megatrends Inc.");
    EXPECT_EQ(bios.version.text(), "TC675R100");
    EXPECT_EQ(bios.release_date.text(), "05/12/2025");
}

TEST(LinuxParsersTest, PciVendorName) {
    EXPECT_EQ(pci_vendor_name(0x8086), "Intel");
    EXPECT_EQ(pci_vendor_name(0xabcd), "0xabcd");
}

}  // namespace
}  // namespace sysinfo::linuxp
