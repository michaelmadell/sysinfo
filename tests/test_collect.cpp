#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "collect/collect.h"
#include "support/smbios_builder.h"

namespace sysinfo {
namespace {

bool has_diag(const std::vector<DiagEntry>& entries,
              const std::string& source,
              const std::string& status_substr) {
    for (const auto& e : entries) {
        if (e.source == source && e.status.find(status_substr) != std::string::npos) {
            return true;
        }
    }
    return false;
}

TEST(CollectTest, TimedOutSourceIsNaAndDiagnosed) {
    PlatformSources src;
    src.cpu = []() -> CpuInfo {
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        CpuInfo c;
        c.vendor = Field::of("GenuineIntel");
        return c;
    };

    CollectConfig cfg;
    cfg.timeout = std::chrono::milliseconds(50);

    const auto start = std::chrono::steady_clock::now();
    const SystemReport r = collect_report(src, cfg);
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - start);

    EXPECT_LT(elapsed.count(), 250);
    EXPECT_EQ(r.cpu.vendor.text(), "n/a (timed out)");
    EXPECT_TRUE(has_diag(r.diagnostics, "CPU", "timed out after 50 ms"));
}

TEST(CollectTest, ThrowingSourceIsDiagnosed) {
    PlatformSources src;
    src.os = []() -> OsInfo {
        throw std::runtime_error("boom");
    };
    src.firmware_mode = [](BiosInfo&) {
        throw std::runtime_error("fw boom");
    };
    src.smbios = [](Diagnostics&) -> std::optional<RawSmbios> {
        throw std::runtime_error("");
    };

    const SystemReport r = collect_report(src, CollectConfig{});
    EXPECT_FALSE(r.os.name.ok());
    EXPECT_EQ(r.os.name.text(), "n/a (error: boom)");
    EXPECT_TRUE(has_diag(r.diagnostics, "OS", "error: boom"));
    EXPECT_EQ(r.bios.boot_mode.text(), "n/a (error: fw boom)");
    EXPECT_TRUE(has_diag(r.diagnostics, "Firmware", "error: fw boom"));
    EXPECT_EQ(r.system.manufacturer.text(), "n/a (error: unknown exception)");
    EXPECT_TRUE(has_diag(r.diagnostics, "SMBIOS", "error: unknown exception"));
}

TEST(CollectTest, MissingSourceIsNotAvailable) {
    PlatformSources src;
    const SystemReport r = collect_report(src, CollectConfig{});
    EXPECT_TRUE(r.disks.empty());
    EXPECT_TRUE(has_diag(r.diagnostics, "Storage", "not available"));
    EXPECT_EQ(r.system.manufacturer.text(), "n/a (not available)");
    EXPECT_EQ(r.os.name.text(), "n/a (not available)");
}

TEST(CollectTest, SmbiosFillsCpuGaps) {
    // Type 4 length 0x26 (34 bytes after 4-byte header)
    std::vector<uint8_t> t4(0x26 - 4, 0);
    t4[0x04 - 4] = 1;     // socket
    t4[0x14 - 4] = 0xC0;  // max speed = 4800 MHz (0x12C0)
    t4[0x15 - 4] = 0x12;
    t4[0x18 - 4] = 0x41;  // populated + enabled
    t4[0x23 - 4] = 8;     // core count

    auto bytes = smbios::test::SmbiosBuilder{}
                     .add(4, t4, {"FCBGA1744"})
                     .bytes();

    PlatformSources src;
    src.cpu = []() -> CpuInfo {
        CpuInfo c;
        c.brand = Field::of("Intel Core i7");
        return c;
    };
    src.smbios = [bytes](Diagnostics&) -> std::optional<RawSmbios> {
        return RawSmbios{bytes, 3, 4};
    };

    const SystemReport r = collect_report(src, CollectConfig{});
    EXPECT_EQ(r.cpu.brand.text(), "Intel Core i7");
    EXPECT_EQ(r.cpu.max_clock.text(), "4.80 GHz");
    EXPECT_EQ(r.cpu.socket_designation.text(), "FCBGA1744");
    EXPECT_EQ(r.cpu.physical_cores.text(), "8");
    EXPECT_EQ(r.cpu.sockets.text(), "1");
    EXPECT_TRUE(has_diag(r.diagnostics, "SMBIOS", "ok (3.4, 2 structures)"));
}

TEST(CollectTest, SmbiosTruncatedReportsTruncatedInDiagnostic) {
    std::vector<uint8_t> t1(23, 0);
    t1[0x04 - 4] = 1;
    auto bytes = smbios::test::SmbiosBuilder{}.add(1, t1, {"congatec"}).bytes();
    // Truncate inside the Type 127 end-of-table header so only Type 1 is parsed.
    bytes.resize(bytes.size() - 4);

    PlatformSources src;
    src.smbios = [bytes](Diagnostics&) -> std::optional<RawSmbios> {
        return RawSmbios{bytes, 3, 4};
    };

    const SystemReport r = collect_report(src, CollectConfig{});
    EXPECT_TRUE(has_diag(r.diagnostics, "SMBIOS", "ok (3.4, 1 structures, truncated)"));
}

TEST(CollectTest, SmbiosAbsentUsesFallback) {
    PlatformSources src;
    src.smbios = [](Diagnostics& diag) -> std::optional<RawSmbios> {
        diag.add("SMBIOS", "requires root");
        return std::nullopt;
    };
    src.system_fallback = []() -> SystemInfo {
        SystemInfo s;
        s.product = Field::of("X");
        return s;
    };

    const SystemReport r = collect_report(src, CollectConfig{});
    EXPECT_EQ(r.system.product.text(), "X");
    EXPECT_EQ(r.memory.modules_status.text(), "n/a (requires root)");
    EXPECT_TRUE(has_diag(r.diagnostics, "SMBIOS", "requires root"));
}

TEST(CollectTest, HeaderHasVersionAndTimestamps) {
    PlatformSources src;
    src.header = []() -> ReportHeader {
        ReportHeader h;
        h.hostname = Field::of("HOST-A");
        h.elevated = Field::of("no");
        return h;
    };

    const SystemReport r = collect_report(src, CollectConfig{});
    EXPECT_FALSE(r.header.version_line.empty());
    EXPECT_EQ(r.header.collected_local.size(), 19u);
    EXPECT_EQ(r.header.collected_utc.size(), 19u);
    EXPECT_EQ(r.header.hostname.text(), "HOST-A");
    EXPECT_EQ(r.header.elevated.text(), "no");
}

TEST(CollectTest, VendorTimeoutDoesNotCorruptState) {
    PlatformSources src;
    src.vendor = [](SystemReport& r, Diagnostics& d) {
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        VendorModuleInfo m;
        m.board_name = Field::of("late");
        r.module = m;
        d.add("Vendor", "ok");
    };

    CollectConfig cfg;
    cfg.timeout = std::chrono::milliseconds(50);

    const SystemReport r = collect_report(src, cfg);
    EXPECT_FALSE(r.module.has_value());
    EXPECT_TRUE(has_diag(r.diagnostics, "Vendor", "timed out after 50 ms"));
}

}  // namespace
}  // namespace sysinfo
