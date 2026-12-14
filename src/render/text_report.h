#pragma once

#include <optional>
#include <string>
#include <vector>

#include "model/report.h"

namespace sysinfo {

enum class LineKind { Title, Heading, Item, Field, Blank };

struct ReportLine {
    LineKind kind;
    std::string text;
};

std::vector<ReportLine> render_report(const SystemReport& report);
std::string to_plain_text(const std::vector<ReportLine>& lines);
std::string device_type_summary(const SystemReport& report);
bool is_carrier(const BaseboardInfo& bb, const std::optional<VendorModuleInfo>& mod);

}  // namespace sysinfo
