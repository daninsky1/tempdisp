#include "aqua/settings.hpp"
#include "aqua/protocol.hpp"
#include "aqua/sensors.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <filesystem>
#include <fstream>
#include <string>

#include <unistd.h>

namespace {

class SettingsFixture {
public:
    SettingsFixture()
        : root_(std::filesystem::temp_directory_path() /
                ("tempdisp-settings-test-" + std::to_string(::getpid()) + "-" +
                 std::to_string(sequence_++))) {
        std::filesystem::create_directories(root_);
    }
    ~SettingsFixture() { std::filesystem::remove_all(root_); }

    [[nodiscard]] std::filesystem::path path() const { return root_ / "settings.ini"; }

    void write(const std::string& contents) const {
        std::ofstream output(path());
        output << contents;
    }

private:
    inline static unsigned int sequence_{};
    std::filesystem::path root_;
};

}  // namespace

TEST_CASE("missing settings use zero Celsius defaults") {
    SettingsFixture fixture;
    CHECK(aqua::loadTemperatureSettings(fixture.path()) == aqua::TemperatureSettings{});
}

TEST_CASE("settings round trip through an atomic INI file") {
    SettingsFixture fixture;
    const aqua::TemperatureSettings expected{
        .offset_celsius = -7,
        .display_unit = aqua::TemperatureUnit::fahrenheit,
    };
    aqua::saveTemperatureSettings(expected, fixture.path());
    CHECK(aqua::loadTemperatureSettings(fixture.path()) == expected);
    const auto owner_only =
        std::filesystem::perms::owner_read | std::filesystem::perms::owner_write;
    CHECK(std::filesystem::status(fixture.path()).permissions() == owner_only);
}

TEST_CASE("invalid settings are rejected instead of partially applied") {
    SettingsFixture fixture;
    fixture.write("[temperature]\noffset_celsius=21\ndisplay_unit=C\n");
    CHECK_THROWS_AS(aqua::loadTemperatureSettings(fixture.path()), std::invalid_argument);
    fixture.write("[temperature]\noffset_celsius=0\ndisplay_unit=kelvin\n");
    CHECK_THROWS_AS(aqua::loadTemperatureSettings(fixture.path()), std::invalid_argument);
}

TEST_CASE("temperature correction saturates to the protocol byte") {
    CHECK(aqua::applyTemperatureOffset(40, 5) == 45);
    CHECK(aqua::applyTemperatureOffset(3, -20) == 0);
    CHECK(aqua::applyTemperatureOffset(250, 20) == 255);
}

TEST_CASE("Celsius and Fahrenheit presentation conversions are stable") {
    using Catch::Matchers::WithinAbs;
    CHECK_THAT(aqua::celsiusToFahrenheit(0.0), WithinAbs(32.0, 0.0001));
    CHECK_THAT(aqua::celsiusToFahrenheit(100.0), WithinAbs(212.0, 0.0001));
    CHECK_THAT(aqua::celsiusDeltaToFahrenheit(20.0), WithinAbs(36.0, 0.0001));
    CHECK(aqua::temperatureForProtocol(31, aqua::TemperatureUnit::celsius) == 31);
    CHECK(aqua::temperatureForProtocol(31, aqua::TemperatureUnit::fahrenheit) == 88);
    CHECK(aqua::temperatureForProtocol(100, aqua::TemperatureUnit::fahrenheit) == 212);
    CHECK(aqua::temperatureForProtocol(255, aqua::TemperatureUnit::fahrenheit) == 255);
}

TEST_CASE("Fahrenheit fallback changes the unit flag and numeric temperature") {
    const aqua::TemperatureSettings celsius{
        .offset_celsius = 3,
        .display_unit = aqua::TemperatureUnit::celsius,
    };
    const auto corrected = aqua::applyTemperatureOffset(40, celsius.offset_celsius);
    const auto celsius_value =
        aqua::temperatureForProtocol(corrected, celsius.display_unit);
    const auto celsius_frame = aqua::encodeFrame(aqua::cpuTemperatureMetrics(
        celsius_value, celsius.display_unit == aqua::TemperatureUnit::fahrenheit));
    const aqua::TemperatureSettings fahrenheit{
        .offset_celsius = 3,
        .display_unit = aqua::TemperatureUnit::fahrenheit,
    };
    const auto fahrenheit_value =
        aqua::temperatureForProtocol(corrected, fahrenheit.display_unit);
    const auto fahrenheit_frame = aqua::encodeFrame(aqua::cpuTemperatureMetrics(
        fahrenheit_value, fahrenheit.display_unit == aqua::TemperatureUnit::fahrenheit));
    CHECK(corrected == 43);
    CHECK(celsius_value == 43);
    CHECK(fahrenheit_value == 109);
    CHECK(celsius_frame[1] == 0);
    CHECK(fahrenheit_frame[1] == 1);
    for (std::size_t offset = 0; offset < celsius_frame.size(); ++offset) {
        if (offset != 1U && offset != 2U) {
            CHECK(celsius_frame[offset] == fahrenheit_frame[offset]);
        }
    }
    CHECK(aqua::decodeFrame(celsius_frame).cpu_temperature == 43);
    CHECK(aqua::decodeFrame(fahrenheit_frame).cpu_temperature == 109);
}
