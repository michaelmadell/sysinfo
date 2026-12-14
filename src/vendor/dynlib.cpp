#include "vendor/dynlib.h"

#include <utility>

#ifdef _WIN32
#include <windows.h>

#include "util/win_utf8.h"
#else
#include <dlfcn.h>
#endif

namespace sysinfo {

DynLib::DynLib(void* handle, std::filesystem::path p)
    : handle_(handle), path_(std::move(p)) {}

DynLib::~DynLib() {
    close();
}

DynLib::DynLib(DynLib&& other) noexcept
    : handle_(other.handle_), path_(std::move(other.path_)) {
    other.handle_ = nullptr;
}

DynLib& DynLib::operator=(DynLib&& other) noexcept {
    if (this != &other) {
        close();
        handle_ = other.handle_;
        path_ = std::move(other.path_);
        other.handle_ = nullptr;
    }
    return *this;
}

void DynLib::close() noexcept {
    if (!handle_) {
        return;
    }
#ifdef _WIN32
    FreeLibrary(reinterpret_cast<HMODULE>(handle_));
#else
    dlclose(handle_);
#endif
    handle_ = nullptr;
}

std::optional<DynLib> DynLib::open(const std::filesystem::path& p, std::string& error) {
    error.clear();
#ifdef _WIN32
    HMODULE mod = nullptr;
    if (p.is_absolute()) {
        mod = LoadLibraryExW(
            p.c_str(),
            nullptr,
            LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    } else {
        mod = LoadLibraryW(p.c_str());
    }
    if (!mod) {
        const DWORD err = GetLastError();
        LPWSTR msg_buf = nullptr;
        const DWORD len = FormatMessageW(
            FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                FORMAT_MESSAGE_IGNORE_INSERTS,
            nullptr,
            err,
            0,
            reinterpret_cast<LPWSTR>(&msg_buf),
            0,
            nullptr);
        if (len > 0 && msg_buf != nullptr) {
            error = wide_to_utf8(std::wstring_view(msg_buf, len));
            LocalFree(msg_buf);
            while (!error.empty() &&
                   (error.back() == '\r' || error.back() == '\n' || error.back() == ' ')) {
                error.pop_back();
            }
        }
        if (error.empty()) {
            error = "LoadLibrary failed (error " + std::to_string(err) + ")";
        }
        return std::nullopt;
    }
    return DynLib(reinterpret_cast<void*>(mod), p);
#else
    void* handle = dlopen(p.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!handle) {
        const char* msg = dlerror();
        error = (msg != nullptr && *msg != '\0') ? std::string(msg) : std::string("dlopen failed");
        return std::nullopt;
    }
    return DynLib(handle, p);
#endif
}

void* DynLib::symbol(const char* name) const {
    if (!handle_ || !name) {
        return nullptr;
    }
#ifdef _WIN32
    return reinterpret_cast<void*>(GetProcAddress(reinterpret_cast<HMODULE>(handle_), name));
#else
    return dlsym(handle_, name);
#endif
}

std::vector<std::filesystem::path> library_candidates(
    const std::vector<std::string>& names,
    const std::filesystem::path& exe_dir) {
    std::vector<std::filesystem::path> out;
    out.reserve(names.size() * 2);
    if (!exe_dir.empty()) {
        for (const auto& name : names) {
            out.push_back(exe_dir / name);
        }
    }
    for (const auto& name : names) {
        out.emplace_back(name);
    }
    return out;
}

}  // namespace sysinfo
