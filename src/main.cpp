#include <iostream>
#include <string>
#include <vector>

#include "cli.h"

int main(int argc, char* argv[]) {
    std::vector<std::string> args;
    args.reserve(argc > 1 ? static_cast<std::size_t>(argc - 1) : 0);
    for (int i = 1; i < argc; ++i) {
        args.emplace_back(argv[i]);
    }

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
        case sysinfo::Mode::Print:
        case sysinfo::Mode::Save:
            std::cout << "not implemented yet\n";
            return 0;
    }
    return 0;
}
