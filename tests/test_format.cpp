#include <gtest/gtest.h>

#include "util/format.h"
#ifdef _WIN32
#include "util/win_utf8.h"
#endif

namespace sysinfo {
namespace {

TEST(FormatTest, Bytes) {
    EXPECT_EQ(format_bytes_iec(512), "512 B");
    EXPECT_EQ(format_bytes_iec(1024), "1.0 KiB");
    EXPECT_EQ(format_bytes_iec(17179869184ull), "16.0 GiB");
    EXPECT_EQ(format_bytes_si(999), "999 B");
    EXPECT_EQ(format_bytes_si(512110190592ull), "512.1 GB");
}

TEST(FormatTest, Mhz) {
    EXPECT_EQ(format_mhz(800), "800 MHz");
    EXPECT_EQ(format_mhz(2400), "2.40 GHz");
}

TEST(FormatTest, Duration) {
    EXPECT_EQ(format_duration(3 * 86400 + 4 * 3600 + 12 * 60 + 5), "3d 04:12:05");
    EXPECT_EQ(format_duration(59), "0d 00:00:59");
}

TEST(FormatTest, PciVendorName) {
    EXPECT_EQ(pci_vendor_name(0x8086), "Intel");
    EXPECT_EQ(pci_vendor_name(0x1002), "AMD");
    EXPECT_EQ(pci_vendor_name(0x10de), "NVIDIA");
    EXPECT_EQ(pci_vendor_name(0x1a03), "ASPEED");
    EXPECT_EQ(pci_vendor_name(0x102b), "Matrox");
    EXPECT_EQ(pci_vendor_name(0x15ad), "VMware");
    EXPECT_EQ(pci_vendor_name(0x1234), "QEMU");
    EXPECT_EQ(pci_vendor_name(0x1414), "Microsoft");
    EXPECT_EQ(pci_vendor_name(0xabcd), "0xabcd");
    EXPECT_EQ(pci_vendor_name(0x0042), "0x0042");
}

#ifdef _WIN32
TEST(WinUtf8Test, RoundTripNonAscii) {
    EXPECT_EQ(wide_to_utf8(L"K\u00e4se"), "K\xc3\xa4se");
    EXPECT_EQ(utf8_to_wide("K\xc3\xa4se"), L"K\u00e4se");
    EXPECT_EQ(wide_to_utf8(L""), "");
    EXPECT_EQ(utf8_to_wide(""), L"");
}
#endif

}  // namespace
}  // namespace sysinfo
