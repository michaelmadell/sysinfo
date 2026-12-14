#include <gtest/gtest.h>

#include <cstring>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "vendor/dynlib.h"
#include "vendor/eapi.h"

namespace sysinfo {
namespace {

struct FakeEapiState {
    eapi::Status init_status = eapi::SUCCESS;
    eapi::Status uninit_status = eapi::SUCCESS;
    bool uninit_called = false;
    bool crash_in_get_string = false;
    bool more_data_once = false;
    bool more_data_triggered = false;
    std::map<eapi::Id, std::string> strings;
    std::map<eapi::Id, uint32_t> values;
};

FakeEapiState* g_state = nullptr;

eapi::Status fake_init() {
    return g_state->init_status;
}

eapi::Status fake_uninit() {
    g_state->uninit_called = true;
    return g_state->uninit_status;
}

eapi::Status fake_get_string(eapi::Id id, char* buf, uint32_t* len) {
    if (g_state->crash_in_get_string) {
        volatile int* p = nullptr;
        *p = 42;
    }
    auto it = g_state->strings.find(id);
    if (it == g_state->strings.end()) {
        return eapi::UNSUPPORTED;
    }
    const std::string& val = it->second;
    const uint32_t needed = static_cast<uint32_t>(val.size() + 1);
    if (g_state->more_data_once && id == eapi::NAME_STR && !g_state->more_data_triggered) {
        g_state->more_data_triggered = true;
        *len = needed;
        return eapi::MORE_DATA;
    }
    if (*len < needed) {
        *len = needed;
        return eapi::MORE_DATA;
    }
    std::memcpy(buf, val.c_str(), needed);
    *len = needed;
    return eapi::SUCCESS;
}

eapi::Status fake_get_value(eapi::Id id, uint32_t* val) {
    auto it = g_state->values.find(id);
    if (it == g_state->values.end()) {
        return eapi::UNSUPPORTED;
    }
    *val = it->second;
    return eapi::SUCCESS;
}

eapi::Api make_fake_api(FakeEapiState& state) {
    g_state = &state;
    return eapi::Api{&fake_init, &fake_uninit, &fake_get_string, &fake_get_value};
}

TEST(EapiTest, InitFailureRecordsDiagnosticAndNoModule) {
    FakeEapiState state;
    state.init_status = 0xFFFFF0FFu;
    const auto res = eapi::query(make_fake_api(state));
    EXPECT_FALSE(res.module.has_value());
    EXPECT_EQ(res.status, "init failed (0xFFFFF0FF)");
    EXPECT_FALSE(state.uninit_called);
}

TEST(EapiTest, ReadsIdentityAndCounters) {
    FakeEapiState state;
    state.strings[eapi::MANUFACTURER_STR] = "congatec";
    state.strings[eapi::NAME_STR] = "conga-TC675";
    state.strings[eapi::SERIAL_STR] = "S1";
    state.strings[eapi::BIOS_REVISION_STR] = "TC675R10";
    state.strings[eapi::HW_REVISION_STR] = "B.1";
    state.strings[eapi::PLATFORM_TYPE_STR] = "COM Express";
    state.values[eapi::SPEC_VERSION] = 0x01000000u;
    state.values[eapi::BOOT_COUNTER] = 42u;
    state.values[eapi::RUNNING_TIME] = 1234u;

    const auto res = eapi::query(make_fake_api(state));
    ASSERT_TRUE(res.module.has_value());
    EXPECT_EQ(res.status, "ok");
    EXPECT_TRUE(state.uninit_called);
    EXPECT_EQ(res.module->source, "EAPI");
    EXPECT_EQ(res.module->manufacturer.text(), "congatec");
    EXPECT_EQ(res.module->board_name.text(), "conga-TC675");
    EXPECT_EQ(res.module->serial.text(), "S1");
    EXPECT_EQ(res.module->bios_revision.text(), "TC675R10");
    EXPECT_EQ(res.module->hw_revision.text(), "B.1");
    EXPECT_EQ(res.module->platform_type.text(), "COM Express");
    EXPECT_EQ(res.module->spec_version.text(), "1.0");
    EXPECT_EQ(res.module->boot_counter.text(), "42");
    EXPECT_EQ(res.module->running_time.text(), "1234 h");
    EXPECT_EQ(res.module->bc_fw_revision.text(), "n/a (not reported)");
    EXPECT_EQ(res.module->part_number.text(), "n/a (not reported)");
    EXPECT_EQ(res.module->ean.text(), "n/a (not reported)");
    EXPECT_EQ(res.module->mfg_date.text(), "n/a (not reported)");
    EXPECT_EQ(res.module->repair_date.text(), "n/a (not reported)");
}

TEST(EapiTest, MoreDataRetry) {
    FakeEapiState state;
    state.more_data_once = true;
    state.strings[eapi::NAME_STR] = std::string(299, 'X');

    const auto res = eapi::query(make_fake_api(state));
    ASSERT_TRUE(res.module.has_value());
    ASSERT_TRUE(res.module->board_name.ok());
    EXPECT_EQ(res.module->board_name.value->size(), 299u);
    EXPECT_EQ(*res.module->board_name.value, std::string(299, 'X'));
}

TEST(EapiTest, ZeroKelvinTemperatureIsDropped) {
    FakeEapiState state;
    state.strings[eapi::NAME_STR] = "TestBoard";
    state.values[eapi::CPU_TEMP] = 0u;
    state.values[eapi::SYSTEM_TEMP] = 3181u;

    const auto res = eapi::query(make_fake_api(state));
    ASSERT_TRUE(res.module.has_value());
    ASSERT_EQ(res.sensors.size(), 1u);
    EXPECT_EQ(res.sensors[0].kind, "Temperature");
    EXPECT_EQ(res.sensors[0].name, "System");
    EXPECT_EQ(res.sensors[0].value, "45.0 C");
}

TEST(EapiTest, UnsupportedSensorsSkipped) {
    FakeEapiState state;
    state.strings[eapi::NAME_STR] = "TestBoard";

    const auto res = eapi::query(make_fake_api(state));
    ASSERT_TRUE(res.module.has_value());
    EXPECT_TRUE(res.sensors.empty());
    EXPECT_EQ(res.status, "ok");
}

TEST(EapiTest, NoIdentityMeansNoModule) {
    FakeEapiState state;

    const auto res = eapi::query(make_fake_api(state));
    EXPECT_FALSE(res.module.has_value());
    EXPECT_EQ(res.status, "initialized but no board data");
    EXPECT_TRUE(state.uninit_called);
}

TEST(EapiTest, SensorFormattingAndBounds) {
    FakeEapiState state;
    state.strings[eapi::NAME_STR] = "SensorBoard";
    state.strings[eapi::REVISION_STR] = "RevA";
    state.values[eapi::CPU_TEMP] = 4733u;  // > 200 C -> dropped
    state.values[eapi::CHIPSET_TEMP] = 3131u;  // 40.0 C
    state.values[eapi::V_CORE] = 0u;           // 0 mV -> dropped
    state.values[eapi::V_3V3] = 3312u;         // 3.312 V
    state.values[eapi::V_5VSB] = 5025u;        // 5.025 V
    state.values[eapi::FAN_CPU] = 0u;          // 0 RPM -> kept
    state.values[eapi::FAN_SYSTEM] = 1850u;    // 1850 RPM

    const auto res = eapi::query(make_fake_api(state));
    ASSERT_TRUE(res.module.has_value());
    EXPECT_EQ(res.module->hw_revision.text(), "RevA");
    ASSERT_EQ(res.sensors.size(), 5u);
    EXPECT_EQ(res.sensors[0].kind, "Temperature");
    EXPECT_EQ(res.sensors[0].name, "Chipset");
    EXPECT_EQ(res.sensors[0].value, "40.0 C");
    EXPECT_EQ(res.sensors[1].kind, "Voltage");
    EXPECT_EQ(res.sensors[1].name, "3.3V");
    EXPECT_EQ(res.sensors[1].value, "3.312 V");
    EXPECT_EQ(res.sensors[2].kind, "Voltage");
    EXPECT_EQ(res.sensors[2].name, "5V standby");
    EXPECT_EQ(res.sensors[2].value, "5.025 V");
    EXPECT_EQ(res.sensors[3].kind, "Fan");
    EXPECT_EQ(res.sensors[3].name, "CPU fan");
    EXPECT_EQ(res.sensors[3].value, "0 RPM");
    EXPECT_EQ(res.sensors[4].kind, "Fan");
    EXPECT_EQ(res.sensors[4].name, "System fan");
    EXPECT_EQ(res.sensors[4].value, "1850 RPM");
}

TEST(DynLibTest, MissingLibraryReportsError) {
    std::string error;
    const auto lib = DynLib::open("definitely-not-here-xyz.dll", error);
    EXPECT_FALSE(lib.has_value());
    EXPECT_FALSE(error.empty());
}

TEST(DynLibTest, CandidatesExeDirFirst) {
    const std::vector<std::string> names = {"a", "b"};
    const std::filesystem::path exe_dir("/x");
    const auto cands = library_candidates(names, exe_dir);
    ASSERT_EQ(cands.size(), 4u);
    EXPECT_EQ(cands[0], std::filesystem::path("/x") / "a");
    EXPECT_EQ(cands[1], std::filesystem::path("/x") / "b");
    EXPECT_EQ(cands[2], std::filesystem::path("a"));
    EXPECT_EQ(cands[3], std::filesystem::path("b"));
}

#ifdef _MSC_VER
TEST(EapiTest, CrashInVendorCallIsContained) {
    FakeEapiState state;
    state.crash_in_get_string = true;

    const auto res = eapi::query(make_fake_api(state));
    EXPECT_FALSE(res.module.has_value());
    EXPECT_EQ(res.status.rfind("crashed in", 0), 0u) << "status was: " << res.status;
}
#endif

}  // namespace
}  // namespace sysinfo
