#include "aqua/hwmon.hpp"

#include <algorithm>
#include <charconv>
#include <fstream>
#include <regex>
#include <string_view>
#include <vector>

namespace aqua {
namespace {

struct Candidate {
    CpuTemperature temperature;
    int preference{};
};

std::optional<std::string> read_text(const std::filesystem::path& path) {
    std::ifstream input(path);
    std::string value;
    if (!input || !std::getline(input, value)) {
        return std::nullopt;
    }
    while (!value.empty() && (value.back() == '\r' || value.back() == '\n' || value.back() == ' ' || value.back() == '\t')) {
        value.pop_back();
    }
    return value;
}

std::optional<std::int64_t> parse_millidegrees(std::string_view value) {
    std::int64_t parsed{};
    const char* const first = value.data();
    const char* const last = value.data() + value.size();
    const auto [end, error] = std::from_chars(first, last, parsed);
    if (error != std::errc{} || end != last) {
        return std::nullopt;
    }
    return parsed;
}

int label_preference(std::string_view label) {
    if (label == "Tdie") {
        return 0;
    }
    if (label == "Tctl") {
        return 1;
    }
    return 2;
}

}  // namespace

double CpuTemperature::celsius() const noexcept {
    return static_cast<double>(millidegrees_celsius) / 1000.0;
}

std::optional<CpuTemperature> discover_cpu_temperature(const std::filesystem::path& hwmon_class) {
    std::error_code error;
    if (!std::filesystem::is_directory(hwmon_class, error)) {
        return std::nullopt;
    }

    std::vector<std::filesystem::path> hwmons;
    for (std::filesystem::directory_iterator iterator(hwmon_class, error), end;
         !error && iterator != end;
         iterator.increment(error)) {
        if (iterator->is_directory(error)) {
            hwmons.push_back(iterator->path());
        }
        error.clear();
    }
    std::sort(hwmons.begin(), hwmons.end());

    const std::regex input_pattern(R"(^temp([0-9]+)_input$)");
    std::vector<Candidate> candidates;

    for (const auto& hwmon : hwmons) {
        const auto driver_name = read_text(hwmon / "name");
        if (!driver_name || *driver_name != "k10temp") {
            continue;
        }

        std::vector<std::filesystem::path> inputs;
        for (std::filesystem::directory_iterator iterator(hwmon, error), end;
             !error && iterator != end;
             iterator.increment(error)) {
            if (std::regex_match(iterator->path().filename().string(), input_pattern)) {
                inputs.push_back(iterator->path());
            }
        }
        error.clear();
        std::sort(inputs.begin(), inputs.end());

        for (const auto& input_path : inputs) {
            const auto raw_value = read_text(input_path);
            if (!raw_value) {
                continue;
            }
            const auto millidegrees = parse_millidegrees(*raw_value);
            if (!millidegrees) {
                continue;
            }

            const std::string filename = input_path.filename().string();
            const std::string prefix = filename.substr(0, filename.size() - std::string("_input").size());
            const std::string label = read_text(hwmon / (prefix + "_label")).value_or("");
            candidates.push_back(Candidate{
                .temperature = CpuTemperature{
                    .input_path = input_path,
                    .label = label,
                    .millidegrees_celsius = *millidegrees,
                },
                .preference = label_preference(label),
            });
        }
    }

    if (candidates.empty()) {
        return std::nullopt;
    }

    const auto selected = std::min_element(candidates.begin(), candidates.end(), [](const Candidate& left, const Candidate& right) {
        if (left.preference != right.preference) {
            return left.preference < right.preference;
        }
        return left.temperature.input_path < right.temperature.input_path;
    });
    return selected->temperature;
}

}  // namespace aqua
