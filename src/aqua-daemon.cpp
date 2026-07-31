#include "aqua/diagnostics.hpp"
#include "aqua/protocol.hpp"
#include "aqua/sensors.hpp"
#include "aqua/serial.hpp"
#include "aqua/settings.hpp"

#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>

#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>

namespace {

constexpr auto initial_delay = std::chrono::seconds(6);
constexpr auto update_interval = std::chrono::seconds(1);
volatile std::sig_atomic_t stop_requested = 0;

extern "C" void request_stop(int) {
    stop_requested = 1;
}

class FileDescriptor {
public:
    explicit FileDescriptor(int value) noexcept : value_(value) {}
    ~FileDescriptor() {
        if (value_ >= 0) {
            ::close(value_);
        }
    }
    FileDescriptor(const FileDescriptor&) = delete;
    FileDescriptor& operator=(const FileDescriptor&) = delete;
    [[nodiscard]] int get() const noexcept { return value_; }

private:
    int value_;
};

void log(std::string_view level, std::string_view message) {
    std::cout << aqua::format_timestamp_utc(std::chrono::system_clock::now())
              << " level=" << level << " " << message << '\n' << std::flush;
}

bool wait_interruptibly(std::chrono::steady_clock::time_point deadline) {
    constexpr auto slice = std::chrono::milliseconds(100);
    while (stop_requested == 0) {
        const auto now = std::chrono::steady_clock::now();
        if (now >= deadline) {
            return true;
        }
        std::this_thread::sleep_for(std::min(slice,
            std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now)));
    }
    return false;
}

void validate_direct_character_node(const std::filesystem::path& path) {
    struct stat status {};
    if (::lstat(path.c_str(), &status) != 0) {
        throw std::system_error(errno, std::generic_category(), "lstat validated Aqua tty");
    }
    if (S_ISLNK(status.st_mode) || !S_ISCHR(status.st_mode)) {
        throw std::runtime_error("validated Aqua tty must be a direct character device");
    }
}

int run(bool verbose) {
    if (::geteuid() == 0) {
        throw std::runtime_error("aqua-daemon refuses to run as root");
    }

    aqua::TemperatureSettings settings;
    std::optional<std::string> last_settings_error;
    bool log_next_frame = true;
    const auto settings_path = aqua::defaultSettingsPath();
    const auto refresh_settings = [&]() {
        try {
            const auto loaded = aqua::loadTemperatureSettings(settings_path);
            if (loaded != settings || last_settings_error) {
                settings = loaded;
                log_next_frame = true;
                log("info", "settings-loaded path=" + settings_path.string() +
                                " offset-celsius=" +
                                std::to_string(settings.offset_celsius) +
                                " display-unit=" +
                                (settings.display_unit == aqua::TemperatureUnit::celsius
                                     ? "C"
                                     : "F"));
            }
            last_settings_error.reset();
        } catch (const std::exception& error) {
            const std::string message = error.what();
            if (!last_settings_error || *last_settings_error != message) {
                log("warning", "settings-invalid path=" + settings_path.string() +
                                   " error=\"" + message +
                                   "\"; keeping last valid settings");
                last_settings_error = message;
            }
        }
    };
    refresh_settings();

    const auto first_temperature = aqua::collectCpuTemperature();
    if (!first_temperature) {
        throw std::runtime_error("k10temp CPU temperature is unavailable");
    }

    const auto interfaces = aqua::discoverValidatedAquaSerial();
    if (interfaces.empty()) {
        throw std::runtime_error("no validated Aqua 120X CDC interface found");
    }
    if (interfaces.size() != 1U) {
        throw std::runtime_error("multiple validated Aqua 120X CDC interfaces found");
    }
    const auto& interface = interfaces.front();
    validate_direct_character_node(interface.path);

    log("info", "starting device=" + interface.path.string() +
                    " sysfs=" + interface.sysfs_path.string() +
                    " vid=1a86 pid=484a interface=00 driver=cdc_acm");
    log("info", "serial=1000000-8N1 flow-control=none initial-delay=6s interval=1s");

    const int raw_fd = ::open(interface.path.c_str(),
                              O_WRONLY | O_NOCTTY | O_CLOEXEC | O_NOFOLLOW);
    if (raw_fd < 0) {
        throw std::system_error(errno, std::generic_category(), "open validated Aqua tty");
    }
    FileDescriptor fd(raw_fd);
    if (::ioctl(fd.get(), TIOCEXCL) != 0) {
        throw std::system_error(errno, std::generic_category(), "TIOCEXCL validated Aqua tty");
    }
    aqua::configureAquaSerialFd(fd.get());

    const auto ready_at = std::chrono::steady_clock::now() + initial_delay;
    if (!wait_interruptibly(ready_at)) {
        log("info", "stop requested during initial delay; closing without writing");
        return 0;
    }

    std::size_t frames_sent = 0;
    auto next_update = std::chrono::steady_clock::now();
    while (stop_requested == 0) {
        refresh_settings();
        const auto temperature = aqua::collectCpuTemperature();
        if (!temperature) {
            log("warning", "k10temp unavailable; skipping this update");
        } else {
            const auto corrected_temperature_celsius =
                aqua::applyTemperatureOffset(*temperature, settings.offset_celsius);
            const bool fahrenheit =
                settings.display_unit == aqua::TemperatureUnit::fahrenheit;
            const auto transmitted_temperature = aqua::temperatureForProtocol(
                corrected_temperature_celsius, settings.display_unit);
            const auto frame = aqua::encodeFrame(aqua::cpuTemperatureMetrics(
                transmitted_temperature, fahrenheit));
            const auto result = aqua::writeAquaFrameConfiguredOnce(fd.get(), frame);
            if (result.write_return != static_cast<std::ptrdiff_t>(frame.size()) ||
                result.partial || result.drain_return != 0) {
                const int error_number = result.write_errno != 0
                                             ? result.write_errno
                                             : result.drain_errno;
                throw std::system_error(
                    error_number != 0 ? error_number : EIO,
                    std::generic_category(), "Aqua telemetry write");
            }
            ++frames_sent;
            if (verbose || frames_sent == 1U || log_next_frame) {
                log("info", "frame=" + std::to_string(frames_sent) +
                                " cpu-temperature-sensor-c=" + std::to_string(*temperature) +
                                " cpu-temperature-corrected-c=" +
                                std::to_string(corrected_temperature_celsius) +
                                " cpu-temperature-sent=" +
                                std::to_string(transmitted_temperature) +
                                " unit=" + (fahrenheit ? "F" : "C") +
                                " fahrenheit-flag=" + (fahrenheit ? "1" : "0") +
                                " bytes=23" +
                                (verbose ? " payload=" + aqua::format_hex(frame) : ""));
                log_next_frame = false;
            }
        }

        next_update += update_interval;
        if (next_update < std::chrono::steady_clock::now()) {
            next_update = std::chrono::steady_clock::now() + update_interval;
        }
        if (!wait_interruptibly(next_update)) {
            break;
        }
    }

    log("info", "stop requested; closing tty without shutdown frame frames-sent=" +
                    std::to_string(frames_sent));
    return 0;
}

void usage() {
    std::cout << "Usage: aqua-daemon [--verbose]\n"
                 "Runs in the foreground and is intended for systemd --user.\n";
}

}  // namespace

int main(int argc, char** argv) {
    bool verbose = false;
    for (int index = 1; index < argc; ++index) {
        const std::string_view argument(argv[index]);
        if (argument == "--help") {
            usage();
            return 0;
        }
        if (argument == "--verbose") {
            verbose = true;
            continue;
        }
        std::cerr << "aqua-daemon: unknown option: " << argument << '\n';
        return 2;
    }

    std::signal(SIGINT, request_stop);
    std::signal(SIGTERM, request_stop);
    try {
        return run(verbose);
    } catch (const std::exception& error) {
        std::cerr << aqua::format_timestamp_utc(std::chrono::system_clock::now())
                  << " level=error " << error.what() << '\n';
        return 1;
    }
}
