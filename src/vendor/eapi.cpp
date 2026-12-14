// UNVERIFIED: written from public spec, not yet tested on real modules.
#include "vendor/eapi.h"

#include <cstdio>
#include <string_view>

#ifdef _MSC_VER
#include <windows.h>
#endif

namespace sysinfo::eapi {

#ifdef _WIN32
const std::vector<std::string> kLibraryNames = {
    "EApi.dll",
    "eapi.dll",
    "aaeonEAPI.dll",
    "cgeapi.dll",
    "EApi_1.dll",
};
#else
const std::vector<std::string> kLibraryNames = {
    "libEApi.so",
    "libEApi.so.1",
    "libeapi.so",
    "libaaeonEAPI.so",
    "libcgeapi.so",
};
#endif

namespace {

#ifdef _MSC_VER
bool seh_invoke(void (*fn)(void*), void* ctx) noexcept {
    __try {
        fn(ctx);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <typename F>
bool guarded_call(F&& fn) {
    auto* ptr = &fn;
    return seh_invoke([](void* p) { (*static_cast<F*>(p))(); }, ptr);
}
#else
template <typename F>
bool guarded_call(F&& fn) {
    fn();
    return true;
}
#endif

std::string format_hex_status(Status st) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "0x%08X", static_cast<unsigned int>(st));
    return buf;
}

bool read_string(const Api& api, Id id, Field& out, std::string& crash_fn) {
    constexpr uint32_t kInitialLen = 128;
    constexpr uint32_t kMaxLen = 4096;

    uint32_t len = kInitialLen;
    std::vector<char> buf(len + 1, '\0');
    Status st = UNSUPPORTED;

    if (!guarded_call([&]() { st = api.get_string(id, buf.data(), &len); })) {
        crash_fn = "EApiBoardGetStringA";
        return false;
    }

    if (st == MORE_DATA) {
        if (len == 0) {
            out = Field::na("not reported");
            return true;
        }
        uint32_t retry_len = len > kMaxLen ? kMaxLen : len;
        buf.assign(retry_len + 1, '\0');
        uint32_t call_len = retry_len;
        if (!guarded_call([&]() { st = api.get_string(id, buf.data(), &call_len); })) {
            crash_fn = "EApiBoardGetStringA";
            return false;
        }
        buf[retry_len] = '\0';
    }

    if (st != SUCCESS) {
        out = Field::na("not reported");
        return true;
    }

    buf.back() = '\0';
    out = Field::clean(std::string_view(buf.data()));
    return true;
}

bool read_value(const Api& api, Id id, std::optional<uint32_t>& out, std::string& crash_fn) {
    uint32_t val = 0;
    Status st = UNSUPPORTED;
    if (!guarded_call([&]() { st = api.get_value(id, &val); })) {
        crash_fn = "EApiBoardGetValue";
        return false;
    }
    if (st == SUCCESS) {
        out = val;
    } else {
        out = std::nullopt;
    }
    return true;
}

}  // namespace

bool bind(const DynLib& lib, Api& api, std::string& missing) {
    missing.clear();
    auto load = [&](const char* name, auto& target) {
        void* sym = lib.symbol(name);
        if (!sym) {
            if (!missing.empty()) {
                missing += ", ";
            }
            missing += name;
            target = nullptr;
            return;
        }
        target = reinterpret_cast<std::remove_reference_t<decltype(target)>>(sym);
    };

    load("EApiLibInitialize", api.init);
    load("EApiLibUnInitialize", api.uninit);
    load("EApiBoardGetStringA", api.get_string);
    load("EApiBoardGetValue", api.get_value);
    return missing.empty();
}

Result query(const Api& api) {
    Result res;
    if (!api.init || !api.uninit || !api.get_string || !api.get_value) {
        res.status = "incomplete EAPI function table";
        return res;
    }

    Status init_st = UNSUPPORTED;
    if (!guarded_call([&]() { init_st = api.init(); })) {
        res.status = "crashed in EApiLibInitialize";
        return res;
    }
    if (init_st != SUCCESS) {
        res.status = "init failed (" + format_hex_status(init_st) + ")";
        return res;
    }

    auto finish_uninit = [&]() -> bool {
        Status uninit_st = SUCCESS;
        if (!guarded_call([&]() { uninit_st = api.uninit(); })) {
            res.module = std::nullopt;
            res.sensors.clear();
            res.status = "crashed in EApiLibUnInitialize";
            return false;
        }
        (void)uninit_st;
        return true;
    };

    VendorModuleInfo mod;
    mod.source = "EAPI";
    mod.bc_fw_revision = Field::na("not reported");
    mod.part_number = Field::na("not reported");
    mod.ean = Field::na("not reported");
    mod.mfg_date = Field::na("not reported");
    mod.repair_date = Field::na("not reported");

    std::string crash_fn;
    if (!read_string(api, MANUFACTURER_STR, mod.manufacturer, crash_fn) ||
        !read_string(api, NAME_STR, mod.board_name, crash_fn) ||
        !read_string(api, SERIAL_STR, mod.serial, crash_fn) ||
        !read_string(api, BIOS_REVISION_STR, mod.bios_revision, crash_fn) ||
        !read_string(api, HW_REVISION_STR, mod.hw_revision, crash_fn) ||
        !read_string(api, PLATFORM_TYPE_STR, mod.platform_type, crash_fn)) {
        res.status = "crashed in " + crash_fn;
        return res;
    }

    if (!mod.hw_revision.ok()) {
        if (!read_string(api, REVISION_STR, mod.hw_revision, crash_fn)) {
            res.status = "crashed in " + crash_fn;
            return res;
        }
    }

    const bool has_identity = mod.manufacturer.ok() || mod.board_name.ok() ||
                              mod.serial.ok() || mod.hw_revision.ok() ||
                              mod.bios_revision.ok() || mod.platform_type.ok();
    if (!has_identity) {
        if (!finish_uninit()) {
            return res;
        }
        res.status = "initialized but no board data";
        return res;
    }

    std::optional<uint32_t> val;
    if (!read_value(api, SPEC_VERSION, val, crash_fn)) {
        res.status = "crashed in " + crash_fn;
        return res;
    }
    if (val.has_value()) {
        const uint32_t major = (*val >> 24) & 0xFFu;
        const uint32_t minor = (*val >> 16) & 0xFFu;
        mod.spec_version = Field::of(std::to_string(major) + "." + std::to_string(minor));
    } else {
        mod.spec_version = Field::na("not reported");
    }

    if (!read_value(api, BOOT_COUNTER, val, crash_fn)) {
        res.status = "crashed in " + crash_fn;
        return res;
    }
    mod.boot_counter = val.has_value() ? Field::of(std::to_string(*val))
                                       : Field::na("not reported");

    if (!read_value(api, RUNNING_TIME, val, crash_fn)) {
        res.status = "crashed in " + crash_fn;
        return res;
    }
    mod.running_time = val.has_value() ? Field::of(std::to_string(*val) + " h")
                                       : Field::na("not reported");

    struct SensorSpec {
        Id id;
        const char* name;
    };

    constexpr SensorSpec kTempSensors[] = {
        {CPU_TEMP, "CPU"},
        {CHIPSET_TEMP, "Chipset"},
        {SYSTEM_TEMP, "System"},
    };
    for (const auto& s : kTempSensors) {
        if (!read_value(api, s.id, val, crash_fn)) {
            res.status = "crashed in " + crash_fn;
            return res;
        }
        if (val.has_value() && *val != 0u && *val <= 4732u) {
            const double celsius = (static_cast<double>(*val) - 2731.0) / 10.0;
            char fbuf[32];
            std::snprintf(fbuf, sizeof(fbuf), "%.1f C", celsius);
            res.sensors.push_back(Sensor{"Temperature", s.name, fbuf});
        }
    }

    constexpr SensorSpec kVoltageSensors[] = {
        {V_CORE, "Vcore"},
        {V_2V5, "2.5V"},
        {V_3V3, "3.3V"},
        {V_BAT, "VBAT"},
        {V_5V, "5V"},
        {V_5VSB, "5V standby"},
        {V_12V, "12V"},
    };
    for (const auto& s : kVoltageSensors) {
        if (!read_value(api, s.id, val, crash_fn)) {
            res.status = "crashed in " + crash_fn;
            return res;
        }
        if (val.has_value() && *val != 0u) {
            const double volts = static_cast<double>(*val) / 1000.0;
            char fbuf[32];
            std::snprintf(fbuf, sizeof(fbuf), "%.3f V", volts);
            res.sensors.push_back(Sensor{"Voltage", s.name, fbuf});
        }
    }

    constexpr SensorSpec kFanSensors[] = {
        {FAN_CPU, "CPU fan"},
        {FAN_SYSTEM, "System fan"},
    };
    for (const auto& s : kFanSensors) {
        if (!read_value(api, s.id, val, crash_fn)) {
            res.status = "crashed in " + crash_fn;
            return res;
        }
        if (val.has_value()) {
            res.sensors.push_back(Sensor{"Fan", s.name, std::to_string(*val) + " RPM"});
        }
    }

    if (!finish_uninit()) {
        return res;
    }

    res.module = std::move(mod);
    res.status = "ok";
    return res;
}

}  // namespace sysinfo::eapi
