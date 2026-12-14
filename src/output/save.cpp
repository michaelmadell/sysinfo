#include "output/save.h"

#include <cerrno>
#include <cstdlib>
#include <fstream>
#include <system_error>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include "util/strings.h"
#include "util/win_utf8.h"

namespace sysinfo {
namespace {

std::filesystem::path path_from_utf8(std::string_view s) {
#ifdef _WIN32
    return std::filesystem::path(utf8_to_wide(s));
#else
    return std::filesystem::path(s);
#endif
}

std::string path_to_utf8(const std::filesystem::path& p) {
#ifdef _WIN32
    return wide_to_utf8(p.wstring());
#else
    return p.string();
#endif
}

Field clean_serial_field(const Field& f) {
    if (!f.ok()) {
        return Field::na("not available");
    }
    return Field::clean(*f.value);
}

bool same_dir(const std::filesystem::path& a, const std::filesystem::path& b) {
    std::error_code ec;
    if (std::filesystem::equivalent(a, b, ec) && !ec) {
        return true;
    }
    const std::filesystem::path na = a.lexically_normal();
    const std::filesystem::path nb = b.lexically_normal();
#ifdef _WIN32
    return iequals(path_to_utf8(na), path_to_utf8(nb));
#else
    return na == nb;
#endif
}

void add_unique_dir(std::vector<std::filesystem::path>& out, const std::filesystem::path& dir) {
    if (dir.empty()) {
        return;
    }
    std::filesystem::path normalized = dir.lexically_normal();
    if (normalized.filename().empty() && normalized.has_parent_path()) {
        // Strip trailing separator unless it's a root path like "C:\" or "/".
        const auto parent = normalized.parent_path();
        if (parent != normalized && !parent.empty()) {
            normalized = parent;
        }
    }
    for (const auto& existing : out) {
        if (same_dir(existing, normalized)) {
            return;
        }
    }
    out.push_back(std::move(normalized));
}

std::string errno_message(int err, const char* fallback) {
    if (err == 0) {
        return fallback;
    }
    return std::generic_category().message(err);
}

bool write_file_text(const std::filesystem::path& file_path,
                     const std::string& text,
                     std::string& error_out) {
    errno = 0;
    std::ofstream ofs(file_path, std::ios::out);
    if (!ofs.is_open()) {
        const int err = errno;
        error_out = "cannot write " + path_to_utf8(file_path) + ": " +
                    errno_message(err, "open failed");
        return false;
    }
    if (!text.empty()) {
        ofs.write(text.data(), static_cast<std::streamsize>(text.size()));
    }
    ofs.flush();
    if (!ofs.good()) {
        const int err = errno;
        error_out = "cannot write " + path_to_utf8(file_path) + ": " +
                    errno_message(err, "write failed");
        return false;
    }
    return true;
}

std::filesystem::path to_absolute_path(const std::filesystem::path& p) {
    std::error_code ec;
    const std::filesystem::path abs = std::filesystem::absolute(p, ec);
    if (ec) {
        return p;
    }
    return abs.lexically_normal();
}

}  // namespace

Field best_serial(const SystemReport& report) {
    if (report.module.has_value()) {
        Field s = clean_serial_field(report.module->serial);
        if (s.ok()) {
            return s;
        }
    }
    {
        Field s = clean_serial_field(report.system.serial);
        if (s.ok()) {
            return s;
        }
    }
    for (const auto& bb : report.baseboards) {
        Field s = clean_serial_field(bb.serial);
        if (s.ok()) {
            return s;
        }
    }
    return Field::na("not available");
}

std::string build_filename(const SystemReport& report, const std::tm& local_time) {
    std::string host;
    if (report.header.hostname.ok()) {
        host = sanitize_filename_component(*report.header.hostname.value);
    }
    if (host.empty()) {
        host = "unknown";
    }

    std::string serial;
    const Field serial_field = best_serial(report);
    if (serial_field.ok()) {
        serial = sanitize_filename_component(*serial_field.value);
    }

    char ts_buf[32];
    if (std::strftime(ts_buf, sizeof(ts_buf), "%Y%m%d-%H%M%S", &local_time) == 0) {
        ts_buf[0] = '\0';
    }

    std::string out = "sysinfo_" + host;
    if (!serial.empty()) {
        out += "_" + serial;
    }
    out += "_";
    out += ts_buf;
    out += ".txt";
    return out;
}

std::vector<std::filesystem::path> default_save_dirs(const std::filesystem::path& exe_dir) {
    std::vector<std::filesystem::path> dirs;
    add_unique_dir(dirs, exe_dir);

    std::error_code ec;
    const std::filesystem::path cwd = std::filesystem::current_path(ec);
    if (!ec) {
        add_unique_dir(dirs, cwd);
    }

#ifdef _WIN32
    const DWORD needed = ::GetEnvironmentVariableW(L"USERPROFILE", nullptr, 0);
    if (needed > 1) {
        std::wstring buf(needed, L'\0');
        const DWORD len = ::GetEnvironmentVariableW(L"USERPROFILE", buf.data(), needed);
        if (len > 0 && len < needed) {
            buf.resize(len);
            add_unique_dir(dirs, std::filesystem::path(buf) / L"Documents");
        }
    }
#else
    if (const char* home = std::getenv("HOME"); home != nullptr && *home != '\0') {
        add_unique_dir(dirs, std::filesystem::path(home));
    }
#endif

    ec.clear();
    const std::filesystem::path tmp = std::filesystem::temp_directory_path(ec);
    if (!ec) {
        add_unique_dir(dirs, tmp);
    }

    return dirs;
}

SaveResult save_report(const std::string& text,
                       const std::optional<std::string>& target,
                       const std::vector<std::filesystem::path>& dirs,
                       const std::string& filename) {
    if (target.has_value()) {
        std::filesystem::path dest = path_from_utf8(*target);
        std::error_code ec;
        if (std::filesystem::is_directory(dest, ec) && !ec) {
            dest /= path_from_utf8(filename);
        }
        std::string err;
        if (write_file_text(dest, text, err)) {
            return SaveResult{true, to_absolute_path(dest), {}};
        }
        return SaveResult{false, {}, std::move(err)};
    }

    if (dirs.empty()) {
        return SaveResult{false, {}, "no save directories available"};
    }

    const std::filesystem::path fname = path_from_utf8(filename);
    std::string combined_errors;
    for (const auto& dir : dirs) {
        const std::filesystem::path dest = dir / fname;
        std::string err;
        if (write_file_text(dest, text, err)) {
            return SaveResult{true, to_absolute_path(dest), {}};
        }
        if (!combined_errors.empty()) {
            combined_errors += "; ";
        }
        combined_errors += err;
    }

    return SaveResult{false, {}, std::move(combined_errors)};
}

}  // namespace sysinfo
