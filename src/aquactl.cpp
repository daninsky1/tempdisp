#include "aqua/diagnostics.hpp"
#include "aqua/protocol.hpp"
#include "aqua/sensors.hpp"
#include "aqua/serial.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cctype>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

struct MetricOptions {
    bool fahrenheit{};
    bool sensors{};
    std::optional<std::uint8_t> cpu_temperature;
    std::optional<std::uint16_t> cpu_fan;
    std::optional<std::uint8_t> cpu_usage;
    std::optional<std::uint16_t> cpu_frequency_mhz;
    std::optional<std::uint8_t> gpu_usage;
    std::optional<std::uint16_t> gpu_frequency_mhz;
    std::optional<std::uint32_t> vram_used_mb;
    std::optional<std::uint32_t> vram_total_mb;
    std::optional<std::uint16_t> gpu_fan;
    std::optional<std::uint8_t> gpu_temperature;
    std::optional<std::uint8_t> ram_usage;
};

template <typename T>
T parse_unsigned(std::string_view text, std::string_view option) {
    int base = 10;
    if (text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
        base = 16;
        text.remove_prefix(2);
    }
    if (text.empty()) {
        throw std::invalid_argument(std::string(option) + " has an empty value");
    }
    std::uint64_t value{};
    const auto [end, error] =
        std::from_chars(text.data(), text.data() + text.size(), value, base);
    if (error != std::errc{} || end != text.data() + text.size() ||
        value > static_cast<std::uint64_t>(std::numeric_limits<T>::max())) {
        throw std::invalid_argument(std::string(option) + " has an invalid or out-of-range value");
    }
    return static_cast<T>(value);
}

MetricOptions parse_metric_options(int argc, char** argv, int first) {
    MetricOptions options;
    for (int index = first; index < argc; ++index) {
        const std::string_view argument(argv[index]);
        if (argument == "--fahrenheit") {
            options.fahrenheit = true;
            continue;
        }
        if (argument == "--celsius") {
            options.fahrenheit = false;
            continue;
        }
        if (argument == "--sensors") {
            options.sensors = true;
            continue;
        }
        if (index + 1 >= argc) {
            throw std::invalid_argument(std::string(argument) + " requires a value");
        }
        const std::string_view value(argv[++index]);
        if (argument == "--cpu-temp") options.cpu_temperature = parse_unsigned<std::uint8_t>(value, argument);
        else if (argument == "--cpu-fan") options.cpu_fan = parse_unsigned<std::uint16_t>(value, argument);
        else if (argument == "--cpu-usage") options.cpu_usage = parse_unsigned<std::uint8_t>(value, argument);
        else if (argument == "--cpu-frequency") options.cpu_frequency_mhz = parse_unsigned<std::uint16_t>(value, argument);
        else if (argument == "--gpu-usage") options.gpu_usage = parse_unsigned<std::uint8_t>(value, argument);
        else if (argument == "--gpu-frequency") options.gpu_frequency_mhz = parse_unsigned<std::uint16_t>(value, argument);
        else if (argument == "--vram-used") options.vram_used_mb = parse_unsigned<std::uint32_t>(value, argument);
        else if (argument == "--vram-total") options.vram_total_mb = parse_unsigned<std::uint32_t>(value, argument);
        else if (argument == "--gpu-fan") options.gpu_fan = parse_unsigned<std::uint16_t>(value, argument);
        else if (argument == "--gpu-temp") options.gpu_temperature = parse_unsigned<std::uint8_t>(value, argument);
        else if (argument == "--ram-usage") options.ram_usage = parse_unsigned<std::uint8_t>(value, argument);
        else throw std::invalid_argument("unknown metric option: " + std::string(argument));
    }
    return options;
}

template <typename T>
void override_if(std::optional<T> value, T& target) {
    if (value) target = *value;
}

aqua::AquaMetrics build_metrics(const MetricOptions& options) {
    aqua::AquaMetrics metrics;
    if (options.sensors) {
        metrics = aqua::metricsFromLinuxSensors(aqua::collectLinuxSensors());
    }
    metrics.fahrenheit = options.fahrenheit;
    override_if(options.cpu_temperature, metrics.cpu_temperature);
    override_if(options.cpu_fan, metrics.cpu_fan);
    override_if(options.cpu_usage, metrics.cpu_usage);
    override_if(options.cpu_frequency_mhz, metrics.cpu_frequency_mhz);
    override_if(options.gpu_usage, metrics.gpu_usage);
    override_if(options.gpu_frequency_mhz, metrics.gpu_frequency_mhz);
    override_if(options.vram_used_mb, metrics.vram_used_mb);
    override_if(options.vram_total_mb, metrics.vram_total_mb);
    override_if(options.gpu_fan, metrics.gpu_fan);
    override_if(options.gpu_temperature, metrics.gpu_temperature);
    override_if(options.ram_usage, metrics.ram_usage);
    return metrics;
}

void print_metrics(const aqua::AquaMetrics& metrics) {
    std::cout << "fahrenheit=" << (metrics.fahrenheit ? "true" : "false") << '\n'
              << "cpu_temperature=" << static_cast<unsigned int>(metrics.cpu_temperature) << '\n'
              << "cpu_fan=" << metrics.cpu_fan << '\n'
              << "cpu_usage=" << static_cast<unsigned int>(metrics.cpu_usage) << '\n'
              << "cpu_frequency_mhz=" << metrics.cpu_frequency_mhz << '\n'
              << "gpu_usage=" << static_cast<unsigned int>(metrics.gpu_usage) << '\n'
              << "gpu_frequency_mhz=" << metrics.gpu_frequency_mhz << '\n'
              << "vram_used_mb=" << metrics.vram_used_mb << '\n'
              << "vram_total_mb=" << metrics.vram_total_mb << '\n'
              << "gpu_fan=" << metrics.gpu_fan << '\n'
              << "gpu_temperature=" << static_cast<unsigned int>(metrics.gpu_temperature) << '\n'
              << "ram_usage=" << static_cast<unsigned int>(metrics.ram_usage) << '\n';
}

std::vector<std::uint8_t> parse_hex(std::string_view input) {
    std::string compact;
    for (const char value : input) {
        const unsigned char character = static_cast<unsigned char>(value);
        if (std::isspace(character) != 0 || value == ':' || value == '-') continue;
        if (std::isxdigit(character) == 0) {
            throw std::invalid_argument("hex frame contains a non-hexadecimal character");
        }
        compact.push_back(value);
    }
    if (compact.size() % 2U != 0U) {
        throw std::invalid_argument("hex frame must contain complete byte pairs");
    }
    std::vector<std::uint8_t> bytes;
    bytes.reserve(compact.size() / 2U);
    for (std::size_t offset = 0; offset < compact.size(); offset += 2U) {
        unsigned int value{};
        const auto [end, error] = std::from_chars(
            compact.data() + offset, compact.data() + offset + 2U, value, 16);
        if (error != std::errc{} || end != compact.data() + offset + 2U) {
            throw std::invalid_argument("invalid hexadecimal byte");
        }
        bytes.push_back(static_cast<std::uint8_t>(value));
    }
    return bytes;
}

void usage() {
    std::cout <<
        "Usage:\n"
        "  aquactl encode [metric options]\n"
        "  aquactl decode '<23-byte hex frame>'\n"
        "  aquactl dry-run [--sensors] [metric options]\n"
        "  aquactl inspect-device\n"
        "  aquactl transmit-once --device /dev/ttyACM0 --confirm-real-device\n"
        "      [--initial-delay-seconds 6] [--post-write-hold-seconds 10]\n"
        "      [--test-fahrenheit-33]\n"
        "  aquactl transmit-sequence-test --device /dev/ttyACM0 --confirm-real-device\n"
        "  aquactl transmit [options]  # deliberately blocked\n\n"
        "Metric options: --celsius|--fahrenheit --cpu-temp N --cpu-fan N --cpu-usage N\n"
        "  --cpu-frequency N --gpu-usage N --gpu-frequency N --vram-used N\n"
        "  --vram-total N --gpu-fan N --gpu-temp N --ram-usage N\n";
}

class FileDescriptor {
public:
    explicit FileDescriptor(int value) : value_(value) {}
    ~FileDescriptor() {
        if (value_ >= 0) ::close(value_);
    }
    FileDescriptor(const FileDescriptor&) = delete;
    FileDescriptor& operator=(const FileDescriptor&) = delete;
    [[nodiscard]] int get() const noexcept { return value_; }
    int close_now() noexcept {
        const int value = value_;
        value_ = -1;
        return ::close(value);
    }

private:
    int value_;
};

struct TransmitOnceOptions {
    std::filesystem::path device;
    bool confirmed_flag{};
    std::chrono::seconds initial_delay{};
    std::chrono::seconds post_write_hold{};
    bool fahrenheit_33_test_vector{};
};

TransmitOnceOptions parse_transmit_once_options(int argc, char** argv) {
    TransmitOnceOptions options;
    for (int index = 2; index < argc; ++index) {
        const std::string_view argument(argv[index]);
        if (argument == "--confirm-real-device") {
            options.confirmed_flag = true;
        } else if (argument == "--device") {
            if (++index >= argc) throw std::invalid_argument("--device requires a value");
            options.device = argv[index];
        } else if (argument == "--initial-delay-seconds") {
            if (++index >= argc || std::string_view(argv[index]) != "6") {
                throw std::invalid_argument(
                    "the reviewed real-device delay must be exactly --initial-delay-seconds 6");
            }
            options.initial_delay = std::chrono::seconds(6);
        } else if (argument == "--post-write-hold-seconds") {
            if (++index >= argc || std::string_view(argv[index]) != "10") {
                throw std::invalid_argument(
                    "the reviewed real-device hold must be exactly --post-write-hold-seconds 10");
            }
            options.post_write_hold = std::chrono::seconds(10);
        } else if (argument == "--test-fahrenheit-33") {
            options.fahrenheit_33_test_vector = true;
        } else {
            throw std::invalid_argument("transmit-once rejects option: " + std::string(argument));
        }
    }
    if (!options.confirmed_flag) {
        throw std::invalid_argument("transmit-once requires literal --confirm-real-device");
    }
    if (options.device.empty()) {
        throw std::invalid_argument("transmit-once requires --device");
    }
    return options;
}

const aqua::SerialInterface& validate_real_serial(
    const std::filesystem::path& requested,
    const std::vector<aqua::SerialInterface>& interfaces) {
    const auto match = std::find_if(interfaces.begin(), interfaces.end(), [&](const auto& value) {
        return value.path == requested;
    });
    if (match == interfaces.end()) {
        throw std::invalid_argument(
            "requested tty is not the sysfs-validated Aqua 120X CDC interface");
    }
    struct stat status {};
    if (::lstat(requested.c_str(), &status) != 0) {
        throw std::system_error(errno, std::generic_category(), "lstat validated tty");
    }
    if (S_ISLNK(status.st_mode) != 0 || S_ISCHR(status.st_mode) == 0) {
        throw std::invalid_argument("validated tty must be a direct character device, not a symlink");
    }
    if (::access(requested.c_str(), W_OK) != 0) {
        throw std::system_error(errno, std::generic_category(),
                                "normal user cannot write validated Aqua tty");
    }
    return *match;
}

std::optional<int> process_using_device(const std::filesystem::path& device) {
    struct stat device_status {};
    if (::lstat(device.c_str(), &device_status) != 0) {
        throw std::system_error(errno, std::generic_category(), "lstat Aqua tty for usage scan");
    }
    std::error_code error;
    for (std::filesystem::directory_iterator process("/proc", error), end;
         !error && process != end;
         process.increment(error)) {
        const std::string name = process->path().filename().string();
        int pid{};
        const auto [parsed_end, parse_error] =
            std::from_chars(name.data(), name.data() + name.size(), pid);
        if (parse_error != std::errc{} || parsed_end != name.data() + name.size() ||
            pid == static_cast<int>(::getpid())) {
            continue;
        }
        std::error_code fd_error;
        for (std::filesystem::directory_iterator fd(process->path() / "fd", fd_error), fd_end;
             !fd_error && fd != fd_end;
             fd.increment(fd_error)) {
            struct stat open_status {};
            if (::stat(fd->path().c_str(), &open_status) == 0 && S_ISCHR(open_status.st_mode) != 0 &&
                open_status.st_rdev == device_status.st_rdev) {
                return pid;
            }
        }
    }
    return std::nullopt;
}

int transmit_once(int argc, char** argv) {
    if (::geteuid() == 0) {
        throw std::runtime_error("transmit-once refuses to run as root");
    }
    const auto options = parse_transmit_once_options(argc, argv);
    const auto interfaces = aqua::discoverValidatedAquaSerial();
    const auto& interface = validate_real_serial(options.device, interfaces);
    if (const auto pid = process_using_device(options.device)) {
        throw std::runtime_error("validated Aqua tty is already open by PID " +
                                 std::to_string(*pid));
    }

    aqua::AquaMetrics metrics;
    if (options.fahrenheit_33_test_vector) {
        metrics.fahrenheit = true;
        metrics.cpu_temperature = 33;
    } else {
        metrics = aqua::metricsFromLinuxSensors(aqua::collectLinuxSensors());
    }
    const auto logical = aqua::makeLogicalFrame(metrics);
    const auto transmitted = aqua::encodeFrame(metrics);
    const std::string capture_id =
        "first-frame-" + aqua::format_timestamp_utc(std::chrono::system_clock::now());

    std::cout << "device_validated=" << interface.path << '\n'
              << "sysfs_identity=" << interface.sysfs_path << '\n'
              << "vid=0x1a86 pid=0x484a interface=" << interface.interface_number
              << " driver=" << interface.driver << '\n'
              << "node_type=character-device symlink=no\n"
              << "termios_requested=1000000-baud,8N1,no-flow-control\n"
              << "initial_delay_ms="
              << std::chrono::duration_cast<std::chrono::milliseconds>(options.initial_delay).count()
              << '\n'
              << "post_write_hold_ms="
              << std::chrono::duration_cast<std::chrono::milliseconds>(options.post_write_hold).count()
              << '\n'
              << "test_vector="
              << (options.fahrenheit_33_test_vector ? "fahrenheit-1-cpu-33-celsius-input"
                                                    : "linux-sensors")
              << '\n'
              << "capture_id=" << capture_id << "\ninput_values:\n";
    print_metrics(metrics);
    std::cout << "logical_frame=" << aqua::format_hex(logical) << '\n'
              << "transmitted_frame=" << aqua::format_hex(transmitted) << '\n'
              << "size=" << transmitted.size() << '\n'
              << "Type SEND-ONE-FRAME to continue: " << std::flush;

    std::string confirmation;
    if (!std::getline(std::cin, confirmation) || confirmation != "SEND-ONE-FRAME") {
        std::cerr << "ABORTED: confirmation did not match; serial_opened=no bytes_written=0\n";
        return 5;
    }

    // Revalidate immediately before open to narrow the disconnect/rebind race.
    const auto current_interfaces = aqua::discoverValidatedAquaSerial();
    static_cast<void>(validate_real_serial(options.device, current_interfaces));
    if (const auto pid = process_using_device(options.device)) {
        throw std::runtime_error("validated Aqua tty became busy (PID " +
                                 std::to_string(*pid) + ")");
    }
    const auto opened_at = std::chrono::system_clock::now();
    const auto opened_steady = std::chrono::steady_clock::now();
    std::cout << "open_timestamp=" << aqua::format_timestamp_utc(opened_at) << '\n';

    const int raw_fd = ::open(options.device.c_str(), O_WRONLY | O_NOCTTY | O_CLOEXEC | O_NOFOLLOW);
    if (raw_fd < 0) {
        throw std::system_error(errno, std::generic_category(), "open validated Aqua tty");
    }
    FileDescriptor fd(raw_fd);
    struct stat opened_status {};
    if (::fstat(fd.get(), &opened_status) != 0 || S_ISCHR(opened_status.st_mode) == 0) {
        throw std::runtime_error("opened Aqua tty is not a character device");
    }

    const auto result = aqua::writeAquaFrameOnce(
        fd.get(), transmitted,
        std::chrono::duration_cast<std::chrono::milliseconds>(options.initial_delay));
    const auto write_completed_at = std::chrono::system_clock::now();
    std::cout << "write_completed_timestamp="
              << aqua::format_timestamp_utc(write_completed_at) << '\n'
              << "write_return=" << result.write_return << '\n'
              << "partial_write=" << (result.partial ? "yes" : "no") << '\n'
              << "post_write_hold_started="
              << ((result.write_return == static_cast<std::ptrdiff_t>(transmitted.size()) &&
                   !result.partial && result.drain_return == 0 &&
                   options.post_write_hold > std::chrono::seconds::zero())
                      ? "yes"
                      : "no")
              << '\n' << std::flush;
    if (result.write_return == static_cast<std::ptrdiff_t>(transmitted.size()) &&
        !result.partial && result.drain_return == 0 &&
        options.post_write_hold > std::chrono::seconds::zero()) {
        std::this_thread::sleep_for(options.post_write_hold);
    }
    const int close_return = fd.close_now();
    const int close_errno = close_return != 0 ? errno : 0;
    const auto closed_at = std::chrono::system_clock::now();
    const auto open_duration = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - opened_steady);

    std::cout << "write_errno=" << result.write_errno;
    if (result.write_errno != 0) std::cout << " (" << std::strerror(result.write_errno) << ')';
    std::cout << '\n'
              << "partial_write=" << (result.partial ? "yes" : "no") << '\n'
              << "total_bytes=" << (result.write_return > 0 ? result.write_return : 0) << '\n'
              << "drain_attempted=" << (result.drain_attempted ? "yes" : "no") << '\n'
              << "drain_return=" << result.drain_return << " drain_errno=" << result.drain_errno << '\n'
              << "close_timestamp=" << aqua::format_timestamp_utc(closed_at) << '\n'
              << "port_open_duration_us=" << open_duration.count() << '\n'
              << "close_return=" << close_return << " close_errno=" << close_errno << '\n'
              << "write_calls=1 automatic_retry=no\n";

    if (result.write_return != static_cast<std::ptrdiff_t>(transmitted.size()) ||
        result.partial || result.drain_return != 0 || close_return != 0) {
        return 6;
    }
    return 0;
}

int transmit_sequence_test(int argc, char** argv) {
    if (::geteuid() == 0) {
        throw std::runtime_error("transmit-sequence-test refuses to run as root");
    }
    std::filesystem::path device;
    bool confirmed_flag = false;
    for (int index = 2; index < argc; ++index) {
        const std::string_view argument(argv[index]);
        if (argument == "--confirm-real-device") {
            confirmed_flag = true;
        } else if (argument == "--device") {
            if (++index >= argc) throw std::invalid_argument("--device requires a value");
            device = argv[index];
        } else {
            throw std::invalid_argument("transmit-sequence-test rejects option: " +
                                        std::string(argument));
        }
    }
    if (!confirmed_flag || device.empty()) {
        throw std::invalid_argument(
            "transmit-sequence-test requires --device and literal --confirm-real-device");
    }

    const auto interfaces = aqua::discoverValidatedAquaSerial();
    const auto& interface = validate_real_serial(device, interfaces);
    if (const auto pid = process_using_device(device)) {
        throw std::runtime_error("validated Aqua tty is already open by PID " +
                                 std::to_string(*pid));
    }

    constexpr std::array<std::uint8_t, 5> temperatures{31, 32, 33, 34, 35};
    std::array<aqua::AquaFrame, temperatures.size()> frames{};
    std::cout << "device_validated=" << interface.path << '\n'
              << "sysfs_identity=" << interface.sysfs_path << '\n'
              << "vid=0x1a86 pid=0x484a interface=" << interface.interface_number
              << " driver=" << interface.driver << '\n'
              << "test=bounded-temperature-sequence fahrenheit=0\n"
              << "initial_delay_ms=6000 interval_ms=1000 post_write_hold_ms=4000\n"
              << "planned_write_calls=5 automatic_retry=no\n";
    for (std::size_t index = 0; index < temperatures.size(); ++index) {
        aqua::AquaMetrics metrics;
        metrics.fahrenheit = false;
        metrics.cpu_temperature = temperatures[index];
        frames[index] = aqua::encodeFrame(metrics);
        std::cout << "planned_frame_" << (index + 1U)
                  << "_cpu_temperature=" << static_cast<unsigned int>(temperatures[index])
                  << " hex=" << aqua::format_hex(frames[index]) << '\n';
    }
    std::cout << "Type SEND-FIVE-FRAMES to continue: " << std::flush;
    std::string confirmation;
    if (!std::getline(std::cin, confirmation) || confirmation != "SEND-FIVE-FRAMES") {
        std::cerr << "ABORTED: confirmation did not match; serial_opened=no bytes_written=0\n";
        return 5;
    }

    const auto current_interfaces = aqua::discoverValidatedAquaSerial();
    static_cast<void>(validate_real_serial(device, current_interfaces));
    if (const auto pid = process_using_device(device)) {
        throw std::runtime_error("validated Aqua tty became busy (PID " +
                                 std::to_string(*pid) + ")");
    }

    const auto opened_at = std::chrono::system_clock::now();
    const auto opened_steady = std::chrono::steady_clock::now();
    std::cout << "open_timestamp=" << aqua::format_timestamp_utc(opened_at) << '\n';
    const int raw_fd = ::open(device.c_str(), O_WRONLY | O_NOCTTY | O_CLOEXEC | O_NOFOLLOW);
    if (raw_fd < 0) {
        throw std::system_error(errno, std::generic_category(), "open validated Aqua tty");
    }
    FileDescriptor fd(raw_fd);
    aqua::configureAquaSerialFd(fd.get());
    std::this_thread::sleep_for(std::chrono::seconds(6));

    std::size_t completed_writes = 0;
    std::size_t total_bytes = 0;
    const auto cadence_start = std::chrono::steady_clock::now();
    bool failed = false;
    for (std::size_t index = 0; index < frames.size(); ++index) {
        const auto result = aqua::writeAquaFrameConfiguredOnce(fd.get(), frames[index]);
        const auto timestamp = std::chrono::system_clock::now();
        std::cout << "frame_" << (index + 1U)
                  << "_timestamp=" << aqua::format_timestamp_utc(timestamp)
                  << " cpu_temperature=" << static_cast<unsigned int>(temperatures[index])
                  << " write_return=" << result.write_return
                  << " partial=" << (result.partial ? "yes" : "no")
                  << " errno=" << result.write_errno
                  << " drain_return=" << result.drain_return << '\n' << std::flush;
        if (result.write_return != static_cast<std::ptrdiff_t>(aqua::frame_size) ||
            result.partial || result.drain_return != 0) {
            failed = true;
            break;
        }
        ++completed_writes;
        total_bytes += aqua::frame_size;
        if (index + 1U < frames.size()) {
            std::this_thread::sleep_until(cadence_start + std::chrono::seconds(index + 1U));
        }
    }
    if (!failed) {
        std::this_thread::sleep_for(std::chrono::seconds(4));
    }
    const int close_return = fd.close_now();
    const int close_errno = close_return != 0 ? errno : 0;
    const auto closed_at = std::chrono::system_clock::now();
    const auto duration = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - opened_steady);
    std::cout << "close_timestamp=" << aqua::format_timestamp_utc(closed_at) << '\n'
              << "port_open_duration_us=" << duration.count() << '\n'
              << "write_calls=" << completed_writes << '\n'
              << "total_bytes=" << total_bytes << '\n'
              << "automatic_retry=no\n"
              << "close_return=" << close_return << " close_errno=" << close_errno << '\n';
    return (!failed && completed_writes == frames.size() && close_return == 0) ? 0 : 6;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc < 2) {
            usage();
            return 2;
        }
        const std::string_view command(argv[1]);
        if (command == "--help" || command == "help") {
            usage();
            return 0;
        }
        if (command == "transmit") {
            std::cerr << "TRANSMISSION BLOCKED: this build never opens or writes to the real device.\n";
            return 4;
        }
        if (command == "transmit-once") {
            return transmit_once(argc, argv);
        }
        if (command == "transmit-sequence-test") {
            return transmit_sequence_test(argc, argv);
        }
        if (command == "inspect-device") {
            if (argc != 2) throw std::invalid_argument("inspect-device takes no device path");
            const auto interfaces = aqua::discoverValidatedAquaSerial();
            std::cout << "mode=inspection-only opened_device=no matches=" << interfaces.size() << '\n';
            for (const auto& interface : interfaces) {
                std::cout << "device=" << interface.path << " sysfs=" << interface.sysfs_path
                          << " vid=0x1a86 pid=0x484a interface=" << interface.interface_number
                          << " driver=" << interface.driver << " serial=" << interface.serial_number
                          << " validated=yes\n";
            }
            return interfaces.empty() ? 3 : 0;
        }
        if (command == "decode") {
            if (argc != 3) throw std::invalid_argument("decode requires exactly one quoted hex frame");
            print_metrics(aqua::decodeFrame(parse_hex(argv[2])));
            return 0;
        }
        if (command != "encode" && command != "dry-run") {
            throw std::invalid_argument("unknown command: " + std::string(command));
        }

        const auto options = parse_metric_options(argc, argv, 2);
        const auto metrics = build_metrics(options);
        const auto logical = aqua::makeLogicalFrame(metrics);
        const auto transmitted = aqua::encodeFrame(metrics);
        if (command == "encode") {
            std::cout << aqua::format_hex(transmitted) << '\n';
            return 0;
        }

        std::cout << "mode=dry-run serial_opened=no bytes_written=0\ninput_values:\n";
        print_metrics(metrics);
        std::cout << "logical_frame=" << aqua::format_hex(logical) << '\n'
                  << "transmitted_frame=" << aqua::format_hex(transmitted) << '\n'
                  << "size=" << transmitted.size() << "\nconfirmation_decode:\n";
        print_metrics(aqua::decodeFrame(transmitted));
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "aquactl: " << error.what() << '\n';
        return 1;
    }
}
