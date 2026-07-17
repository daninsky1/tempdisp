#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

namespace aqua {

struct CpuTemperature {
    std::filesystem::path input_path;
    std::string label;
    std::int64_t millidegrees_celsius{};

    [[nodiscard]] double celsius() const noexcept;
};

// Finds k10temp dynamically. Labeled Tdie is preferred, followed by Tctl,
// then a valid unlabeled k10temp input as a compatibility fallback.
[[nodiscard]] std::optional<CpuTemperature> discover_cpu_temperature(
    const std::filesystem::path& hwmon_class = "/sys/class/hwmon");

}  // namespace aqua
