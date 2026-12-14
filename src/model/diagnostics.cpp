#include "model/diagnostics.h"

#include <utility>

namespace sysinfo {

void Diagnostics::add(std::string source, std::string status) {
    std::lock_guard<std::mutex> lock(m_);
    e_.push_back(DiagEntry{std::move(source), std::move(status)});
}

std::vector<DiagEntry> Diagnostics::entries() const {
    std::lock_guard<std::mutex> lock(m_);
    return e_;
}

}  // namespace sysinfo
