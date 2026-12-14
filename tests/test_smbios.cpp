#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "smbios/decode.h"
#include "smbios/parser.h"
#include "support/smbios_builder.h"

namespace sysinfo::smbios {
namespace {

using test::SmbiosBuilder;

TEST(SmbiosParserTest, ParsesStringsAndStopsAtEnd) {
    // Type 1 formatted area: 0x1B bytes total (23 bytes after 4-byte header).
    std::vector<uint8_t> t1(23, 0);
    t1[0x04 - 4] = 1;  // manufacturer -> string 1
    t1[0x05 - 4] = 2;  // product -> string 2

    auto bytes = SmbiosBuilder{}
                     .add(1, t1, {"congatec", "conga-TC675"})
                     .bytes();
    // Append trailing garbage after Type 127 to verify parser stops at Type 127.
    bytes.push_back(0x01);
    bytes.push_back(0x1B);

    Table tbl = parse_table(bytes, 3, 4);
    EXPECT_FALSE(tbl.truncated);
    ASSERT_EQ(tbl.structures.size(), 2u);
    EXPECT_EQ(tbl.structures[0].type, 1);
    EXPECT_EQ(tbl.structures[0].str(0x04), "congatec");
    EXPECT_EQ(tbl.structures[0].str(0x05), "conga-TC675");
    EXPECT_EQ(tbl.structures[1].type, 127);
}

TEST(SmbiosParserTest, StringIndexOutOfRangeIsEmpty) {
    std::vector<uint8_t> t1(23, 0);
    t1[0x04 - 4] = 1;
    t1[0x05 - 4] = 0;  // 0 = no string
    t1[0x07 - 4] = 9;  // out of range (only 2 strings)

    auto bytes = SmbiosBuilder{}
                     .add(1, t1, {"congatec", "conga-TC675"})
                     .bytes();

    Table tbl = parse_table(bytes, 3, 4);
    ASSERT_FALSE(tbl.structures.empty());
    EXPECT_EQ(tbl.structures[0].str(0x04), "congatec");
    EXPECT_EQ(tbl.structures[0].str(0x05), "");
    EXPECT_EQ(tbl.structures[0].str(0x07), "");
    EXPECT_EQ(tbl.structures[0].str(0xFE), "");  // offset beyond length
}

TEST(SmbiosParserTest, TruncatedTableKeepsEarlierStructures) {
    std::vector<uint8_t> t0(14, 0);
    t0[0x04 - 4] = 1;
    std::vector<uint8_t> t1(23, 0);
    t1[0x04 - 4] = 1;

    auto bytes = SmbiosBuilder{}
                     .add(0, t0, {"AMI"})
                     .add(1, t1, {"congatec"})
                     .bytes();

    // Cut mid-way through the second structure's formatted area.
    // First structure: 4 + 14 + 4("AMI\0\0") = 22 bytes.
    ASSERT_GT(bytes.size(), 30u);
    bytes.resize(30);

    Table tbl = parse_table(bytes, 3, 4);
    EXPECT_TRUE(tbl.truncated);
    ASSERT_EQ(tbl.structures.size(), 1u);
    EXPECT_EQ(tbl.structures[0].type, 0);
    EXPECT_EQ(tbl.structures[0].str(0x04), "AMI");
}

TEST(SmbiosParserTest, LengthBelowFourStops) {
    const std::vector<uint8_t> bad = {1, 2, 0x01, 0x00, 0x00, 0x00};
    Table tbl = parse_table(bad, 3, 0);
    EXPECT_TRUE(tbl.truncated);
    EXPECT_TRUE(tbl.structures.empty());
}

TEST(SmbiosParserTest, MissingStringTerminatorSetsTruncated) {
    // Valid 4-byte header + 1 string "AMI\0" missing second NUL.
    const std::vector<uint8_t> raw = {0, 5, 1, 0, 1, 'A', 'M', 'I', 0};
    Table tbl = parse_table(raw, 3, 4);
    EXPECT_TRUE(tbl.truncated);
    ASSERT_EQ(tbl.structures.size(), 1u);
    EXPECT_EQ(tbl.structures[0].str(0x04), "AMI");
}

TEST(SmbiosParserTest, WindowsRsmbHeader) {
    std::vector<uint8_t> t0(14, 0);
    t0[0x04 - 4] = 1;
    auto table_bytes = SmbiosBuilder{}.add(0, t0, {"AMI"}).bytes();

    std::vector<uint8_t> rsmb;
    rsmb.push_back(0);  // Used20CallingMethod
    rsmb.push_back(3);  // major
    rsmb.push_back(4);  // minor
    rsmb.push_back(0);  // dmirev
    const auto len = static_cast<uint32_t>(table_bytes.size());
    rsmb.push_back(static_cast<uint8_t>(len & 0xFF));
    rsmb.push_back(static_cast<uint8_t>((len >> 8) & 0xFF));
    rsmb.push_back(static_cast<uint8_t>((len >> 16) & 0xFF));
    rsmb.push_back(static_cast<uint8_t>((len >> 24) & 0xFF));
    rsmb.insert(rsmb.end(), table_bytes.begin(), table_bytes.end());

    auto tbl = parse_windows_rsmb(rsmb);
    ASSERT_TRUE(tbl.has_value());
    EXPECT_EQ(tbl->major, 3);
    EXPECT_EQ(tbl->minor, 4);
    EXPECT_FALSE(tbl->truncated);
    ASSERT_EQ(tbl->structures.size(), 2u);
    EXPECT_EQ(tbl->structures[0].str(0x04), "AMI");

    // Too small for 8-byte header
    EXPECT_FALSE(parse_windows_rsmb(std::vector<uint8_t>(7, 0)).has_value());
}

TEST(SmbiosParserTest, EntryPoint3And2) {
    std::vector<uint8_t> ep3(24, 0);
    ep3[0] = '_';
    ep3[1] = 'S';
    ep3[2] = 'M';
    ep3[3] = '3';
    ep3[4] = '_';
    ep3[7] = 3;
    ep3[8] = 5;
    auto v3 = parse_entry_point(ep3);
    ASSERT_TRUE(v3.has_value());
    EXPECT_EQ(v3->first, 3);
    EXPECT_EQ(v3->second, 5);

    std::vector<uint8_t> ep2(31, 0);
    ep2[0] = '_';
    ep2[1] = 'S';
    ep2[2] = 'M';
    ep2[3] = '_';
    ep2[6] = 2;
    ep2[7] = 8;
    auto v2 = parse_entry_point(ep2);
    ASSERT_TRUE(v2.has_value());
    EXPECT_EQ(v2->first, 2);
    EXPECT_EQ(v2->second, 8);

    const std::vector<uint8_t> garbage = {'J', 'U', 'N', 'K', 1, 2, 3, 4, 5};
    EXPECT_FALSE(parse_entry_point(garbage).has_value());
    EXPECT_FALSE(parse_entry_point(std::vector<uint8_t>{'_', 'S', 'M', '3', '_'}).has_value());
}

TEST(SmbiosDecodeTest, SystemAndChassis) {
    std::vector<uint8_t> t1(23, 0);
    t1[0x04 - 4] = 1;  // manufacturer
    t1[0x05 - 4] = 2;  // product
    t1[0x06 - 4] = 3;  // version
    t1[0x07 - 4] = 4;  // serial
    t1[0x19 - 4] = 5;  // sku
    t1[0x1A - 4] = 6;  // family

    std::vector<uint8_t> t3(9, 0);
    t3[0x04 - 4] = 1;     // chassis manufacturer
    t3[0x05 - 4] = 0x22;  // Embedded PC
    t3[0x07 - 4] = 2;     // chassis serial

    auto bytes = SmbiosBuilder{}
                     .add(1, t1, {"congatec", "conga-TC675", "1.0", "To Be Filled By O.E.M.", "SKU-1", "COM Express"})
                     .add(3, t3, {"congatec", "CH-12345"})
                     .bytes();

    Table tbl = parse_table(bytes, 3, 4);
    SystemInfo sys = decode_system(tbl);
    EXPECT_EQ(sys.manufacturer.text(), "congatec");
    EXPECT_EQ(sys.product.text(), "conga-TC675");
    EXPECT_EQ(sys.version.text(), "1.0");
    EXPECT_EQ(sys.serial.text(), "n/a (not reported)");
    EXPECT_EQ(sys.sku.text(), "SKU-1");
    EXPECT_EQ(sys.family.text(), "COM Express");
    EXPECT_EQ(sys.chassis_type.text(), "Embedded PC");
    EXPECT_EQ(sys.chassis_manufacturer.text(), "congatec");
    EXPECT_EQ(sys.chassis_serial.text(), "CH-12345");
}

TEST(SmbiosDecodeTest, UuidByteOrderAndAllFF) {
    std::vector<uint8_t> t1(23, 0);
    const uint8_t uuid_bytes[16] = {0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77,
                                    0x88, 0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff};
    for (size_t i = 0; i < 16; ++i) {
        t1[0x08 - 4 + i] = uuid_bytes[i];
    }

    auto bytes_v34 = SmbiosBuilder{}.add(1, t1, {}).bytes();
    SystemInfo sys34 = decode_system(parse_table(bytes_v34, 3, 4));
    EXPECT_EQ(sys34.uuid.text(), "33221100-5544-7766-8899-aabbccddeeff");

    // Pre-2.6 uses big-endian (raw order) for all fields.
    SystemInfo sys24 = decode_system(parse_table(bytes_v34, 2, 4));
    EXPECT_EQ(sys24.uuid.text(), "00112233-4455-6677-8899-aabbccddeeff");

    // All 0xFF -> not reported
    for (size_t i = 0; i < 16; ++i) {
        t1[0x08 - 4 + i] = 0xFF;
    }
    auto bytes_ff = SmbiosBuilder{}.add(1, t1, {}).bytes();
    SystemInfo sys_ff = decode_system(parse_table(bytes_ff, 3, 4));
    EXPECT_FALSE(sys_ff.uuid.ok());
    EXPECT_EQ(sys_ff.uuid.text(), "n/a (not reported)");
}

TEST(SmbiosDecodeTest, TwoBaseboardsInOrder) {
    std::vector<uint8_t> b1(10, 0);
    b1[0x04 - 4] = 1;
    b1[0x05 - 4] = 2;
    b1[0x0D - 4] = 0x06;  // Processor Module

    std::vector<uint8_t> b2(10, 0);
    b2[0x04 - 4] = 1;
    b2[0x05 - 4] = 2;
    b2[0x0D - 4] = 0x0A;  // Motherboard

    auto bytes = SmbiosBuilder{}
                     .add(2, b1, {"congatec", "conga-TC675"})
                     .add(2, b2, {"congatec", "conga-TEVAL"})
                     .bytes();

    auto boards = decode_baseboards(parse_table(bytes, 3, 4));
    ASSERT_EQ(boards.size(), 2u);
    EXPECT_EQ(boards[0].product.text(), "conga-TC675");
    EXPECT_EQ(boards[0].board_type.text(), "Processor Module");
    EXPECT_EQ(boards[1].product.text(), "conga-TEVAL");
    EXPECT_EQ(boards[1].board_type.text(), "Motherboard");
}

TEST(SmbiosDecodeTest, MemoryEmptySlotExtendedSizeAndSoldered) {
    // Type 17 length >= 0x58 (84 bytes after 4-byte header) to include extended speed @0x54.
    std::vector<uint8_t> empty_slot(0x22 - 4, 0);
    empty_slot[0x0C - 4] = 0;
    empty_slot[0x0D - 4] = 0;     // size 0 -> empty
    empty_slot[0x0E - 4] = 0x09;  // DIMM
    empty_slot[0x10 - 4] = 1;     // locator

    std::vector<uint8_t> pop_slot(0x58 - 4, 0);
    // size = 0x7FFF -> extended @0x1C
    pop_slot[0x0C - 4] = 0xFF;
    pop_slot[0x0D - 4] = 0x7F;
    pop_slot[0x0E - 4] = 0x0B;  // Row of chips (soldered)
    pop_slot[0x10 - 4] = 1;     // locator
    pop_slot[0x12 - 4] = 0x22;  // DDR5
    // speed = 4800 (0x12C0)
    pop_slot[0x15 - 4] = 0xC0;
    pop_slot[0x16 - 4] = 0x12;
    pop_slot[0x17 - 4] = 2;     // manufacturer
    pop_slot[0x18 - 4] = 3;     // serial
    pop_slot[0x1A - 4] = 4;     // part
    // extended size @0x1C = 32768 MB (0x00008000)
    pop_slot[0x1C - 4] = 0x00;
    pop_slot[0x1D - 4] = 0x80;
    pop_slot[0x1E - 4] = 0x00;
    pop_slot[0x1F - 4] = 0x00;
    // configured speed @0x20 = 4800
    pop_slot[0x20 - 4] = 0xC0;
    pop_slot[0x21 - 4] = 0x12;

    auto bytes = SmbiosBuilder{}
                     .add(17, empty_slot, {"DIMM_A1"})
                     .add(17, pop_slot, {"Soldered-0", "Micron", "SER001", "MT62F2G32"})
                     .bytes();

    auto mods = decode_memory(parse_table(bytes, 3, 5));
    ASSERT_EQ(mods.size(), 2u);

    EXPECT_TRUE(mods[0].empty);
    EXPECT_EQ(mods[0].locator.text(), "DIMM_A1");
    EXPECT_EQ(mods[0].form_factor.text(), "DIMM");

    EXPECT_FALSE(mods[1].empty);
    EXPECT_EQ(mods[1].locator.text(), "Soldered-0");
    EXPECT_EQ(mods[1].size.text(), "32.0 GiB");
    EXPECT_EQ(mods[1].form_factor.text(), "Row of chips (soldered)");
    EXPECT_EQ(mods[1].type.text(), "DDR5");
    EXPECT_EQ(mods[1].speed.text(), "4800 MT/s");
    EXPECT_EQ(mods[1].configured_speed.text(), "4800 MT/s");
    EXPECT_EQ(mods[1].manufacturer.text(), "Micron");
    EXPECT_EQ(mods[1].serial.text(), "SER001");
    EXPECT_EQ(mods[1].part_number.text(), "MT62F2G32");
}

TEST(SmbiosDecodeTest, ProcessorFields) {
    // Type 4 length 0x26 (34 bytes after 4-byte header)
    std::vector<uint8_t> t4_unpop(0x26 - 4, 0);
    t4_unpop[0x18 - 4] = 0x00;  // unpopulated (bit 6 = 0)

    std::vector<uint8_t> t4_pop(0x26 - 4, 0);
    t4_pop[0x04 - 4] = 1;     // socket
    t4_pop[0x07 - 4] = 2;     // manufacturer
    t4_pop[0x10 - 4] = 3;     // version
    // max speed = 4800 MHz (0x12C0)
    t4_pop[0x14 - 4] = 0xC0;
    t4_pop[0x15 - 4] = 0x12;
    // current speed = 2600 MHz (0x0A28)
    t4_pop[0x16 - 4] = 0x28;
    t4_pop[0x17 - 4] = 0x0A;
    t4_pop[0x18 - 4] = 0x41;  // bit 6 set (populated) + enabled
    t4_pop[0x23 - 4] = 14;    // core count
    t4_pop[0x25 - 4] = 20;    // thread count

    auto bytes = SmbiosBuilder{}
                     .add(4, t4_unpop, {})
                     .add(4, t4_pop, {"FCBGA1744", "Intel(R) Corporation", "13th Gen Intel(R) Core(TM) i7-1370PE"})
                     .bytes();

    ProcessorSmbios proc = decode_processors(parse_table(bytes, 3, 5));
    EXPECT_EQ(proc.sockets, 1);
    EXPECT_EQ(proc.socket.text(), "FCBGA1744");
    EXPECT_EQ(proc.manufacturer.text(), "Intel(R) Corporation");
    EXPECT_EQ(proc.version.text(), "13th Gen Intel(R) Core(TM) i7-1370PE");
    EXPECT_EQ(proc.max_speed.text(), "4.80 GHz");
    EXPECT_EQ(proc.current_speed.text(), "2.60 GHz");
    EXPECT_EQ(proc.core_count.text(), "14");
    EXPECT_EQ(proc.thread_count.text(), "20");
}

TEST(SmbiosDecodeTest, BiosAndNameTables) {
    std::vector<uint8_t> t0(14, 0);
    t0[0x04 - 4] = 1;
    t0[0x05 - 4] = 2;
    t0[0x08 - 4] = 3;

    auto bytes = SmbiosBuilder{}
                     .add(0, t0, {"American Megatrends", "CGTC675R105", "03/15/2025"})
                     .bytes();

    BiosInfo bios = decode_bios(parse_table(bytes, 3, 4));
    EXPECT_EQ(bios.vendor.text(), "American Megatrends");
    EXPECT_EQ(bios.version.text(), "CGTC675R105");
    EXPECT_EQ(bios.release_date.text(), "03/15/2025");

    EXPECT_EQ(chassis_type_name(0x03), "Desktop");
    EXPECT_EQ(chassis_type_name(0x21), "IoT Gateway");
    EXPECT_EQ(chassis_type_name(0x24), "Stick PC");
    EXPECT_EQ(chassis_type_name(0x99), "Unknown (0x99)");

    EXPECT_EQ(board_type_name(0x09), "Daughter board");
    EXPECT_EQ(board_type_name(0xFF), "Unknown (0xFF)");

    EXPECT_EQ(memory_type_name(0x1A), "DDR4");
    EXPECT_EQ(memory_type_name(0x23), "LPDDR5");
    EXPECT_EQ(memory_type_name(0x7F), "Unknown (0x7F)");
}

TEST(SmbiosDecodeTest, EmptyTableAndMemorySizeVariants) {
    const Table empty_tbl = parse_table({}, 3, 4);
    EXPECT_FALSE(empty_tbl.truncated);
    EXPECT_TRUE(empty_tbl.structures.empty());
    EXPECT_EQ(decode_system(empty_tbl).manufacturer.text(), "n/a (not reported)");
    EXPECT_EQ(decode_bios(empty_tbl).vendor.text(), "n/a (not reported)");
    EXPECT_EQ(decode_processors(empty_tbl).sockets, 0);
    EXPECT_TRUE(decode_baseboards(empty_tbl).empty());
    EXPECT_TRUE(decode_memory(empty_tbl).empty());

    // KB units (bit 15 set: 0x8000 | 512 = 512 KiB) + extended speed @0x54 (6400 MT/s)
    std::vector<uint8_t> kb_slot(0x58 - 4, 0);
    kb_slot[0x0C - 4] = 0x00;
    kb_slot[0x0D - 4] = 0x82;  // 0x8200 -> 512 KiB
    kb_slot[0x15 - 4] = 0xFF;
    kb_slot[0x16 - 4] = 0xFF;  // extended speed @0x54
    kb_slot[0x54 - 4] = 0x00;
    kb_slot[0x55 - 4] = 0x19;  // 0x1900 = 6400 MT/s

    // Unknown size (0xFFFF)
    std::vector<uint8_t> unk_slot(0x22 - 4, 0);
    unk_slot[0x0C - 4] = 0xFF;
    unk_slot[0x0D - 4] = 0xFF;

    auto bytes = SmbiosBuilder{}
                     .add(17, kb_slot, {})
                     .add(17, unk_slot, {})
                     .bytes();
    auto mods = decode_memory(parse_table(bytes, 3, 5));
    ASSERT_EQ(mods.size(), 2u);
    EXPECT_EQ(mods[0].size.text(), "512.0 KiB");
    EXPECT_EQ(mods[0].speed.text(), "6400 MT/s");
    EXPECT_FALSE(mods[1].empty);
    EXPECT_EQ(mods[1].size.text(), "n/a (not reported)");
}

}  // namespace
}  // namespace sysinfo::smbios
