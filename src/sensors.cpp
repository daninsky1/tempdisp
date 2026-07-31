#include "aqua/sensors.hpp"

#include "aqua/hwmon.hpp"

#include <algorithm>
#include <charconv>
#include <fstream>
#include <limits>
#include <map>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace aqua {
namespace {

template <typename T>
std::optional<T> parse_unsigned(std::string_view text) {
    T value{};
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size()) {
        return std::nullopt;
    }
    return value;
}

std::optional<std::uint64_t> read_unsigned_file(const std::filesystem::path& path) {
    std::ifstream input(path);
    std::string value;
    if (!input || !(input >> value)) {
        return std::nullopt;
    }
    return parse_unsigned<std::uint64_t>(value);
}

struct CpuTicks {
    std::uint64_t idle{};
    std::uint64_t total{};
};

std::optional<CpuTicks> read_cpu_ticks(const std::filesystem::path& path) {
    std::ifstream input(path);
    std::string line;
    if (!input || !std::getline(input, line)) {
        return std::nullopt;
    }
    std::istringstream fields(line);
    std::string label;
    fields >> label;
    if (label != "cpu") {
        return std::nullopt;
    }

    std::vector<std::uint64_t> ticks;
    std::uint64_t value{};
    while (fields >> value) {
        ticks.push_back(value);
    }
    if (ticks.size() < 4U) {
        return std::nullopt;
    }
    std::uint64_t total{};
    for (const auto tick : ticks) {
        total += tick;
    }
    const std::uint64_t idle = ticks[3] + (ticks.size() > 4U ? ticks[4] : 0U);
    return CpuTicks{.idle = idle, .total = total};
}

std::optional<std::uint8_t> sample_cpu_usage(
    const std::filesystem::path& path,
    std::chrono::milliseconds interval) {
    const auto first = read_cpu_ticks(path);
    if (!first) {
        return std::nullopt;
    }
    if (interval > std::chrono::milliseconds::zero()) {
        std::this_thread::sleep_for(interval);
    }
    const auto second = read_cpu_ticks(path);
    if (!second || second->total <= first->total || second->idle < first->idle) {
        return std::nullopt;
    }
    const std::uint64_t total_delta = second->total - first->total;
    const std::uint64_t idle_delta = second->idle - first->idle;
    if (idle_delta > total_delta) {
        return std::nullopt;
    }
    const std::uint64_t busy_delta = total_delta - idle_delta;
    const std::uint64_t rounded = (busy_delta * 100U + total_delta / 2U) / total_delta;
    return static_cast<std::uint8_t>(std::min<std::uint64_t>(rounded, 100U));
}

std::optional<std::uint16_t> read_cpu_frequency(const std::filesystem::path& root) {
    std::error_code error;
    if (!std::filesystem::is_directory(root, error)) {
        return std::nullopt;
    }
    std::vector<std::uint64_t> values_khz;
    for (std::filesystem::directory_iterator iterator(root, error), end;
         !error && iterator != end;
         iterator.increment(error)) {
        const std::string name = iterator->path().filename().string();
        if (!std::string_view(name).starts_with("policy")) {
            continue;
        }
        if (const auto value = read_unsigned_file(iterator->path() / "scaling_cur_freq")) {
            values_khz.push_back(*value);
        }
    }
    if (values_khz.empty()) {
        return std::nullopt;
    }
    std::uint64_t sum{};
    for (const auto value : values_khz) {
        sum += value;
    }
    const std::uint64_t average_khz = sum / values_khz.size();
    const std::uint64_t rounded_mhz = (average_khz + 500U) / 1000U;
    return static_cast<std::uint16_t>(
        std::min<std::uint64_t>(rounded_mhz, std::numeric_limits<std::uint16_t>::max()));
}

std::optional<std::uint8_t> read_ram_usage(const std::filesystem::path& path) {
    std::ifstream input(path);
    if (!input) {
        return std::nullopt;
    }
    std::map<std::string, std::uint64_t> values;
    std::string line;
    while (std::getline(input, line)) {
        std::istringstream fields(line);
        std::string key;
        std::uint64_t value{};
        if (!(fields >> key >> value)) {
            continue;
        }
        if (!key.empty() && key.back() == ':') {
            key.pop_back();
        }
        values[key] = value;
    }
    const auto total = values.find("MemTotal");
    const auto available = values.find("MemAvailable");
    if (total == values.end() || available == values.end() || total->second == 0U ||
        available->second > total->second) {
        return std::nullopt;
    }
    const std::uint64_t used = total->second - available->second;
    const std::uint64_t rounded = (used * 100U + total->second / 2U) / total->second;
    return static_cast<std::uint8_t>(std::min<std::uint64_t>(rounded, 100U));
}

std::uint8_t temperature_to_u8(std::int64_t millidegrees) {
    const std::int64_t rounded = millidegrees >= 0
                                     ? (millidegrees + 500) / 1000
                                     : (millidegrees - 500) / 1000;
    return static_cast<std::uint8_t>(std::clamp<std::int64_t>(rounded, 0, 255));
}

}  // namespace

LinuxSensorValues collectLinuxSensors(
    const SensorRoots& roots,
    std::chrono::milliseconds cpu_sample_interval) {
    LinuxSensorValues result;
    if (const auto temperature = discover_cpu_temperature(roots.hwmon)) {
        result.cpu_temperature = temperature_to_u8(temperature->millidegrees_celsius);
    }
    result.cpu_usage = sample_cpu_usage(roots.proc_stat, cpu_sample_interval);
    result.cpu_frequency_mhz = read_cpu_frequency(roots.cpufreq);
    result.ram_usage = read_ram_usage(roots.proc_meminfo);
    return result;
}

std::optional<std::uint8_t> collectCpuTemperature(
    const std::filesystem::path& hwmon_root) {
    const auto temperature = discover_cpu_temperature(hwmon_root);
    if (!temperature) {
        return std::nullopt;
    }
    return temperature_to_u8(temperature->millidegrees_celsius);
}

AquaMetrics metricsFromLinuxSensors(const LinuxSensorValues& sensors) {
    AquaMetrics metrics;
    metrics.cpu_temperature = sensors.cpu_temperature.value_or(0U);
    metrics.cpu_usage = sensors.cpu_usage.value_or(0U);
    metrics.cpu_frequency_mhz = sensors.cpu_frequency_mhz.value_or(0U);
    metrics.ram_usage = sensors.ram_usage.value_or(0U);
    return metrics;
}

AquaMetrics cpuTemperatureMetrics(std::uint8_t temperature_value, bool fahrenheit) {
    AquaMetrics metrics;
    metrics.fahrenheit = fahrenheit;
    metrics.cpu_temperature = temperature_value;
    return metrics;
}

}  // namespace aqua
