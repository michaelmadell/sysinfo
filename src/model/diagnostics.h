#pragma once

#include <mutex>
#include <string>
#include <vector>

#include "model/report.h"

namespace sysinfo {

class Diagnostics {
public:
    void add(std::string source, std::string status);
    std::vector<DiagEntry> entries() const;

private:
    mutable std::mutex m_;
    std::vector<DiagEntry> e_;
};

}  // namespace sysinfo
