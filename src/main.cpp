#include <ctime>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <io.h>
#include <stdio.h>
#include <windows.h>
#include <shellapi.h>

#include "util/win_utf8.h"
#else
#include <stdio.h>
#include <unistd.h>
#endif

#include "cli.h"
#include "collect/collect.h"
#include "collect/sources.h"
#include "output/save.h"
#include "render/text_report.h"
#include "ui/interactive.h"

namespace {

bool is_interactive_tty() {
#ifdef _WIN32
    return _isatty(_fileno(stdin)) != 0 && _isatty(_fileno(stdout)) != 0;
#else
    return isatty(STDIN_FILENO) != 0 && isatty(STDOUT_FILENO) != 0;
#endif
}

std::string path_to_utf8(const std::filesystem::path& p) {
#ifdef _WIN32
    return sysinfo::wide_to_utf8(p.wstring());
#else
    return p.string();
#endif
}

#ifdef _WIN32
struct ConsoleCpGuard {
    UINT orig_out_cp = ::GetConsoleOutputCP();
    UINT orig_in_cp = ::GetConsoleCP();

    ConsoleCpGuard() {
        ::SetConsoleOutputCP(CP_UTF8);
        ::SetConsoleCP(CP_UTF8);
    }

    ~ConsoleCpGuard() {
        if (orig_out_cp != 0) {
            ::SetConsoleOutputCP(orig_out_cp);
        }
        if (orig_in_cp != 0) {
            ::SetConsoleCP(orig_in_cp);
        }
    }

    ConsoleCpGuard(const ConsoleCpGuard&) = delete;
    ConsoleCpGuard& operator=(const ConsoleCpGuard&) = delete;
};
#endif

std::tm local_time_now() {
    const std::time_t now = std::time(nullptr);
    std::tm tm_val{};
#ifdef _WIN32
    localtime_s(&tm_val, &now);
#else
    localtime_r(&now, &tm_val);
#endif
    return tm_val;
}

int run_print() {
    sysinfo::CollectConfig cfg;
    cfg.exe_dir = sysinfo::executable_dir();
    const sysinfo::SystemReport report =
        sysinfo::collect_report(sysinfo::make_platform_sources(), cfg);
    std::cout << sysinfo::to_plain_text(sysinfo::render_report(report));
    return 0;
}

int run_save(const std::optional<std::string>& save_path) {
    sysinfo::CollectConfig cfg;
    cfg.exe_dir = sysinfo::executable_dir();
    const sysinfo::SystemReport report =
        sysinfo::collect_report(sysinfo::make_platform_sources(), cfg);
    const std::string text = sysinfo::to_plain_text(sysinfo::render_report(report));
    const std::string filename = sysinfo::build_filename(report, local_time_now());
    const auto dirs = sysinfo::default_save_dirs(cfg.exe_dir);
    const sysinfo::SaveResult res = sysinfo::save_report(text, save_path, dirs, filename);
    if (!res.ok) {
        std::cerr << "Error: " << res.error << '\n';
        return 1;
    }
    std::cout << "Saved: " << path_to_utf8(res.path) << '\n';
    return 0;
}

std::vector<std::string> collect_args(int argc, char* argv[]) {
    std::vector<std::string> args;
#ifdef _WIN32
    int wargc = 0;
    if (LPWSTR* wargv = ::CommandLineToArgvW(::GetCommandLineW(), &wargc); wargv != nullptr) {
        if (wargc > 1) {
            args.reserve(static_cast<std::size_t>(wargc - 1));
            for (int i = 1; i < wargc; ++i) {
                args.push_back(sysinfo::wide_to_utf8(wargv[i]));
            }
        }
        ::LocalFree(wargv);
        return args;
    }
#endif
    args.reserve(argc > 1 ? static_cast<std::size_t>(argc - 1) : 0);
    for (int i = 1; i < argc; ++i) {
        args.emplace_back(argv[i]);
    }
    return args;
}

}  // namespace

int main(int argc, char* argv[]) {
#ifdef _WIN32
    ConsoleCpGuard console_cp_guard;
#endif

    const std::vector<std::string> args = collect_args(argc, argv);

    const sysinfo::ParseResult parsed = sysinfo::parse_args(args);
    if (!parsed.options) {
        std::cerr << "Error: " << parsed.error << "\n\n" << sysinfo::help_text();
        return 2;
    }

    switch (parsed.options->mode) {
        case sysinfo::Mode::Help:
            std::cout << sysinfo::help_text();
            return 0;
        case sysinfo::Mode::Version:
            std::cout << sysinfo::version_line() << '\n';
            return 0;
        case sysinfo::Mode::Interactive:
            if (is_interactive_tty()) {
                sysinfo::CollectConfig cfg;
                cfg.exe_dir = sysinfo::executable_dir();
                return sysinfo::ui::run_interactive(sysinfo::make_platform_sources(), cfg);
            }
            return run_print();
        case sysinfo::Mode::Print:
            return run_print();
        case sysinfo::Mode::Save:
            return run_save(parsed.options->save_path);
    }
    return 0;
}
