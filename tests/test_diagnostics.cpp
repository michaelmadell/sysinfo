#include <gtest/gtest.h>

#include <thread>
#include <vector>

#include "model/diagnostics.h"

namespace sysinfo {
namespace {

TEST(DiagnosticsTest, KeepsInsertionOrder) {
    Diagnostics d;
    d.add("SMBIOS", "ok");
    d.add("EAPI", "not found");
    auto e = d.entries();
    ASSERT_EQ(e.size(), 2u);
    EXPECT_EQ(e[0].source, "SMBIOS");
    EXPECT_EQ(e[0].status, "ok");
    EXPECT_EQ(e[1].source, "EAPI");
    EXPECT_EQ(e[1].status, "not found");
}

TEST(DiagnosticsTest, ThreadSafeConcurrentAdd) {
    Diagnostics d;
    constexpr int kThreads = 4;
    constexpr int kPerThread = 25;
    std::vector<std::thread> threads;
    for (int t = 0; t < kThreads; ++t) {
        threads.emplace_back([&d, t]() {
            for (int i = 0; i < kPerThread; ++i) {
                d.add("src" + std::to_string(t), "ok" + std::to_string(i));
            }
        });
    }
    for (auto& th : threads) {
        th.join();
    }
    EXPECT_EQ(d.entries().size(), static_cast<size_t>(kThreads * kPerThread));
}

}  // namespace
}  // namespace sysinfo
