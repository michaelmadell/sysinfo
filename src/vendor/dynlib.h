#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace sysinfo {

class DynLib {
public:
    DynLib() = default;
    ~DynLib();

    DynLib(const DynLib&) = delete;
    DynLib& operator=(const DynLib&) = delete;
    DynLib(DynLib&& other) noexcept;
    DynLib& operator=(DynLib&& other) noexcept;

    static std::optional<DynLib> open(const std::filesystem::path& p, std::string& error);

    void* symbol(const char* name) const;
    const std::filesystem::path& path() const { return path_; }

private:
    DynLib(void* handle, std::filesystem::path p);
    void close() noexcept;

    void* handle_ = nullptr;
    std::filesystem::path path_;
};

std::vector<std::filesystem::path> library_candidates(
    const std::vector<std::string>& names,
    const std::filesystem::path& exe_dir);

}  // namespace sysinfo
