#pragma once

#include <charconv>
#include <chrono>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace aqua::monitor_cli {

struct Options {
    std::optional<std::filesystem::path> device;
    std::optional<std::filesystem::path> output;
    std::optional<std::chrono::seconds> duration;
    bool help{};
};

inline Options parse_options(int argc, char** argv) {
    Options options;
    for (int index = 1; index < argc; ++index) {
        const std::string_view argument = argv[index];
        auto require_value = [&](std::string_view option) -> std::string_view {
            if (++index >= argc) {
                throw std::runtime_error(std::string(option) + " requires a value");
            }
            return argv[index];
        };

        if (argument == "--device") {
            options.device = require_value(argument);
        } else if (argument == "--output") {
            options.output = require_value(argument);
        } else if (argument == "--duration") {
            const std::string_view value = require_value(argument);
            long long seconds{};
            const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), seconds);
            if (error != std::errc{} || end != value.data() + value.size() || seconds <= 0) {
                throw std::runtime_error("--duration must be a positive integer number of seconds");
            }
            options.duration = std::chrono::seconds(seconds);
        } else if (argument == "--help" || argument == "-h") {
            options.help = true;
        } else {
            throw std::runtime_error("unknown option: " + std::string(argument));
        }
    }
    return options;
}

inline bool same_file(const std::filesystem::path& left, const std::filesystem::path& right) {
    std::error_code error;
    const bool equivalent = std::filesystem::equivalent(left, right, error);
    if (!error) {
        return equivalent;
    }
    return left == right;
}

}  // namespace aqua::monitor_cli
