#include "vendor/vendor.h"

#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#ifdef _WIN32
#include "util/win_utf8.h"
#endif

#include "vendor/cgos.h"
#include "vendor/dynlib.h"
#include "vendor/eapi.h"

namespace sysinfo {
namespace {

std::string path_to_utf8(const std::filesystem::path& p) {
#ifdef _WIN32
    return wide_to_utf8(p.wstring());
#else
    return p.string();
#endif
}

const Field& prefer_first(const Field& a, const Field& b) {
    return a.ok() ? a : b;
}

template <typename Api, typename BindFn, typename QueryFn>
eapi::Result probe_family(const char* family_name,
                          const std::vector<std::string>& lib_names,
                          const std::filesystem::path& exe_dir,
                          BindFn bind_fn,
                          QueryFn query_fn,
                          std::optional<DynLib>& keep_alive,
                          Diagnostics& diag) {
    const auto candidates = library_candidates(lib_names, exe_dir);
    std::string last_failure;

    for (const auto& cand : candidates) {
        std::string open_err;
        auto lib = DynLib::open(cand, open_err);
        if (!lib.has_value()) {
            std::error_code ec;
            if (std::filesystem::exists(cand, ec)) {
                last_failure = path_to_utf8(cand) + ": " + open_err;
            }
            continue;
        }

        const std::string path_str = path_to_utf8(lib->path());
        Api api{};
        std::string missing;
        if (!bind_fn(*lib, api, missing)) {
            last_failure = path_str + ": missing symbol " + missing;
            continue;
        }

        eapi::Result res = query_fn(api);
        if (res.module.has_value()) {
            keep_alive = std::move(*lib);
            diag.add(family_name, path_str + ": " + res.status);
            return res;
        }

        last_failure = path_str + ": " + res.status;
    }

    if (!last_failure.empty()) {
        diag.add(family_name, last_failure);
    } else {
        diag.add(family_name, "not found");
    }
    return {};
}

}  // namespace

VendorModuleInfo merge_modules(const VendorModuleInfo& cgos, const VendorModuleInfo& eapi) {
    VendorModuleInfo out;
    out.source = "CGOS+EAPI";
    out.manufacturer = prefer_first(cgos.manufacturer, eapi.manufacturer);
    out.board_name = prefer_first(cgos.board_name, eapi.board_name);
    out.serial = prefer_first(cgos.serial, eapi.serial);
    out.part_number = prefer_first(cgos.part_number, eapi.part_number);
    out.ean = prefer_first(cgos.ean, eapi.ean);
    out.hw_revision = prefer_first(cgos.hw_revision, eapi.hw_revision);
    out.bios_revision = prefer_first(cgos.bios_revision, eapi.bios_revision);
    out.bc_fw_revision = prefer_first(cgos.bc_fw_revision, eapi.bc_fw_revision);
    out.platform_type = prefer_first(cgos.platform_type, eapi.platform_type);
    out.spec_version = prefer_first(cgos.spec_version, eapi.spec_version);
    out.mfg_date = prefer_first(cgos.mfg_date, eapi.mfg_date);
    out.repair_date = prefer_first(cgos.repair_date, eapi.repair_date);
    out.boot_counter = prefer_first(cgos.boot_counter, eapi.boot_counter);
    out.running_time = prefer_first(cgos.running_time, eapi.running_time);
    return out;
}

void collect_vendor(SystemReport& report,
                    Diagnostics& diag,
                    const std::filesystem::path& exe_dir) {
    std::optional<DynLib> cgos_lib;
    std::optional<DynLib> eapi_lib;

    eapi::Result cgos_res = probe_family<cgos::Api>(
        "CGOS", cgos::kLibraryNames, exe_dir, cgos::bind, cgos::query, cgos_lib, diag);

    eapi::Result eapi_res = probe_family<eapi::Api>(
        "EAPI", eapi::kLibraryNames, exe_dir, eapi::bind, eapi::query, eapi_lib, diag);

    if (cgos_res.module.has_value() && eapi_res.module.has_value()) {
        report.module = merge_modules(*cgos_res.module, *eapi_res.module);
        report.sensors = !cgos_res.sensors.empty() ? std::move(cgos_res.sensors)
                                                   : std::move(eapi_res.sensors);
    } else if (cgos_res.module.has_value()) {
        report.module = std::move(*cgos_res.module);
        report.sensors = std::move(cgos_res.sensors);
    } else if (eapi_res.module.has_value()) {
        report.module = std::move(*eapi_res.module);
        report.sensors = std::move(eapi_res.sensors);
    }
}

}  // namespace sysinfo
