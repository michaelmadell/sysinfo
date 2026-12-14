// UNVERIFIED: written from public spec, not yet tested on real modules.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "model/report.h"
#include "vendor/dynlib.h"

namespace sysinfo::eapi {

using Status = uint32_t;
using Id = uint32_t;

constexpr Status SUCCESS = 0;
constexpr Status UNSUPPORTED = 0xFFFFFCFFu;
constexpr Status MORE_DATA = 0xFFFFF9FFu;
constexpr Status NOT_INITIALIZED = 0xFFFFFFFFu;

constexpr Id MANUFACTURER_STR = 0;
constexpr Id NAME_STR = 1;
constexpr Id REVISION_STR = 2;
constexpr Id SERIAL_STR = 3;
constexpr Id BIOS_REVISION_STR = 4;
constexpr Id HW_REVISION_STR = 5;
constexpr Id PLATFORM_TYPE_STR = 6;

constexpr Id SPEC_VERSION = 0;
constexpr Id BOOT_COUNTER = 1;
constexpr Id RUNNING_TIME = 2;
constexpr Id PLATFORM_REV = 4;
constexpr Id DRIVER_VERSION = 0x10000u;
constexpr Id LIB_VERSION = 0x10001u;

constexpr Id CPU_TEMP = 0x20000u;
constexpr Id CHIPSET_TEMP = 0x20001u;
constexpr Id SYSTEM_TEMP = 0x20002u;

constexpr Id V_CORE = 0x21004u;
constexpr Id V_2V5 = 0x21008u;
constexpr Id V_3V3 = 0x2100Cu;
constexpr Id V_BAT = 0x21010u;
constexpr Id V_5V = 0x21014u;
constexpr Id V_5VSB = 0x21018u;
constexpr Id V_12V = 0x2101Cu;

constexpr Id FAN_CPU = 0x22000u;
constexpr Id FAN_SYSTEM = 0x22001u;

struct Api {
    Status (*init)() = nullptr;
    Status (*uninit)() = nullptr;
    Status (*get_string)(Id, char*, uint32_t*) = nullptr;
    Status (*get_value)(Id, uint32_t*) = nullptr;
};

extern const std::vector<std::string> kLibraryNames;

bool bind(const DynLib& lib, Api& api, std::string& missing);

struct Result {
    std::optional<VendorModuleInfo> module;
    std::vector<Sensor> sensors;
    std::string status;
};

Result query(const Api& api);

}  // namespace sysinfo::eapi
