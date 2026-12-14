#include "collect/collect.h"

#include <ctime>
#include <exception>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "cli.h"
#include "model/diagnostics.h"
#include "smbios/decode.h"
#include "smbios/parser.h"
#include "util/strings.h"

namespace sysinfo {
namespace {

enum class RunStatus { Missing, Ok, TimedOut, Error };

template <class T>
struct RunOutcome {
    RunStatus status = RunStatus::Missing;
    std::optional<T> value;
    std::string error_detail;
};

std::string timeout_status(std::chrono::milliseconds timeout) {
    return "timed out after " + std::to_string(timeout.count()) + " ms";
}

std::string exception_reason(const std::exception& e) {
    const char* what = e.what();
    if (what != nullptr && what[0] != '\0') {
        return std::string("error: ") + what;
    }
    return "error: unknown exception";
}

template <class T>
std::string failure_reason(const RunOutcome<T>& outcome) {
    switch (outcome.status) {
        case RunStatus::TimedOut:
            return "timed out";
        case RunStatus::Error:
            return outcome.error_detail.empty() ? "error: unknown exception" : outcome.error_detail;
        case RunStatus::Missing:
        case RunStatus::Ok:
            return "not available";
    }
    return "not available";
}

template <class T>
RunOutcome<T> run_source(const std::function<T()>& fn,
                         std::chrono::milliseconds timeout,
                         const char* diag_name,
                         Diagnostics& diag) {
    if (!fn) {
        if (diag_name != nullptr) {
            diag.add(diag_name, "not available");
        }
        return {RunStatus::Missing, std::nullopt, {}};
    }
    try {
        auto res = run_with_timeout<T>(timeout, fn);
        if (!res.has_value()) {
            if (diag_name != nullptr) {
                diag.add(diag_name, timeout_status(timeout));
            }
            return {RunStatus::TimedOut, std::nullopt, {}};
        }
        if (diag_name != nullptr) {
            diag.add(diag_name, "ok");
        }
        return {RunStatus::Ok, std::move(res), {}};
    } catch (const std::exception& e) {
        const std::string detail = exception_reason(e);
        if (diag_name != nullptr) {
            diag.add(diag_name, detail);
        }
        return {RunStatus::Error, std::nullopt, detail};
    } catch (...) {
        const std::string detail = "error: unknown exception";
        if (diag_name != nullptr) {
            diag.add(diag_name, detail);
        }
        return {RunStatus::Error, std::nullopt, detail};
    }
}

void fill_na_if_empty(Field& f, std::string_view reason) {
    if (!f.ok() && f.reason.empty()) {
        f = Field::na(std::string(reason));
    }
}

void set_all_na(SystemInfo& s, const std::string& reason) {
    s.manufacturer = Field::na(reason);
    s.product = Field::na(reason);
    s.version = Field::na(reason);
    s.serial = Field::na(reason);
    s.uuid = Field::na(reason);
    s.sku = Field::na(reason);
    s.family = Field::na(reason);
    s.chassis_type = Field::na(reason);
    s.chassis_manufacturer = Field::na(reason);
    s.chassis_serial = Field::na(reason);
}

void normalize(SystemInfo& s, std::string_view reason) {
    fill_na_if_empty(s.manufacturer, reason);
    fill_na_if_empty(s.product, reason);
    fill_na_if_empty(s.version, reason);
    fill_na_if_empty(s.serial, reason);
    fill_na_if_empty(s.uuid, reason);
    fill_na_if_empty(s.sku, reason);
    fill_na_if_empty(s.family, reason);
    fill_na_if_empty(s.chassis_type, reason);
    fill_na_if_empty(s.chassis_manufacturer, reason);
    fill_na_if_empty(s.chassis_serial, reason);
}

void normalize(BaseboardInfo& b, std::string_view reason) {
    fill_na_if_empty(b.manufacturer, reason);
    fill_na_if_empty(b.product, reason);
    fill_na_if_empty(b.version, reason);
    fill_na_if_empty(b.serial, reason);
    fill_na_if_empty(b.asset_tag, reason);
    fill_na_if_empty(b.board_type, reason);
}

void set_all_na(OsInfo& o, const std::string& reason) {
    o.name = Field::na(reason);
    o.version = Field::na(reason);
    o.kernel = Field::na(reason);
    o.architecture = Field::na(reason);
    o.uptime = Field::na(reason);
}

void normalize(OsInfo& o, std::string_view reason) {
    fill_na_if_empty(o.name, reason);
    fill_na_if_empty(o.version, reason);
    fill_na_if_empty(o.kernel, reason);
    fill_na_if_empty(o.architecture, reason);
    fill_na_if_empty(o.uptime, reason);
}

void set_all_na(CpuInfo& c, const std::string& reason) {
    c.vendor = Field::na(reason);
    c.brand = Field::na(reason);
    c.family_model_stepping = Field::na(reason);
    c.physical_cores = Field::na(reason);
    c.logical_processors = Field::na(reason);
    c.sockets = Field::na(reason);
    c.base_clock = Field::na(reason);
    c.max_clock = Field::na(reason);
    c.l1_cache = Field::na(reason);
    c.l2_cache = Field::na(reason);
    c.l3_cache = Field::na(reason);
    c.features = Field::na(reason);
    c.socket_designation = Field::na(reason);
}

void normalize(CpuInfo& c, std::string_view reason) {
    fill_na_if_empty(c.vendor, reason);
    fill_na_if_empty(c.brand, reason);
    fill_na_if_empty(c.family_model_stepping, reason);
    fill_na_if_empty(c.physical_cores, reason);
    fill_na_if_empty(c.logical_processors, reason);
    fill_na_if_empty(c.sockets, reason);
    fill_na_if_empty(c.base_clock, reason);
    fill_na_if_empty(c.max_clock, reason);
    fill_na_if_empty(c.l1_cache, reason);
    fill_na_if_empty(c.l2_cache, reason);
    fill_na_if_empty(c.l3_cache, reason);
    fill_na_if_empty(c.features, reason);
    fill_na_if_empty(c.socket_designation, reason);
}

void normalize(Disk& d, std::string_view reason) {
    fill_na_if_empty(d.model, reason);
    fill_na_if_empty(d.serial, reason);
    fill_na_if_empty(d.firmware, reason);
    fill_na_if_empty(d.capacity, reason);
    fill_na_if_empty(d.bus, reason);
    fill_na_if_empty(d.media, reason);
}

void normalize(Volume& v, std::string_view reason) {
    fill_na_if_empty(v.mount, reason);
    fill_na_if_empty(v.filesystem, reason);
    fill_na_if_empty(v.label, reason);
    fill_na_if_empty(v.size, reason);
    fill_na_if_empty(v.free, reason);
}

void normalize(GpuInfo& g, std::string_view reason) {
    fill_na_if_empty(g.name, reason);
    fill_na_if_empty(g.vendor, reason);
}

void normalize(NetAdapter& a, std::string_view reason) {
    fill_na_if_empty(a.name, reason);
    fill_na_if_empty(a.description, reason);
    fill_na_if_empty(a.mac, reason);
    fill_na_if_empty(a.state, reason);
    fill_na_if_empty(a.speed, reason);
}

std::tm to_local_tm(std::time_t t) {
    std::tm tm_val{};
#ifdef _WIN32
    localtime_s(&tm_val, &t);
#else
    localtime_r(&t, &tm_val);
#endif
    return tm_val;
}

std::tm to_utc_tm(std::time_t t) {
    std::tm tm_val{};
#ifdef _WIN32
    gmtime_s(&tm_val, &t);
#else
    gmtime_r(&t, &tm_val);
#endif
    return tm_val;
}

std::string format_timestamp(const std::tm& tm_val) {
    char buf[32];
    if (std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tm_val) == 0) {
        return {};
    }
    return std::string(buf);
}

struct SmbiosOutcome {
    std::optional<RawSmbios> raw;
    std::vector<DiagEntry> diags;
};

struct VendorOutcome {
    SystemReport report;
    std::vector<DiagEntry> diags;
};

const DiagEntry* find_diag(const std::vector<DiagEntry>& entries, std::string_view source) {
    for (const auto& e : entries) {
        if (e.source == source) {
            return &e;
        }
    }
    return nullptr;
}

}  // namespace

SystemReport collect_report(const PlatformSources& sources, const CollectConfig& config) {
    SystemReport report;
    Diagnostics diag;
    const auto timeout = config.timeout;

    // 1. Header
    if (auto h = run_source(sources.header, timeout, "Header", diag); h.value.has_value()) {
        report.header.hostname = std::move(h.value->hostname);
        report.header.elevated = std::move(h.value->elevated);
        fill_na_if_empty(report.header.hostname, "not reported");
        fill_na_if_empty(report.header.elevated, "not reported");
    } else {
        const std::string reason = failure_reason(h);
        report.header.hostname = Field::na(reason);
        report.header.elevated = Field::na(reason);
    }
    report.header.version_line = version_line();
    const std::time_t now = std::time(nullptr);
    report.header.collected_local = format_timestamp(to_local_tm(now));
    report.header.collected_utc = format_timestamp(to_utc_tm(now));

    // 2. SMBIOS (and fallbacks when absent)
    bool smbios_ok = false;
    std::string modules_na_reason = "not reported";
    std::string smbios_fail_reason = "not available";
    std::optional<smbios::ProcessorSmbios> proc_smbios;

    if (!sources.smbios) {
        diag.add("SMBIOS", "not available");
    } else {
        try {
            auto smbios_fn = sources.smbios;
            auto res = run_with_timeout<SmbiosOutcome>(
                timeout, [fn = std::move(smbios_fn)]() -> SmbiosOutcome {
                    Diagnostics local_diag;
                    auto raw = fn(local_diag);
                    return SmbiosOutcome{std::move(raw), local_diag.entries()};
                });
            if (!res.has_value()) {
                diag.add("SMBIOS", timeout_status(timeout));
                modules_na_reason = "timed out";
                smbios_fail_reason = "timed out";
            } else {
                for (const auto& entry : res->diags) {
                    diag.add(entry.source, entry.status);
                }
                const DiagEntry* existing_smbios = find_diag(res->diags, "SMBIOS");
                if (res->raw.has_value()) {
                    smbios_ok = true;
                    const smbios::Table table = smbios::parse_table(
                        res->raw->table, res->raw->major, res->raw->minor);
                    if (existing_smbios == nullptr) {
                        diag.add("SMBIOS",
                                 "ok (" + std::to_string(table.major) + "." +
                                     std::to_string(table.minor) + ", " +
                                     std::to_string(table.structures.size()) + " structures" +
                                     (table.truncated ? ", truncated" : "") + ")");
                    }
                    report.system = smbios::decode_system(table);
                    report.baseboards = smbios::decode_baseboards(table);
                    report.bios = smbios::decode_bios(table);
                    proc_smbios = smbios::decode_processors(table);
                    report.memory.modules = smbios::decode_memory(table);
                    if (report.memory.modules.empty()) {
                        report.memory.modules_status = Field::na("not reported");
                    }
                } else {
                    if (existing_smbios == nullptr) {
                        diag.add("SMBIOS", "not available");
                    } else if (icontains(existing_smbios->status, "requires root")) {
                        modules_na_reason = "requires root";
                    }
                }
            }
        } catch (const std::exception& e) {
            const std::string detail = exception_reason(e);
            diag.add("SMBIOS", detail);
            smbios_fail_reason = detail;
        } catch (...) {
            const std::string detail = "error: unknown exception";
            diag.add("SMBIOS", detail);
            smbios_fail_reason = detail;
        }
    }

    if (!smbios_ok) {
        report.memory.modules_status = Field::na(modules_na_reason);

        if (auto sys = run_source(sources.system_fallback, timeout, nullptr, diag);
            sys.value.has_value()) {
            report.system = std::move(*sys.value);
            normalize(report.system, "not reported");
        } else {
            const std::string reason =
                sys.status == RunStatus::Missing ? smbios_fail_reason : failure_reason(sys);
            set_all_na(report.system, reason);
        }

        if (auto bbs = run_source(sources.baseboards_fallback, timeout, nullptr, diag);
            bbs.value.has_value()) {
            report.baseboards = std::move(*bbs.value);
            for (auto& bb : report.baseboards) {
                normalize(bb, "not reported");
            }
        }

        if (auto bios = run_source(sources.bios_fallback, timeout, nullptr, diag);
            bios.value.has_value()) {
            report.bios = std::move(*bios.value);
            fill_na_if_empty(report.bios.vendor, "not reported");
            fill_na_if_empty(report.bios.version, "not reported");
            fill_na_if_empty(report.bios.release_date, "not reported");
        } else {
            const std::string reason =
                bios.status == RunStatus::Missing ? smbios_fail_reason : failure_reason(bios);
            report.bios.vendor = Field::na(reason);
            report.bios.version = Field::na(reason);
            report.bios.release_date = Field::na(reason);
        }
    }

    // 3. OS
    if (auto os_res = run_source(sources.os, timeout, "OS", diag); os_res.value.has_value()) {
        report.os = std::move(*os_res.value);
        normalize(report.os, "not reported");
    } else {
        set_all_na(report.os, failure_reason(os_res));
    }

    // 4. CPU (with SMBIOS Type 4 gap filling)
    const auto cpu_res = run_source(sources.cpu, timeout, "CPU", diag);
    if (cpu_res.value.has_value()) {
        report.cpu = *cpu_res.value;
    } else {
        set_all_na(report.cpu, failure_reason(cpu_res));
    }
    if (proc_smbios.has_value() && cpu_res.status != RunStatus::TimedOut &&
        cpu_res.status != RunStatus::Error) {
        if (!report.cpu.socket_designation.ok() && proc_smbios->socket.ok()) {
            report.cpu.socket_designation = proc_smbios->socket;
        }
        if (!report.cpu.max_clock.ok() && proc_smbios->max_speed.ok()) {
            report.cpu.max_clock = proc_smbios->max_speed;
        }
        if (!report.cpu.physical_cores.ok() && proc_smbios->core_count.ok()) {
            report.cpu.physical_cores = proc_smbios->core_count;
        }
        if (!report.cpu.sockets.ok() && proc_smbios->sockets > 0) {
            report.cpu.sockets = Field::of(std::to_string(proc_smbios->sockets));
        }
    }
    if (cpu_res.status == RunStatus::Ok) {
        normalize(report.cpu, "not reported");
    }

    // 5. Memory totals
    if (auto mem_res = run_source(sources.memory_totals, timeout, "Memory", diag);
        mem_res.value.has_value()) {
        report.memory.total = std::move(mem_res.value->total);
        report.memory.available = std::move(mem_res.value->available);
        fill_na_if_empty(report.memory.total, "not reported");
        fill_na_if_empty(report.memory.available, "not reported");
    } else {
        const std::string reason = failure_reason(mem_res);
        report.memory.total = Field::na(reason);
        report.memory.available = Field::na(reason);
    }

    // 6. Storage
    if (auto disks_res = run_source(sources.disks, timeout, "Storage", diag);
        disks_res.value.has_value()) {
        report.disks = std::move(*disks_res.value);
        for (auto& d : report.disks) {
            normalize(d, "not reported");
        }
    }

    // 7. Volumes
    if (auto vols_res = run_source(sources.volumes, timeout, "Volumes", diag);
        vols_res.value.has_value()) {
        report.volumes = std::move(*vols_res.value);
        for (auto& v : report.volumes) {
            normalize(v, "not reported");
        }
    }

    // 8. Graphics
    if (auto gpus_res = run_source(sources.gpus, timeout, "Graphics", diag);
        gpus_res.value.has_value()) {
        report.gpus = std::move(*gpus_res.value);
        for (auto& g : report.gpus) {
            normalize(g, "not reported");
        }
    }

    // 9. Network
    if (auto net_res = run_source(sources.adapters, timeout, "Network", diag);
        net_res.value.has_value()) {
        report.adapters = std::move(*net_res.value);
        for (auto& a : report.adapters) {
            normalize(a, "not reported");
        }
    }

    // 10. Firmware mode
    if (!sources.firmware_mode) {
        diag.add("Firmware", "not available");
        if (!report.bios.boot_mode.ok()) {
            report.bios.boot_mode = Field::na("not available");
        }
        if (!report.bios.secure_boot.ok()) {
            report.bios.secure_boot = Field::na("not available");
        }
    } else {
        auto fw_fn = sources.firmware_mode;
        BiosInfo bios_copy = report.bios;
        try {
            auto fw_res = run_with_timeout<BiosInfo>(
                timeout, [fn = std::move(fw_fn), b = std::move(bios_copy)]() mutable -> BiosInfo {
                    fn(b);
                    return b;
                });
            if (!fw_res.has_value()) {
                diag.add("Firmware", timeout_status(timeout));
                report.bios.boot_mode = Field::na("timed out");
                report.bios.secure_boot = Field::na("timed out");
            } else {
                diag.add("Firmware", "ok");
                report.bios.boot_mode = std::move(fw_res->boot_mode);
                report.bios.secure_boot = std::move(fw_res->secure_boot);
                fill_na_if_empty(report.bios.boot_mode, "not reported");
                fill_na_if_empty(report.bios.secure_boot, "not reported");
            }
        } catch (const std::exception& e) {
            const std::string detail = exception_reason(e);
            diag.add("Firmware", detail);
            report.bios.boot_mode = Field::na(detail);
            report.bios.secure_boot = Field::na(detail);
        } catch (...) {
            const std::string detail = "error: unknown exception";
            diag.add("Firmware", detail);
            report.bios.boot_mode = Field::na(detail);
            report.bios.secure_boot = Field::na(detail);
        }
    }

    // 11. Vendor
    if (!sources.vendor) {
        diag.add("Vendor", "not available");
    } else {
        auto vendor_fn = sources.vendor;
        SystemReport report_copy = report;
        report_copy.diagnostics = diag.entries();
        try {
            auto v_res = run_with_timeout<VendorOutcome>(
                timeout,
                [fn = std::move(vendor_fn), r = std::move(report_copy)]() mutable -> VendorOutcome {
                    Diagnostics local_diag;
                    fn(r, local_diag);
                    return VendorOutcome{std::move(r), local_diag.entries()};
                });
            if (!v_res.has_value()) {
                diag.add("Vendor", timeout_status(timeout));
            } else {
                report = std::move(v_res->report);
                for (const auto& entry : v_res->diags) {
                    diag.add(entry.source, entry.status);
                }
                if (find_diag(v_res->diags, "Vendor") == nullptr) {
                    diag.add("Vendor", "ok");
                }
            }
        } catch (const std::exception& e) {
            diag.add("Vendor", exception_reason(e));
        } catch (...) {
            diag.add("Vendor", "error: unknown exception");
        }
    }

    report.diagnostics = diag.entries();
    return report;
}

}  // namespace sysinfo
