#pragma once

#include "collect/collect.h"
#include "collect/sources.h"

namespace sysinfo::ui {

int run_interactive(const PlatformSources& sources, const CollectConfig& config);

}  // namespace sysinfo::ui
