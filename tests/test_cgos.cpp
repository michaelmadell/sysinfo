#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "vendor/cgos.h"

namespace sysinfo {
namespace {

template <std::size_t N>
void copy_cstr(char (&dst)[N], const char* src) {
    const std::size_t len = std::strlen(src);
    const std::size_t n = len < N ? len : N;
    std::memcpy(dst, src, n);
    if (n < N) {
        dst[n] = '\0';
    }
}

struct FakeTemp {
    uint32_t type = 0;
    uint32_t value = 0;
    uint32_t status = 0;
    bool ok = true;
};

struct FakeCgosState {
    uint32_t init_ret = 1;
    bool uninit_called = false;
    uint32_t open_cpu_ret = 1;
    uint32_t open_any_ret = 1;
    bool close_called = false;
    uint32_t board_info_ret = 1;
    cgos::BoardInfoA board_info{};
    bool has_boot_counter = false;
    uint32_t boot_counter = 0;
    bool has_running_time = false;
    uint32_t running_time = 0;
    std::vector<FakeTemp> temps;
};

FakeCgosState* g_state = nullptr;

uint32_t fake_init() {
    return g_state->init_ret;
}

void fake_uninit() {
    g_state->uninit_called = true;
}

uint32_t fake_version() {
    return 0x01040000u;
}

uint32_t fake_open(uint32_t cls, uint32_t /*num*/, uint32_t /*flags*/, cgos::Handle* h) {
    if (cls == cgos::BOARD_CLASS_CPU) {
        if (g_state->open_cpu_ret) {
            *h = 1u;
            return 1u;
        }
        return 0u;
    }
    if (g_state->open_any_ret) {
        *h = 2u;
        return 1u;
    }
    return 0u;
}

uint32_t fake_close(cgos::Handle /*h*/) {
    g_state->close_called = true;
    return 1u;
}

uint32_t fake_board_info(cgos::Handle /*h*/, cgos::BoardInfoA* info) {
    if (!g_state->board_info_ret) {
        return 0u;
    }
    *info = g_state->board_info;
    return 1u;
}

uint32_t fake_boot_counter(cgos::Handle /*h*/, uint32_t* val) {
    if (!g_state->has_boot_counter) {
        return 0u;
    }
    *val = g_state->boot_counter;
    return 1u;
}

uint32_t fake_running_time(cgos::Handle /*h*/, uint32_t* val) {
    if (!g_state->has_running_time) {
        return 0u;
    }
    *val = g_state->running_time;
    return 1u;
}

uint32_t fake_temp_count(cgos::Handle /*h*/) {
    return static_cast<uint32_t>(g_state->temps.size());
}

uint32_t fake_temp_info(cgos::Handle /*h*/, uint32_t unit, void* info) {
    if (unit >= g_state->temps.size()) {
        return 0u;
    }
    auto* u32 = static_cast<uint32_t*>(info);
    EXPECT_EQ(u32[0], 44u);
    u32[1] = g_state->temps[unit].type;
    return 1u;
}

uint32_t fake_temp_current(cgos::Handle /*h*/, uint32_t unit, uint32_t* value, uint32_t* status) {
    if (unit >= g_state->temps.size() || !g_state->temps[unit].ok) {
        return 0u;
    }
    *value = g_state->temps[unit].value;
    if (status) {
        *status = g_state->temps[unit].status;
    }
    return 1u;
}

cgos::Api make_fake_api(FakeCgosState& state) {
    g_state = &state;
    cgos::Api api;
    api.lib_init = &fake_init;
    api.lib_uninit = &fake_uninit;
    api.lib_version = &fake_version;
    api.board_open = &fake_open;
    api.board_close = &fake_close;
    api.board_info = &fake_board_info;
    api.boot_counter = &fake_boot_counter;
    api.running_time = &fake_running_time;
    api.temp_count = &fake_temp_count;
    api.temp_info = &fake_temp_info;
    api.temp_current = &fake_temp_current;
    return api;
}

TEST(CgosTest, BoardOpenFailureStatus) {
    FakeCgosState state;
    state.open_cpu_ret = 0;
    state.open_any_ret = 0;

    const auto res = cgos::query(make_fake_api(state));
    EXPECT_FALSE(res.module.has_value());
    EXPECT_EQ(res.status, "board open failed (driver not running?)");
    EXPECT_TRUE(state.uninit_called);
    EXPECT_FALSE(state.close_called);
}

TEST(CgosTest, ReadsBoardInfo) {
    FakeCgosState state;
    copy_cstr(state.board_info.board, "conga-TC675");
    copy_cstr(state.board_info.serial, "000123");
    state.board_info.bios_rev = 0x0115u;
    state.board_info.product_rev = 0x4103u;  // 'A', 3
    state.board_info.mfg_date.year = 2025;
    state.board_info.mfg_date.month = 3;
    state.board_info.mfg_date.day = 7;

    const auto res = cgos::query(make_fake_api(state));
    ASSERT_TRUE(res.module.has_value());
    EXPECT_EQ(res.status, "ok");
    EXPECT_TRUE(state.close_called);
    EXPECT_TRUE(state.uninit_called);
    EXPECT_EQ(res.module->source, "CGOS");
    EXPECT_EQ(res.module->board_name.text(), "conga-TC675");
    EXPECT_EQ(res.module->serial.text(), "000123");
    EXPECT_EQ(res.module->bios_revision.text(), "1.15");
    EXPECT_EQ(res.module->hw_revision.text(), "A.3");
    EXPECT_EQ(res.module->mfg_date.text(), "2025-03-07");
    EXPECT_EQ(res.module->manufacturer.text(), "congatec");
    EXPECT_EQ(res.module->bc_fw_revision.text(), "n/a (not reported)");
    EXPECT_EQ(res.module->repair_date.text(), "n/a (not reported)");
}

TEST(CgosTest, NonTerminatedSerialIsBounded) {
    static_assert(sizeof(sysinfo::cgos::BoardInfoA) == 184u);
    EXPECT_EQ(sizeof(sysinfo::cgos::BoardInfoA), 184u);

    FakeCgosState state;
    copy_cstr(state.board_info.board, "conga-TC675");
    std::memset(state.board_info.serial, 'X', sizeof(state.board_info.serial));
    std::memset(state.board_info.part_number, 'P', sizeof(state.board_info.part_number));
    std::memset(state.board_info.ean, '4', sizeof(state.board_info.ean));

    const auto res = cgos::query(make_fake_api(state));
    ASSERT_TRUE(res.module.has_value());
    ASSERT_TRUE(res.module->serial.ok());
    EXPECT_EQ(*res.module->serial.value, std::string(16, 'X'));
    ASSERT_TRUE(res.module->part_number.ok());
    EXPECT_EQ(*res.module->part_number.value, std::string(20, 'P'));
    ASSERT_TRUE(res.module->ean.ok());
    EXPECT_EQ(*res.module->ean.value, std::string(20, '4'));
}

TEST(CgosTest, TempMilliCelsiusAndTypeName) {
    FakeCgosState state;
    copy_cstr(state.board_info.board, "conga-TC675");
    state.temps.push_back(FakeTemp{0x00010000u, 52500u, 0u, true});
    state.temps.push_back(FakeTemp{0x00040000u, 0u, 0u, true});       // 0 dropped
    state.temps.push_back(FakeTemp{0x00060000u, 250000u, 0u, true});  // > 200000 dropped

    const auto res = cgos::query(make_fake_api(state));
    ASSERT_TRUE(res.module.has_value());
    ASSERT_EQ(res.sensors.size(), 1u);
    EXPECT_EQ(res.sensors[0].kind, "Temperature");
    EXPECT_EQ(res.sensors[0].name, "CPU");
    EXPECT_EQ(res.sensors[0].value, "52.5 C");
}

TEST(CgosTest, OptionalSymbolsMissingStillWorks) {
    FakeCgosState state;
    copy_cstr(state.board_info.board, "conga-TC675");
    cgos::Api api = make_fake_api(state);
    api.boot_counter = nullptr;
    api.running_time = nullptr;
    api.temp_count = nullptr;
    api.temp_info = nullptr;
    api.temp_current = nullptr;
    api.volt_count = nullptr;
    api.volt_current = nullptr;
    api.fan_count = nullptr;
    api.fan_current = nullptr;

    const auto res = cgos::query(api);
    ASSERT_TRUE(res.module.has_value());
    EXPECT_EQ(res.status, "ok");
    EXPECT_TRUE(res.sensors.empty());
}

}  // namespace
}  // namespace sysinfo
