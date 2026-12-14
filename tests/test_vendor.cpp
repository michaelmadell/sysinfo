#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>

#include "model/diagnostics.h"
#include "model/report.h"
#include "vendor/cgos.h"
#include "vendor/vendor.h"

namespace sysinfo {
namespace {

bool has_diag_exact(const std::vector<DiagEntry>& entries,
                    const std::string& source,
                    const std::string& status) {
    for (const auto& e : entries) {
        if (e.source == source && e.status == status) {
            return true;
        }
    }
    return false;
}

TEST(VendorTest, MergePrefersCgosPerField) {
    VendorModuleInfo cgos;
    cgos.source = "CGOS";
    cgos.manufacturer = Field::of("congatec");
    cgos.board_name = Field::of("conga-TC675");
    cgos.serial = Field::of("CGOS-SERIAL");
    cgos.platform_type = Field::na("not reported");
    cgos.spec_version = Field::na("not reported");

    VendorModuleInfo eapi;
    eapi.source = "EAPI";
    eapi.manufacturer = Field::of("OtherVendor");
    eapi.serial = Field::of("EAPI-SERIAL");
    eapi.platform_type = Field::of("COM Express Type 6");
    eapi.spec_version = Field::of("1.0");

    const VendorModuleInfo merged = merge_modules(cgos, eapi);
    EXPECT_EQ(merged.source, "CGOS+EAPI");
    EXPECT_EQ(merged.manufacturer.text(), "congatec");
    EXPECT_EQ(merged.board_name.text(), "conga-TC675");
    EXPECT_EQ(merged.serial.text(), "CGOS-SERIAL");
    EXPECT_EQ(merged.platform_type.text(), "COM Express Type 6");
    EXPECT_EQ(merged.spec_version.text(), "1.0");
}

TEST(VendorTest, NoLibrariesDiagnosed) {
    const auto temp_dir = std::filesystem::temp_directory_path() / "sysinfo_vendor_empty_test";
    std::error_code ec;
    std::filesystem::create_directories(temp_dir, ec);

    SystemReport report;
    Diagnostics diag;
    collect_vendor(report, diag, temp_dir);

    std::filesystem::remove_all(temp_dir, ec);

    EXPECT_FALSE(report.module.has_value());
    EXPECT_TRUE(report.sensors.empty());
    const auto entries = diag.entries();
    EXPECT_TRUE(has_diag_exact(entries, "CGOS", "not found"));
    EXPECT_TRUE(has_diag_exact(entries, "EAPI", "not found"));
}

TEST(VendorTest, ExistingUnopenableLibraryReportsOpenError) {
    const auto temp_dir = std::filesystem::temp_directory_path() / "sysinfo_vendor_badlib_test";
    std::error_code ec;
    std::filesystem::remove_all(temp_dir, ec);
    std::filesystem::create_directories(temp_dir, ec);
    ASSERT_FALSE(cgos::kLibraryNames.empty());
    const auto bad_lib = temp_dir / cgos::kLibraryNames.front();
    {
        std::ofstream ofs(bad_lib, std::ios::binary);
        ofs << "not a valid shared library";
    }

    SystemReport report;
    Diagnostics diag;
    collect_vendor(report, diag, temp_dir);

    std::filesystem::remove_all(temp_dir, ec);

    EXPECT_FALSE(report.module.has_value());
    const auto entries = diag.entries();
    EXPECT_FALSE(has_diag_exact(entries, "CGOS", "not found"));
    bool found_cgos_with_error = false;
    for (const auto& e : entries) {
        if (e.source == "CGOS" &&
            e.status.find(cgos::kLibraryNames.front() + ": ") != std::string::npos) {
            found_cgos_with_error = true;
        }
    }
    EXPECT_TRUE(found_cgos_with_error);
}

}  // namespace
}  // namespace sysinfo
