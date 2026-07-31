#include "aqua/settings.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

#include <fcntl.h>
#include <unistd.h>

namespace aqua {
namespace {

std::string_view trim(std::string_view value) {
    constexpr std::string_view whitespace = " \t\r\n";
    const auto first = value.find_first_not_of(whitespace);
    if (first == std::string_view::npos) return {};
    const auto last = value.find_last_not_of(whitespace);
    return value.substr(first, last - first + 1U);
}

int parse_offset(std::string_view value) {
    int parsed{};
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), parsed);
    if (error != std::errc{} || end != value.data() + value.size() ||
        parsed < minimum_temperature_offset_celsius ||
        parsed > maximum_temperature_offset_celsius) {
        throw std::invalid_argument("offset_celsius must be an integer from -20 to 20");
    }
    return parsed;
}

TemperatureUnit parse_unit(std::string_view value) {
    if (value == "C") return TemperatureUnit::celsius;
    if (value == "F") return TemperatureUnit::fahrenheit;
    throw std::invalid_argument("display_unit must be C or F");
}

void validate(const TemperatureSettings& settings) {
    if (settings.offset_celsius < minimum_temperature_offset_celsius ||
        settings.offset_celsius > maximum_temperature_offset_celsius) {
        throw std::invalid_argument("offset_celsius must be an integer from -20 to 20");
    }
}

void write_all(int fd, std::string_view contents) {
    std::size_t written = 0;
    while (written < contents.size()) {
        const auto result = ::write(fd, contents.data() + written, contents.size() - written);
        if (result < 0) {
            if (errno == EINTR) continue;
            throw std::system_error(errno, std::generic_category(), "write TempDisp settings");
        }
        written += static_cast<std::size_t>(result);
    }
}

}  // namespace

std::filesystem::path defaultSettingsPath() {
    if (const char* config_home = std::getenv("XDG_CONFIG_HOME");
        config_home != nullptr && config_home[0] != '\0') {
        return std::filesystem::path(config_home) / "tempdisp" / "settings.ini";
    }
    if (const char* user_home = std::getenv("HOME");
        user_home != nullptr && user_home[0] != '\0') {
        return std::filesystem::path(user_home) / ".config" / "tempdisp" / "settings.ini";
    }
    throw std::runtime_error("HOME and XDG_CONFIG_HOME are both unavailable");
}

TemperatureSettings loadTemperatureSettings(const std::filesystem::path& path) {
    std::error_code exists_error;
    if (!std::filesystem::exists(path, exists_error)) {
        if (exists_error) {
            throw std::system_error(exists_error, "inspect TempDisp settings");
        }
        return {};
    }

    std::ifstream input(path);
    if (!input) {
        throw std::runtime_error("cannot open TempDisp settings: " + path.string());
    }

    TemperatureSettings settings;
    bool in_temperature_section = false;
    bool saw_offset = false;
    bool saw_unit = false;
    std::string line;
    std::size_t line_number = 0;
    while (std::getline(input, line)) {
        ++line_number;
        const auto value = trim(line);
        if (value.empty() || value.front() == '#' || value.front() == ';') continue;
        if (value.front() == '[' && value.back() == ']') {
            in_temperature_section = value == "[temperature]";
            continue;
        }
        if (!in_temperature_section) continue;

        const auto separator = value.find('=');
        if (separator == std::string_view::npos) {
            throw std::invalid_argument("invalid TempDisp settings line " +
                                        std::to_string(line_number));
        }
        const auto key = trim(value.substr(0, separator));
        const auto field = trim(value.substr(separator + 1U));
        if (key == "offset_celsius") {
            if (saw_offset) throw std::invalid_argument("duplicate offset_celsius setting");
            settings.offset_celsius = parse_offset(field);
            saw_offset = true;
        } else if (key == "display_unit") {
            if (saw_unit) throw std::invalid_argument("duplicate display_unit setting");
            settings.display_unit = parse_unit(field);
            saw_unit = true;
        }
    }
    if (!input.eof()) {
        throw std::runtime_error("failed while reading TempDisp settings: " + path.string());
    }
    return settings;
}

void saveTemperatureSettings(
    const TemperatureSettings& settings, const std::filesystem::path& path) {
    validate(settings);
    std::filesystem::create_directories(path.parent_path());

    const std::string contents =
        "[temperature]\n"
        "offset_celsius=" + std::to_string(settings.offset_celsius) + "\n"
        "display_unit=" +
        std::string(settings.display_unit == TemperatureUnit::celsius ? "C\n" : "F\n");
    const auto temporary = path.string() + ".tmp." + std::to_string(::getpid());
    int fd = ::open(temporary.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (fd < 0) {
        throw std::system_error(errno, std::generic_category(), "create TempDisp settings");
    }

    try {
        write_all(fd, contents);
        if (::fsync(fd) != 0) {
            throw std::system_error(errno, std::generic_category(), "sync TempDisp settings");
        }
        if (::close(fd) != 0) {
            throw std::system_error(errno, std::generic_category(), "close TempDisp settings");
        }
        fd = -1;
        if (::rename(temporary.c_str(), path.c_str()) != 0) {
            throw std::system_error(errno, std::generic_category(), "replace TempDisp settings");
        }
    } catch (...) {
        const int saved_errno = errno;
        if (fd >= 0) ::close(fd);
        ::unlink(temporary.c_str());
        errno = saved_errno;
        throw;
    }
}

std::uint8_t applyTemperatureOffset(std::uint8_t temperature_celsius, int offset_celsius) {
    const int adjusted = static_cast<int>(temperature_celsius) + offset_celsius;
    return static_cast<std::uint8_t>(std::clamp(adjusted, 0, 255));
}

std::uint8_t temperatureForProtocol(
    std::uint8_t corrected_temperature_celsius, TemperatureUnit unit) {
    if (unit == TemperatureUnit::celsius) return corrected_temperature_celsius;
    const long converted = std::lround(celsiusToFahrenheit(corrected_temperature_celsius));
    return static_cast<std::uint8_t>(std::clamp(converted, 0L, 255L));
}

double celsiusToFahrenheit(double temperature_celsius) noexcept {
    return temperature_celsius * 9.0 / 5.0 + 32.0;
}

double celsiusDeltaToFahrenheit(double delta_celsius) noexcept {
    return delta_celsius * 9.0 / 5.0;
}

}  // namespace aqua
