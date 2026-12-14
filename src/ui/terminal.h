#pragma once

#include <memory>
#include <string_view>

#include "ui/viewer.h"

namespace sysinfo::ui {

class Terminal {
public:
    Terminal();
    ~Terminal();

    Terminal(const Terminal&) = delete;
    Terminal& operator=(const Terminal&) = delete;

    Size size() const;
    Key read_key(int timeout_ms);
    void write(std::string_view data);
    bool color() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace sysinfo::ui
