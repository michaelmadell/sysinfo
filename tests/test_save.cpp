#include <gtest/gtest.h>

#include <ctime>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "output/save.h"

namespace sysinfo {
namespace {

std::tm make_tm(int year, int mon, int day, int hour, int min, int sec) {
    std::tm t{};
    t.tm_year = year - 1900;
    t.tm_mon = mon - 1;
    t.tm_mday = day;
    t.tm_hour = hour;
    t.tm_min = min;
    t.tm_sec = sec;
    return t;
}

class TempDirGuard {
public:
    explicit TempDirGuard(const std::string& name) {
        path_ = std::filesystem::temp_directory_path() / ("sysinfo_test_" + name);
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
        std::filesystem::create_directories(path_, ec);
    }

    ~TempDirGuard() {
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
    }

    const std::filesystem::path& path() const { return path_; }

private:
    std::filesystem::path path_;
};

TEST(SaveTest, BestSerialPriority) {
    SystemReport r;
    BaseboardInfo bb;
    bb.serial = Field::of("B1");
    r.baseboards.push_back(bb);
    r.system.serial = Field::of("S1");

    VendorModuleInfo mod;
    mod.serial = Field::of("M1");
    r.module = mod;
    EXPECT_EQ(best_serial(r).text(), "M1");

    r.module.reset();
    EXPECT_EQ(best_serial(r).text(), "S1");

    r.system.serial = Field::of("To Be Filled By O.E.M.");
    EXPECT_EQ(best_serial(r).text(), "B1");

    r.baseboards.clear();
    EXPECT_FALSE(best_serial(r).ok());
}

TEST(SaveTest, FilenameFormat) {
    SystemReport r;
    r.header.hostname = Field::of("CONGA-1");
    r.system.serial = Field::of("SN 12/3");
    const std::tm tm_val = make_tm(2026, 12, 14, 18, 31, 0);

    EXPECT_EQ(build_filename(r, tm_val), "sysinfo_CONGA-1_SN_12_3_20261214-183100.txt");
}

TEST(SaveTest, FilenameWithoutSerial) {
    SystemReport r;
    r.header.hostname = Field::of("CONGA-1");
    const std::tm tm_val = make_tm(2026, 12, 14, 18, 31, 0);

    EXPECT_EQ(build_filename(r, tm_val), "sysinfo_CONGA-1_20261214-183100.txt");
}

TEST(SaveTest, FallsBackWhenFirstDirUnwritable) {
    TempDirGuard guard("fallback");
    const auto missing = guard.path() / "does-not-exist";
    const auto ok_dir = guard.path() / "ok";
    std::filesystem::create_directories(ok_dir);

    const std::vector<std::filesystem::path> dirs = {missing, ok_dir};
    const SaveResult res = save_report("hello\n", std::nullopt, dirs, "report.txt");

    ASSERT_TRUE(res.ok) << res.error;
    EXPECT_EQ(res.path.parent_path(), std::filesystem::absolute(ok_dir));
    EXPECT_EQ(res.path.filename(), "report.txt");
    EXPECT_TRUE(std::filesystem::exists(res.path));
}

TEST(SaveTest, ExplicitMissingDirIsError) {
    TempDirGuard guard("missing_dir");
    const auto target = (guard.path() / "nope" / "x.txt").string();
    const SaveResult res = save_report("hello\n", target, {guard.path()}, "ignored.txt");

    EXPECT_FALSE(res.ok);
    EXPECT_NE(res.error.find("cannot write"), std::string::npos);
}

TEST(SaveTest, ExplicitExistingDirUsesFilename) {
    TempDirGuard guard("existing_dir");
    const SaveResult res = save_report(
        "hello\n", guard.path().string(), {}, "custom_name.txt");

    ASSERT_TRUE(res.ok) << res.error;
    EXPECT_EQ(res.path.filename(), "custom_name.txt");
    EXPECT_TRUE(std::filesystem::exists(res.path));
}

TEST(SaveTest, DefaultSaveDirsDeduplicates) {
    TempDirGuard guard("dedup");
    const auto cwd = std::filesystem::current_path();
    const auto dirs = default_save_dirs(cwd);
    ASSERT_FALSE(dirs.empty());
    // cwd should appear only once even though passed as exe_dir
    std::size_t cwd_count = 0;
    for (const auto& d : dirs) {
        std::error_code ec;
        if (std::filesystem::equivalent(d, cwd, ec) && !ec) {
            ++cwd_count;
        }
    }
    EXPECT_EQ(cwd_count, 1u);
}

}  // namespace
}  // namespace sysinfo
