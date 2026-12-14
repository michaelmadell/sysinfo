#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "util/strings.h"

namespace sysinfo {

struct Field {
    std::optional<std::string> value;
    std::string reason;

    static Field of(std::string v) { return Field{std::move(v), {}}; }

    static Field clean(std::string_view raw) {
        std::string cleaned = clean_string(raw);
        if (cleaned.empty() || is_placeholder(cleaned)) {
            return na("not reported");
        }
        return of(std::move(cleaned));
    }

    static Field na(std::string reason) { return Field{std::nullopt, std::move(reason)}; }

    bool ok() const { return value.has_value(); }

    std::string text() const {
        if (value.has_value()) {
            return *value;
        }
        return "n/a (" + reason + ")";
    }
};

struct ReportHeader {
    std::string version_line;
    std::string collected_local;
    std::string collected_utc;
    Field hostname;
    Field elevated;
};

struct SystemInfo {
    Field manufacturer;
    Field product;
    Field version;
    Field serial;
    Field uuid;
    Field sku;
    Field family;
    Field chassis_type;
    Field chassis_manufacturer;
    Field chassis_serial;
};

struct BaseboardInfo {
    Field manufacturer;
    Field product;
    Field version;
    Field serial;
    Field asset_tag;
    Field board_type;
};

struct VendorModuleInfo {
    std::string source;  // "EAPI" or "CGOS" or "CGOS+EAPI"
    Field manufacturer;
    Field board_name;
    Field serial;
    Field part_number;
    Field ean;
    Field hw_revision;
    Field bios_revision;
    Field bc_fw_revision;
    Field platform_type;
    Field spec_version;
    Field mfg_date;
    Field repair_date;
    Field boot_counter;
    Field running_time;
};

struct BiosInfo {
    Field vendor;
    Field version;
    Field release_date;
    Field boot_mode;
    Field secure_boot;
};

struct OsInfo {
    Field name;
    Field version;
    Field kernel;
    Field architecture;
    Field uptime;
};

struct CpuInfo {
    Field vendor;
    Field brand;
    Field family_model_stepping;
    Field physical_cores;
    Field logical_processors;
    Field sockets;
    Field base_clock;
    Field max_clock;
    Field l1_cache;
    Field l2_cache;
    Field l3_cache;
    Field features;
    Field socket_designation;
};

struct MemoryModule {
    Field locator;
    Field size;
    Field type;
    Field speed;
    Field configured_speed;
    Field manufacturer;
    Field part_number;
    Field serial;
    Field form_factor;
    bool empty = false;
};

struct MemoryInfo {
    Field total;
    Field available;
    std::vector<MemoryModule> modules;
    Field modules_status;  // n/a reason when modules unknown
};

struct Disk {
    Field model;
    Field serial;
    Field firmware;
    Field capacity;
    Field bus;
    Field media;
};

struct Volume {
    Field mount;
    Field filesystem;
    Field label;
    Field size;
    Field free;
};

struct GpuInfo {
    Field name;
    Field vendor;
};

struct NetAdapter {
    Field name;
    Field description;
    Field mac;
    Field state;
    Field speed;
    std::vector<std::string> ipv4;
    std::vector<std::string> ipv6;
};

struct Sensor {
    std::string kind;  // "Temperature" | "Voltage" | "Fan"
    std::string name;
    std::string value;
};

struct DiagEntry {
    std::string source;
    std::string status;
};

struct SystemReport {
    ReportHeader header;
    SystemInfo system;
    std::vector<BaseboardInfo> baseboards;
    std::optional<VendorModuleInfo> module;
    BiosInfo bios;
    OsInfo os;
    CpuInfo cpu;
    MemoryInfo memory;
    std::vector<Disk> disks;
    std::vector<Volume> volumes;
    std::vector<GpuInfo> gpus;
    std::vector<NetAdapter> adapters;
    std::vector<Sensor> sensors;
    std::vector<DiagEntry> diagnostics;
};

}  // namespace sysinfo
