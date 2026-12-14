#pragma once

#include <chrono>
#include <filesystem>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <thread>
#include <utility>

#include "collect/sources.h"
#include "model/report.h"

namespace sysinfo {

struct CollectConfig {
    std::chrono::milliseconds timeout{5000};
    std::filesystem::path exe_dir;
};

SystemReport collect_report(const PlatformSources& sources, const CollectConfig& config);

template <class T>
std::optional<T> run_with_timeout(std::chrono::milliseconds timeout, std::function<T()> fn) {
    if (!fn) {
        return std::nullopt;
    }
    auto promise = std::make_shared<std::promise<T>>();
    std::future<T> future = promise->get_future();
    std::thread([p = std::move(promise), f = std::move(fn)]() mutable {
        try {
            p->set_value(f());
        } catch (...) {
            try {
                p->set_exception(std::current_exception());
            } catch (...) {
            }
        }
    }).detach();

    if (future.wait_for(timeout) != std::future_status::ready) {
        return std::nullopt;
    }
    return future.get();
}

}  // namespace sysinfo
