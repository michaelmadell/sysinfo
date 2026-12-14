// UNVERIFIED: written from public spec, not yet tested on real modules.
#include "vendor/cgos.h"

#include <cstddef>
#include <cstdio>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include "vendor/guard.h"

namespace sysinfo::cgos {

#ifdef _WIN32
const std::vector<std::string> kLibraryNames = {
    "cgos.dll",
};
#else
const std::vector<std::string> kLibraryNames = {
    "libcgos.so",
    "libcgos.so.1",
};
#endif

namespace {

constexpr uint32_t kMaxSensorsPerKind = 64u;

std::string_view bounded_sv(const char* buf, std::size_t max_len) {
    std::size_t len = 0;
    while (len < max_len && buf[len] != '\0') {
        ++len;
    }
    return std::string_view(buf, len);
}

Field format_date(const Time& t) {
    if (t.year < 1990 || t.month < 1 || t.month > 12 || t.day < 1 || t.day > 31) {
        return Field::na("not reported");
    }
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%04u-%02u-%02u",
                  static_cast<unsigned int>(t.year),
                  static_cast<unsigned int>(t.month),
                  static_cast<unsigned int>(t.day));
    return Field::of(buf);
}

Field format_bios_rev(uint16_t bios_rev) {
    if (bios_rev == 0) {
        return Field::na("not reported");
    }
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%X.%02X",
                  static_cast<unsigned int>((bios_rev >> 8) & 0xFFu),
                  static_cast<unsigned int>(bios_rev & 0xFFu));
    return Field::of(buf);
}

Field format_hw_rev(uint16_t product_rev) {
    if (product_rev == 0) {
        return Field::na("not reported");
    }
    const unsigned int hi = (product_rev >> 8) & 0xFFu;
    const unsigned int lo = product_rev & 0xFFu;
    char buf[32];
    if ((hi >= 'A' && hi <= 'Z') || (hi >= 'a' && hi <= 'z')) {
        std::snprintf(buf, sizeof(buf), "%c.%u", static_cast<char>(hi), lo);
    } else {
        std::snprintf(buf, sizeof(buf), "0x%04X", static_cast<unsigned int>(product_rev));
    }
    return Field::of(buf);
}

std::string temp_type_name(uint32_t type, uint32_t index) {
    switch (type) {
        case 0x00010000u:
            return "CPU";
        case 0x00020000u:
            return "Box";
        case 0x00030000u:
            return "Environment";
        case 0x00040000u:
            return "Board";
        case 0x00050000u:
            return "Backplane";
        case 0x00060000u:
            return "Chipset";
        case 0x00070000u:
            return "Video";
        case 0x00080000u:
            return "Other";
        default:
            return "Temperature " + std::to_string(index);
    }
}

}  // namespace

bool bind(const DynLib& lib, Api& api, std::string& missing) {
    missing.clear();

    auto load_required = [&](const char* name, auto& target) {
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

    auto load_optional = [&](const char* name, auto& target) {
        void* sym = lib.symbol(name);
        target = sym ? reinterpret_cast<std::remove_reference_t<decltype(target)>>(sym) : nullptr;
    };

    load_required("CgosLibInitialize", api.lib_init);
    load_required("CgosLibUninitialize", api.lib_uninit);
    load_required("CgosLibGetVersion", api.lib_version);
    load_required("CgosBoardOpen", api.board_open);
    load_required("CgosBoardClose", api.board_close);
    load_required("CgosBoardGetInfoA", api.board_info);

    load_optional("CgosBoardGetBootCounter", api.boot_counter);
    load_optional("CgosBoardGetRunningTimeMeter", api.running_time);
    load_optional("CgosTemperatureCount", api.temp_count);
    load_optional("CgosTemperatureGetInfo", api.temp_info);
    load_optional("CgosTemperatureGetCurrent", api.temp_current);
    load_optional("CgosVoltageCount", api.volt_count);
    load_optional("CgosVoltageGetCurrent", api.volt_current);
    load_optional("CgosFanCount", api.fan_count);
    load_optional("CgosFanGetCurrent", api.fan_current);

    return missing.empty();
}

Result query(const Api& api) {
    Result res;
    if (!api.lib_init || !api.lib_uninit || !api.board_open || !api.board_close || !api.board_info) {
        res.status = "incomplete CGOS function table";
        return res;
    }

    uint32_t init_ok = 0;
    if (!guarded_call([&]() { init_ok = api.lib_init(); })) {
        res.status = "crashed in CgosLibInitialize";
        return res;
    }
    if (init_ok == 0u) {
        res.status = "init failed";
        return res;
    }

    auto finish_uninit = [&]() -> bool {
        if (!guarded_call([&]() { api.lib_uninit(); })) {
            res.module = std::nullopt;
            res.sensors.clear();
            res.status = "crashed in CgosLibUninitialize";
            return false;
        }
        return true;
    };

    Handle h = 0;
    uint32_t open_ok = 0;
    if (!guarded_call([&]() { open_ok = api.board_open(BOARD_CLASS_CPU, 0u, 0u, &h); })) {
        res.status = "crashed in CgosBoardOpen";
        return res;
    }
    if (open_ok == 0u) {
        if (!guarded_call([&]() { open_ok = api.board_open(0u, 0u, 0u, &h); })) {
            res.status = "crashed in CgosBoardOpen";
            return res;
        }
    }
    if (open_ok == 0u) {
        if (!finish_uninit()) {
            return res;
        }
        res.status = "board open failed (driver not running?)";
        return res;
    }

    auto finish_close_and_uninit = [&]() -> bool {
        uint32_t close_ok = 0;
        if (!guarded_call([&]() { close_ok = api.board_close(h); })) {
            res.module = std::nullopt;
            res.sensors.clear();
            res.status = "crashed in CgosBoardClose";
            return false;
        }
        (void)close_ok;
        return finish_uninit();
    };

    alignas(BoardInfoA) uint8_t raw_buf[1024] = {};
    auto* info = reinterpret_cast<BoardInfoA*>(raw_buf);
    info->size = static_cast<uint32_t>(sizeof(BoardInfoA));

    uint32_t info_ok = 0;
    if (!guarded_call([&]() { info_ok = api.board_info(h, info); })) {
        res.status = "crashed in CgosBoardGetInfoA";
        return res;
    }
    if (info_ok == 0u) {
        if (!finish_close_and_uninit()) {
            return res;
        }
        res.status = "board info failed";
        return res;
    }

    VendorModuleInfo mod;
    mod.source = "CGOS";

    Field mfr = Field::clean(bounded_sv(info->manufacturer_name, sizeof(info->manufacturer_name)));
    mod.manufacturer = mfr.ok() ? std::move(mfr) : Field::of("congatec");

    Field board = Field::clean(bounded_sv(info->board, sizeof(info->board)));
    Field board_sub = Field::clean(bounded_sv(info->board_sub, sizeof(info->board_sub)));
    if (board.ok() && board_sub.ok()) {
        mod.board_name = Field::of(*board.value + " " + *board_sub.value);
    } else if (board.ok()) {
        mod.board_name = std::move(board);
    } else if (board_sub.ok()) {
        mod.board_name = std::move(board_sub);
    } else {
        mod.board_name = Field::na("not reported");
    }

    mod.serial = Field::clean(bounded_sv(info->serial, sizeof(info->serial)));
    mod.part_number = Field::clean(bounded_sv(info->part_number, sizeof(info->part_number)));
    mod.ean = Field::clean(bounded_sv(info->ean, sizeof(info->ean)));
    mod.bios_revision = format_bios_rev(info->bios_rev);
    mod.hw_revision = format_hw_rev(info->product_rev);
    mod.bc_fw_revision = Field::na("not reported");
    mod.platform_type = Field::na("not reported");
    mod.spec_version = Field::na("not reported");
    mod.mfg_date = format_date(info->mfg_date);
    mod.repair_date = format_date(info->repair_date);

    if (api.boot_counter != nullptr) {
        uint32_t val = 0;
        uint32_t ok = 0;
        if (!guarded_call([&]() { ok = api.boot_counter(h, &val); })) {
            res.status = "crashed in CgosBoardGetBootCounter";
            return res;
        }
        mod.boot_counter = (ok != 0u) ? Field::of(std::to_string(val)) : Field::na("not reported");
    } else {
        mod.boot_counter = Field::na("not reported");
    }

    if (api.running_time != nullptr) {
        uint32_t val = 0;
        uint32_t ok = 0;
        if (!guarded_call([&]() { ok = api.running_time(h, &val); })) {
            res.status = "crashed in CgosBoardGetRunningTimeMeter";
            return res;
        }
        mod.running_time =
            (ok != 0u) ? Field::of(std::to_string(val) + " h") : Field::na("not reported");
    } else {
        mod.running_time = Field::na("not reported");
    }

    if (api.temp_count != nullptr && api.temp_current != nullptr) {
        uint32_t count = 0;
        if (!guarded_call([&]() { count = api.temp_count(h); })) {
            res.status = "crashed in CgosTemperatureCount";
            return res;
        }
        if (count > kMaxSensorsPerKind) {
            count = kMaxSensorsPerKind;
        }
        for (uint32_t i = 0; i < count; ++i) {
            uint32_t val = 0;
            uint32_t st = 0;
            uint32_t ok = 0;
            if (!guarded_call([&]() { ok = api.temp_current(h, i, &val, &st); })) {
                res.status = "crashed in CgosTemperatureGetCurrent";
                return res;
            }
            if (ok == 0u || val == 0u || val > 200000u) {
                continue;
            }
            std::string name = "Temperature " + std::to_string(i);
            if (api.temp_info != nullptr) {
                uint32_t tinfo[64] = {};
                tinfo[0] = static_cast<uint32_t>(11u * sizeof(uint32_t));
                uint32_t info_res = 0;
                if (!guarded_call([&]() { info_res = api.temp_info(h, i, tinfo); })) {
                    res.status = "crashed in CgosTemperatureGetInfo";
                    return res;
                }
                if (info_res != 0u) {
                    name = temp_type_name(tinfo[1], i);
                }
            }
            const double celsius = static_cast<double>(val) / 1000.0;
            char fbuf[32];
            std::snprintf(fbuf, sizeof(fbuf), "%.1f C", celsius);
            res.sensors.push_back(Sensor{"Temperature", std::move(name), fbuf});
        }
    }

    if (api.volt_count != nullptr && api.volt_current != nullptr) {
        uint32_t count = 0;
        if (!guarded_call([&]() { count = api.volt_count(h); })) {
            res.status = "crashed in CgosVoltageCount";
            return res;
        }
        if (count > kMaxSensorsPerKind) {
            count = kMaxSensorsPerKind;
        }
        for (uint32_t i = 0; i < count; ++i) {
            uint32_t val = 0;
            uint32_t st = 0;
            uint32_t ok = 0;
            if (!guarded_call([&]() { ok = api.volt_current(h, i, &val, &st); })) {
                res.status = "crashed in CgosVoltageGetCurrent";
                return res;
            }
            if (ok == 0u || val == 0u) {
                continue;
            }
            const double volts = static_cast<double>(val) / 1000.0;
            char fbuf[32];
            std::snprintf(fbuf, sizeof(fbuf), "%.3f V", volts);
            res.sensors.push_back(Sensor{"Voltage", "Voltage " + std::to_string(i), fbuf});
        }
    }

    if (api.fan_count != nullptr && api.fan_current != nullptr) {
        uint32_t count = 0;
        if (!guarded_call([&]() { count = api.fan_count(h); })) {
            res.status = "crashed in CgosFanCount";
            return res;
        }
        if (count > kMaxSensorsPerKind) {
            count = kMaxSensorsPerKind;
        }
        for (uint32_t i = 0; i < count; ++i) {
            uint32_t val = 0;
            uint32_t st = 0;
            uint32_t ok = 0;
            if (!guarded_call([&]() { ok = api.fan_current(h, i, &val, &st); })) {
                res.status = "crashed in CgosFanGetCurrent";
                return res;
            }
            if (ok == 0u) {
                continue;
            }
            res.sensors.push_back(
                Sensor{"Fan", "Fan " + std::to_string(i), std::to_string(val) + " RPM"});
        }
    }

    if (!finish_close_and_uninit()) {
        return res;
    }

    res.module = std::move(mod);
    res.status = "ok";
    return res;
}

}  // namespace sysinfo::cgos
