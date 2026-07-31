#pragma once

#include "aqua/protocol.hpp"

#include <chrono>
#include <filesystem>
#include <optional>

namespace aqua {

struct SensorRoots {
    std::filesystem::path hwmon{"/sys/class/hwmon"};
    std::filesystem::path proc_stat{"/proc/stat"};
    std::filesystem::path cpufreq{"/sys/devices/system/cpu/cpufreq"};
    std::filesystem::path proc_meminfo{"/proc/meminfo"};
};

struct LinuxSensorValues {
    std::optional<std::uint8_t> cpu_temperature;
    std::optional<std::uint8_t> cpu_usage;
    std::optional<std::uint16_t> cpu_frequency_mhz;
    std::optional<std::uint8_t> ram_usage;
};

// Reads only the CPU temperature used by the first daemon MVP. No other
// sensor source is touched.
[[nodiscard]] std::optional<std::uint8_t> collectCpuTemperature(
    const std::filesystem::path& hwmon_root = "/sys/class/hwmon");

[[nodiscard]] LinuxSensorValues collectLinuxSensors(
    const SensorRoots& roots = {},
    std::chrono::milliseconds cpu_sample_interval = std::chrono::milliseconds(100));

// Only available Linux fields are copied. Unsupported GPU/fan/VRAM fields stay zero.
[[nodiscard]] AquaMetrics metricsFromLinuxSensors(const LinuxSensorValues& sensors);

// Builds a frame input containing only the unit flag and CPU temperature value.
// All unsupported/unused fields remain explicitly zero.
[[nodiscard]] AquaMetrics cpuTemperatureMetrics(
    std::uint8_t temperature_value, bool fahrenheit = false);

}  // namespace aqua
