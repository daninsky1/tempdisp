#pragma once

#include <cstdint>
#include <filesystem>

namespace aqua {

enum class TemperatureUnit {
    celsius,
    fahrenheit,
};

struct TemperatureSettings {
    int offset_celsius{};
    TemperatureUnit display_unit{TemperatureUnit::celsius};

    friend bool operator==(const TemperatureSettings&, const TemperatureSettings&) = default;
};

inline constexpr int minimum_temperature_offset_celsius = -20;
inline constexpr int maximum_temperature_offset_celsius = 20;

[[nodiscard]] std::filesystem::path defaultSettingsPath();
[[nodiscard]] TemperatureSettings loadTemperatureSettings(
    const std::filesystem::path& path = defaultSettingsPath());
void saveTemperatureSettings(
    const TemperatureSettings& settings,
    const std::filesystem::path& path = defaultSettingsPath());

[[nodiscard]] std::uint8_t applyTemperatureOffset(
    std::uint8_t temperature_celsius, int offset_celsius);
[[nodiscard]] std::uint8_t temperatureForProtocol(
    std::uint8_t corrected_temperature_celsius, TemperatureUnit unit);
[[nodiscard]] double celsiusToFahrenheit(double temperature_celsius) noexcept;
[[nodiscard]] double celsiusDeltaToFahrenheit(double delta_celsius) noexcept;

}  // namespace aqua
