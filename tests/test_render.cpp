#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "render/text_report.h"

namespace sysinfo {
namespace {

bool contains_line(const std::vector<ReportLine>& lines, const std::string& exact) {
    for (const auto& l : lines) {
        if (l.text == exact) {
            return true;
        }
    }
    return false;
}

TEST(DeviceTypeTest, ChassisAndProductOnly) {
    SystemReport r;
    r.system.chassis_type = Field::of("Embedded PC");
    r.system.manufacturer = Field::of("congatec");
    r.system.product = Field::of("conga-TC675");
    EXPECT_EQ(device_type_summary(r), "Embedded PC - congatec conga-TC675");
}

TEST(DeviceTypeTest, WithModuleAndPlatform) {
    SystemReport r;
    r.system.chassis_type = Field::of("Embedded PC");
    r.system.manufacturer = Field::of("congatec");
    r.system.product = Field::of("conga-TC675");

    VendorModuleInfo mod;
    mod.source = "EAPI";
    mod.manufacturer = Field::of("congatec");
    mod.board_name = Field::of("conga-TC675");
    mod.platform_type = Field::of("COM Express Type 6");
    r.module = mod;

    EXPECT_EQ(
        device_type_summary(r),
        "Embedded PC - congatec conga-TC675, module: congatec conga-TC675 (COM Express Type 6)");
}

TEST(DeviceTypeTest, MissingChassis) {
    SystemReport r;
    r.system.chassis_type = Field::na("not reported");
    r.system.manufacturer = Field::of("congatec");
    r.system.product = Field::of("conga-TC675");
    EXPECT_EQ(device_type_summary(r), "congatec conga-TC675");
}

TEST(DeviceTypeTest, NothingUsable) {
    SystemReport r;
    EXPECT_EQ(device_type_summary(r), "n/a (not reported)");
}

TEST(DeviceTypeTest, ChassisOnlyWithoutSystemIdent) {
    SystemReport r;
    r.system.chassis_type = Field::of("Mini PC");
    EXPECT_EQ(device_type_summary(r), "Mini PC");
}

TEST(DeviceTypeTest, ModuleOnlyWhenSystemMissing) {
    SystemReport r;
    VendorModuleInfo mod;
    mod.source = "CGOS";
    mod.board_name = Field::of("conga-TC675");
    r.module = mod;
    EXPECT_EQ(device_type_summary(r), "module: conga-TC675");
}

TEST(CarrierTest, DifferentProductIsCarrier) {
    BaseboardInfo bb;
    bb.product = Field::of("conga-TEVAL");
    VendorModuleInfo mod;
    mod.board_name = Field::of("conga-TC675");
    EXPECT_TRUE(is_carrier(bb, mod));
}

TEST(CarrierTest, SameProductIsNotCarrier) {
    BaseboardInfo bb;
    bb.product = Field::of("conga-TC675 rev B");
    VendorModuleInfo mod;
    mod.board_name = Field::of("conga-TC675");
    EXPECT_FALSE(is_carrier(bb, mod));
}

TEST(CarrierTest, NoModuleNeverCarrier) {
    BaseboardInfo bb;
    bb.product = Field::of("conga-TEVAL");
    EXPECT_FALSE(is_carrier(bb, std::nullopt));
}

TEST(RenderTest, HeadingFormat) {
    SystemReport r;
    r.header.version_line = "sysinfo 0.1.0 (abc1234)";
    const auto lines = render_report(r);
    ASSERT_FALSE(lines.empty());
    EXPECT_EQ(lines[0].kind, LineKind::Title);
    EXPECT_EQ(lines[0].text, "sysinfo 0.1.0 (abc1234)");

    const std::string expected_cpu_heading = "== CPU " + std::string(64 - 7, '=');
    bool found = false;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (lines[i].kind == LineKind::Heading && lines[i].text == expected_cpu_heading) {
            found = true;
            ASSERT_GT(i, 0u);
            EXPECT_EQ(lines[i - 1].kind, LineKind::Blank);
            break;
        }
    }
    EXPECT_TRUE(found);
}

TEST(RenderTest, FieldColumnAt24) {
    SystemReport r;
    r.system.manufacturer = Field::of("congatec");
    const auto lines = render_report(r);
    EXPECT_TRUE(contains_line(lines, "  Manufacturer        : congatec"));
}

TEST(RenderTest, SensorsOmittedWhenEmpty) {
    SystemReport r;
    const auto lines = render_report(r);
    for (const auto& l : lines) {
        EXPECT_EQ(l.text.find("== Sensors"), std::string::npos);
    }
}

TEST(RenderTest, DiagnosticsLast) {
    SystemReport r;
    r.diagnostics.push_back({"SMBIOS", "ok (3.4, 52 structures)"});
    const auto lines = render_report(r);
    std::string last_heading;
    for (const auto& l : lines) {
        if (l.kind == LineKind::Heading) {
            last_heading = l.text;
        }
    }
    EXPECT_EQ(last_heading.rfind("== Diagnostics", 0), 0u);
    EXPECT_TRUE(contains_line(lines, "  SMBIOS              : ok (3.4, 52 structures)"));
}

TEST(RenderTest, PlainTextEndsWithNewline) {
    SystemReport r;
    r.header.version_line = "sysinfo 0.1.0";
    const auto text = to_plain_text(render_report(r));
    ASSERT_FALSE(text.empty());
    EXPECT_EQ(text.back(), '\n');
    EXPECT_EQ(text.rfind("sysinfo 0.1.0\n", 0), 0u);
}

TEST(RenderTest, ModuleAndCarrierBaseboardItems) {
    SystemReport r;
    VendorModuleInfo mod;
    mod.source = "CGOS+EAPI";
    mod.manufacturer = Field::of("congatec");
    mod.board_name = Field::of("conga-TC675");
    r.module = mod;

    BaseboardInfo carrier;
    carrier.manufacturer = Field::of("congatec");
    carrier.product = Field::of("conga-TEVAL");
    r.baseboards.push_back(carrier);

    BaseboardInfo same;
    same.product = Field::of("conga-TC675");
    r.baseboards.push_back(same);

    const auto lines = render_report(r);
    EXPECT_TRUE(contains_line(lines, "  [Module (CGOS+EAPI)]"));
    EXPECT_TRUE(contains_line(lines, "    Board name        : conga-TC675"));
    EXPECT_TRUE(contains_line(lines, "  [Baseboard 1 (carrier)]"));
    EXPECT_TRUE(contains_line(lines, "    Product           : conga-TEVAL"));
    EXPECT_TRUE(contains_line(lines, "  [Baseboard 2]"));
}

TEST(RenderTest, BoardsNotReportedWhenNeitherModuleNorBaseboard) {
    SystemReport r;
    const auto lines = render_report(r);
    EXPECT_TRUE(contains_line(lines, "  Boards              : n/a (not reported)"));
}

TEST(RenderTest, MemoryEmptySlotAndNoModulesStatus) {
    SystemReport r1;
    r1.memory.modules_status = Field::na("requires root");
    const auto lines1 = render_report(r1);
    EXPECT_TRUE(contains_line(lines1, "  Modules             : n/a (requires root)"));

    SystemReport r2;
    MemoryModule m;
    m.locator = Field::of("DIMM_A1");
    m.empty = true;
    m.size = Field::na("empty");
    r2.memory.modules.push_back(m);
    const auto lines2 = render_report(r2);
    EXPECT_TRUE(contains_line(lines2, "  [DIMM_A1 (empty)]"));
    EXPECT_TRUE(contains_line(lines2, "    Size              : n/a (empty)"));
}

TEST(RenderTest, NetworkIpFormattingAndEmpty) {
    SystemReport r;
    NetAdapter a;
    a.name = Field::of("eth0");
    a.ipv4 = {"10.0.0.5", "192.168.1.10"};
    r.adapters.push_back(a);
    const auto lines = render_report(r);
    EXPECT_TRUE(contains_line(lines, "  [eth0]"));
    EXPECT_TRUE(contains_line(lines, "    IPv4              : 10.0.0.5, 192.168.1.10"));
    EXPECT_TRUE(contains_line(lines, "    IPv6              : n/a (none)"));
}

TEST(RenderTest, SensorsIncludedWhenNonEmpty) {
    SystemReport r;
    r.sensors.push_back({"Temperature", "CPU Temp", "45.0 C"});
    const auto lines = render_report(r);
    EXPECT_TRUE(contains_line(lines, "== Sensors " + std::string(64 - 11, '=')));
    EXPECT_TRUE(contains_line(lines, "  CPU Temp            : 45.0 C"));
}

TEST(RenderTest, SectionOrderAndStorageGraphics) {
    SystemReport r;
    Disk d;
    d.model = Field::of("NVMe SSD");
    d.capacity = Field::of("256 GB");
    r.disks.push_back(d);

    Volume v;
    v.mount = Field::of("C:\\");
    v.filesystem = Field::of("NTFS");
    r.volumes.push_back(v);

    GpuInfo g;
    g.name = Field::of("Intel UHD");
    r.gpus.push_back(g);

    r.sensors.push_back({"Voltage", "VCORE", "1.10 V"});

    const auto lines = render_report(r);
    std::vector<std::string> headings;
    for (const auto& l : lines) {
        if (l.kind == LineKind::Heading) {
            headings.push_back(l.text);
        }
    }

    const std::vector<std::string> expected_prefixes = {
        "== Report ",
        "== System / Device ",
        "== Module / Board ",
        "== BIOS / Firmware ",
        "== Operating System ",
        "== CPU ",
        "== Memory ",
        "== Storage ",
        "== Graphics ",
        "== Network ",
        "== Sensors ",
        "== Diagnostics ",
    };
    ASSERT_EQ(headings.size(), expected_prefixes.size());
    for (size_t i = 0; i < expected_prefixes.size(); ++i) {
        EXPECT_EQ(headings[i].rfind(expected_prefixes[i], 0), 0u) << "index " << i;
    }

    EXPECT_TRUE(contains_line(lines, "  [Disk 1]"));
    EXPECT_TRUE(contains_line(lines, "    Model             : NVMe SSD"));
    EXPECT_TRUE(contains_line(lines, "  [Volume C:\\]"));
    EXPECT_TRUE(contains_line(lines, "    Filesystem        : NTFS"));
    EXPECT_TRUE(contains_line(lines, "  [GPU 1]"));
    EXPECT_TRUE(contains_line(lines, "    Name              : Intel UHD"));
}

TEST(RenderTest, OverflowKeyGetsSingleSpaceBeforeColon) {
    SystemReport r;
    r.cpu.family_model_stepping = Field::of("6 / 154 / 3");
    const auto lines = render_report(r);
    EXPECT_TRUE(contains_line(lines, "  Family/Model/Stepping : 6 / 154 / 3"));
}

TEST(CarrierTest, CaseInsensitiveSubstringNotCarrier) {
    BaseboardInfo bb;
    bb.product = Field::of("CONGA-TC675 REV B");
    VendorModuleInfo mod;
    mod.board_name = Field::of("conga-tc675");
    EXPECT_FALSE(is_carrier(bb, mod));
}

}  // namespace
}  // namespace sysinfo
