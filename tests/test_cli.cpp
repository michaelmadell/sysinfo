#include <gtest/gtest.h>

#include "cli.h"

namespace sysinfo {
namespace {

TEST(CliTest, NoArgsIsInteractive) {
    auto r = parse_args({});
    ASSERT_TRUE(r.options);
    EXPECT_EQ(r.options->mode, Mode::Interactive);
}

TEST(CliTest, PrintFlag) {
    auto r = parse_args({"--print"});
    ASSERT_TRUE(r.options);
    EXPECT_EQ(r.options->mode, Mode::Print);
}

TEST(CliTest, SaveWithoutPath) {
    auto r = parse_args({"--save"});
    ASSERT_TRUE(r.options);
    auto o = *r.options;
    EXPECT_EQ(o.mode, Mode::Save);
    EXPECT_FALSE(o.save_path);
}

TEST(CliTest, SaveWithPath) {
    auto r = parse_args({"--save", "out/x.txt"});
    ASSERT_TRUE(r.options);
    auto o = *r.options;
    EXPECT_EQ(o.mode, Mode::Save);
    ASSERT_TRUE(o.save_path);
    EXPECT_EQ(*o.save_path, "out/x.txt");
}

TEST(CliTest, SaveFollowedByFlagHasNoPath) {
    auto r = parse_args({"--save", "--print"});
    EXPECT_FALSE(r.options);
    EXPECT_NE(r.error.find("--print"), std::string::npos);
}

TEST(CliTest, HelpShortAndLong) {
    auto r1 = parse_args({"-h"});
    ASSERT_TRUE(r1.options);
    EXPECT_EQ(r1.options->mode, Mode::Help);

    auto r2 = parse_args({"--help"});
    ASSERT_TRUE(r2.options);
    EXPECT_EQ(r2.options->mode, Mode::Help);
}

TEST(CliTest, Version) {
    auto r = parse_args({"--version"});
    ASSERT_TRUE(r.options);
    EXPECT_EQ(r.options->mode, Mode::Version);
}

TEST(CliTest, UnknownFlagIsError) {
    auto r = parse_args({"--bogus"});
    EXPECT_FALSE(r.options);
    EXPECT_NE(r.error.find("--bogus"), std::string::npos);
}

TEST(CliTest, VersionLineFormat) {
    EXPECT_EQ(version_line().rfind("sysinfo 0.1.0 (", 0), 0u);
}

TEST(CliTest, PrintAndSaveAreMutuallyExclusive) {
    auto r1 = parse_args({"--print", "--save"});
    EXPECT_FALSE(r1.options);

    auto r2 = parse_args({"--save", "out.txt", "--print"});
    EXPECT_FALSE(r2.options);
}

}  // namespace
}  // namespace sysinfo
