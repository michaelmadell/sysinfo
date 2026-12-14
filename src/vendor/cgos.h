// UNVERIFIED: written from public spec, not yet tested on real modules.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "vendor/dynlib.h"
#include "vendor/eapi.h"

namespace sysinfo::cgos {

using Handle = uint32_t;

constexpr uint32_t BOARD_CLASS_CPU = 0x00010000u;

struct Time {
    uint16_t year;
    uint16_t month;
    uint16_t day_of_week;
    uint16_t day;
    uint16_t hour;
    uint16_t minute;
    uint16_t second;
    uint16_t ms;
};

struct BoardInfoA {
    uint32_t size;
    uint32_t flags;
    char reserved[16];
    char board[16];
    char board_sub[16];
    char manufacturer_name[16];
    Time mfg_date;
    Time repair_date;
    char serial[16];
    uint16_t product_rev;
    uint16_t bios_rev;
    uint16_t bios_if_rev;
    uint16_t bios_if_build;
    uint32_t classes;
    uint32_t primary_class;
    uint32_t repair_counter;
    char part_number[20];
    char ean[20];
    uint32_t manufacturer_id;
};

struct Api {
    uint32_t (*lib_init)() = nullptr;
    void (*lib_uninit)() = nullptr;
    uint32_t (*lib_version)() = nullptr;
    uint32_t (*board_open)(uint32_t cls, uint32_t num, uint32_t flags, Handle*) = nullptr;
    uint32_t (*board_close)(Handle) = nullptr;
    uint32_t (*board_info)(Handle, BoardInfoA*) = nullptr;
    uint32_t (*boot_counter)(Handle, uint32_t*) = nullptr;
    uint32_t (*running_time)(Handle, uint32_t*) = nullptr;
    uint32_t (*temp_count)(Handle) = nullptr;
    uint32_t (*temp_info)(Handle, uint32_t unit, void* info) = nullptr;
    uint32_t (*temp_current)(Handle, uint32_t unit, uint32_t* value, uint32_t* status) = nullptr;
    uint32_t (*volt_count)(Handle) = nullptr;
    uint32_t (*volt_current)(Handle, uint32_t unit, uint32_t* value, uint32_t* status) = nullptr;
    uint32_t (*fan_count)(Handle) = nullptr;
    uint32_t (*fan_current)(Handle, uint32_t unit, uint32_t* value, uint32_t* status) = nullptr;
};

extern const std::vector<std::string> kLibraryNames;

bool bind(const DynLib& lib, Api& api, std::string& missing);

using Result = eapi::Result;

Result query(const Api& api);

}  // namespace sysinfo::cgos
