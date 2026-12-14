#include <gtest/gtest.h>

#include "model/report.h"
#include "util/strings.h"

namespace sysinfo {
namespace {

TEST(StringsTest, CleanStripsControlCharsAndTrims) {
    EXPECT_EQ(clean_string("  conga\x01-TC675 \t "), "conga-TC675");
    EXPECT_EQ(clean_string("  a   b\x7f  "), "a   b");
    EXPECT_EQ(clean_string("K\xc3\xa4se"), "K\xc3\xa4se");
}

TEST(StringsTest, PlaceholdersBecomeNotReported) {
    EXPECT_EQ(Field::clean("To Be Filled By O.E.M.  ").text(), "n/a (not reported)");
    EXPECT_EQ(Field::clean("Default string").text(), "n/a (not reported)");
    EXPECT_EQ(Field::clean("000000").text(), "n/a (not reported)");
    EXPECT_EQ(Field::clean("FFFFFFFF").text(), "n/a (not reported)");
    EXPECT_EQ(Field::clean("0000-0000-ff FF ").text(), "n/a (not reported)");
    EXPECT_EQ(Field::clean("Not Applicable").text(), "n/a (not reported)");
    EXPECT_EQ(Field::clean("   ").text(), "n/a (not reported)");
    EXPECT_EQ(Field::clean("SN12345").text(), "SN12345");
    EXPECT_EQ(Field::of("raw value").text(), "raw value");
    EXPECT_TRUE(Field::of("x").ok());
    EXPECT_FALSE(Field::na("access denied").ok());
    EXPECT_EQ(Field::na("access denied").text(), "n/a (access denied)");
}

TEST(StringsTest, SanitizeFilename) {
    EXPECT_EQ(sanitize_filename_component("conga TC/675:*"), "conga_TC_675");
    EXPECT_EQ(sanitize_filename_component("__foo---bar.baz__"), "foo---bar.baz");
    EXPECT_EQ(sanitize_filename_component(std::string(60, 'a')).size(), 40u);
}

TEST(StringsTest, CaseInsensitive) {
    EXPECT_TRUE(iequals("Congatec", "CONGATEC"));
    EXPECT_FALSE(iequals("Congatec", "CONGATE"));
    EXPECT_TRUE(icontains("conga-TC675 rev A", "TC675"));
    EXPECT_TRUE(icontains("anything", ""));
    EXPECT_FALSE(icontains("abc", "abcd"));
}

}  // namespace
}  // namespace sysinfo
