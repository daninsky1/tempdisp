#include "aqua/diagnostics.hpp"

#include "aqua/device.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <optional>
#include <poll.h>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <unistd.h>

namespace aqua {
namespace {

std::optional<std::string> read_text(const std::filesystem::path& path) {
    std::ifstream input(path);
    std::string value;
    if (!input || !std::getline(input, value)) {
        return std::nullopt;
    }
    while (!value.empty() &&
           (value.back() == '\r' || value.back() == '\n' || value.back() == ' ' || value.back() == '\t')) {
        value.pop_back();
    }
    return value;
}

std::optional<unsigned int> parse_hex(const std::string& value) {
    unsigned int parsed{};
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), parsed, 16);
    if (error != std::errc{} || end != value.data() + value.size()) {
        return std::nullopt;
    }
    return parsed;
}

std::optional<std::filesystem::path> find_usb_ancestor(std::filesystem::path current) {
    std::error_code error;
    current = std::filesystem::canonical(current, error);
    if (error) {
        return std::nullopt;
    }

    while (current.has_parent_path() && current != current.root_path()) {
        const auto vendor = read_text(current / "idVendor");
        const auto product = read_text(current / "idProduct");
        if (vendor && product) {
            const auto parsed_vendor = parse_hex(*vendor);
            const auto parsed_product = parse_hex(*product);
            if (parsed_vendor && parsed_product && *parsed_vendor == aqua_vendor_id &&
                *parsed_product == aqua_product_id) {
                return current;
            }
            return std::nullopt;
        }
        current = current.parent_path();
    }
    return std::nullopt;
}

int read_interface_number(const std::filesystem::path& device_path) {
    const auto value = read_text(device_path / "bInterfaceNumber");
    if (!value) {
        return -1;
    }
    const auto parsed = parse_hex(*value);
    return parsed ? static_cast<int>(*parsed) : -1;
}

std::string read_driver(const std::filesystem::path& device_path) {
    std::error_code error;
    const auto target = std::filesystem::canonical(device_path / "driver", error);
    return error ? std::string{} : target.filename().string();
}

}  // namespace

std::vector<SerialInterface> enumerate_aqua_serial_interfaces(
    const std::filesystem::path& tty_class,
    const std::filesystem::path& dev_root) {
    std::vector<SerialInterface> interfaces;
    std::error_code error;
    if (!std::filesystem::is_directory(tty_class, error)) {
        return interfaces;
    }

    for (std::filesystem::directory_iterator iterator(tty_class, error), end;
         !error && iterator != end;
         iterator.increment(error)) {
        const std::string name = iterator->path().filename().string();
        if (!std::string_view(name).starts_with("ttyACM")) {
            continue;
        }

        const auto device_path = std::filesystem::canonical(iterator->path() / "device", error);
        if (error) {
            error.clear();
            continue;
        }
        const auto usb_device = find_usb_ancestor(device_path);
        if (!usb_device) {
            continue;
        }

        interfaces.push_back(SerialInterface{
            .path = dev_root / name,
            .sysfs_path = device_path,
            .serial_number = read_text(*usb_device / "serial").value_or(""),
            .driver = read_driver(device_path),
            .interface_number = read_interface_number(device_path),
        });
    }

    std::sort(interfaces.begin(), interfaces.end(), [](const auto& left, const auto& right) {
        return left.path < right.path;
    });
    return interfaces;
}

std::string format_timestamp_utc(std::chrono::system_clock::time_point timestamp) {
    const auto seconds = std::chrono::time_point_cast<std::chrono::seconds>(timestamp);
    const auto micros = std::chrono::duration_cast<std::chrono::microseconds>(timestamp - seconds).count();
    const std::time_t value = std::chrono::system_clock::to_time_t(seconds);
    std::tm utc{};
    gmtime_r(&value, &utc);

    std::array<char, 32> date{};
    std::strftime(date.data(), date.size(), "%Y-%m-%dT%H:%M:%S", &utc);

    std::ostringstream output;
    output << date.data() << '.' << std::setw(6) << std::setfill('0') << micros << 'Z';
    return output.str();
}

std::string format_hex(std::span<const std::uint8_t> bytes) {
    std::ostringstream output;
    output << std::hex << std::setfill('0');
    for (std::size_t index = 0; index < bytes.size(); ++index) {
        if (index != 0U) {
            output << ' ';
        }
        output << std::setw(2) << static_cast<unsigned int>(bytes[index]);
    }
    return output.str();
}

std::string format_packet_record(
    std::chrono::system_clock::time_point timestamp,
    std::string_view source,
    std::span<const std::uint8_t> bytes) {
    std::ostringstream output;
    output << "ts=" << format_timestamp_utc(timestamp) << " direction=IN source=" << source
           << " length=" << bytes.size() << " hex=" << format_hex(bytes);
    return output.str();
}

CaptureSummary monitor_read_only_fd(
    int fd,
    std::ostream& output,
    std::string_view source,
    std::optional<std::chrono::milliseconds> duration,
    const std::function<bool()>& should_stop) {
    const auto started = std::chrono::steady_clock::now();
    CaptureSummary summary;
    std::array<std::uint8_t, 4096> buffer{};

    while (true) {
        if (should_stop && should_stop()) {
            summary.termination = CaptureTermination::stop_requested;
            break;
        }

        int timeout_ms = 1000;
        if (duration) {
            const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
                started + *duration - std::chrono::steady_clock::now());
            if (remaining <= std::chrono::milliseconds::zero()) {
                summary.termination = CaptureTermination::timeout;
                break;
            }
            timeout_ms = static_cast<int>(std::min(remaining, std::chrono::milliseconds(1000)).count());
        }

        pollfd state{.fd = fd, .events = POLLIN, .revents = 0};
        const int poll_result = ::poll(&state, 1, timeout_ms);
        if (poll_result < 0) {
            if (errno == EINTR) {
                continue;
            }
            throw std::system_error(errno, std::generic_category(), "poll");
        }
        if ((state.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0) {
            throw std::runtime_error("input device disconnected or became unavailable");
        }
        if ((state.revents & POLLIN) == 0) {
            continue;
        }

        const ssize_t count = ::read(fd, buffer.data(), buffer.size());
        if (count < 0) {
            if (errno == EAGAIN || errno == EINTR) {
                continue;
            }
            throw std::system_error(errno, std::generic_category(), "read");
        }
        if (count == 0) {
            continue;
        }

        const auto timestamp = std::chrono::system_clock::now();
        const auto bytes = std::span(buffer).first(static_cast<std::size_t>(count));
        output << format_packet_record(timestamp, source, bytes) << '\n';
        output.flush();
        ++summary.report_count;
        summary.total_bytes += static_cast<std::size_t>(count);
        if (!summary.first_timestamp) {
            summary.first_timestamp = timestamp;
        }
        summary.last_timestamp = timestamp;
    }

    summary.actual_duration = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - started);
    return summary;
}

std::string format_capture_summary(const CaptureSummary& summary) {
    const auto termination = summary.termination == CaptureTermination::timeout ? "timeout" : "stop-requested";
    std::ostringstream output;
    output << "# summary status=valid termination=" << termination
           << " duration_ms=" << summary.actual_duration.count()
           << " reports=" << summary.report_count
           << " bytes=" << summary.total_bytes
           << " first=" << (summary.first_timestamp ? format_timestamp_utc(*summary.first_timestamp) : "none")
           << " last=" << (summary.last_timestamp ? format_timestamp_utc(*summary.last_timestamp) : "none")
           << " message=\"" << (summary.report_count == 0U ? "0 reports received" : "reports received") << '"';
    return output.str();
}

std::string format_access_failure(const std::filesystem::path& device, int error_number) {
    std::ostringstream output;
    output << "capture_status=access-failure device=" << device
           << " errno=" << error_number << " error=\"" << std::strerror(error_number) << '"';
    return output.str();
}

std::ofstream open_capture_log(const std::filesystem::path& path) {
    if (path.empty()) {
        throw std::runtime_error("capture log path is empty");
    }

    std::error_code error;
    const auto status = std::filesystem::symlink_status(path, error);
    if (error && error != std::errc::no_such_file_or_directory) {
        throw std::system_error(error, "cannot inspect capture log path");
    }
    if (std::filesystem::is_symlink(status)) {
        throw std::runtime_error("capture log must not be a symbolic link: " + path.string());
    }
    if (std::filesystem::exists(status) && !std::filesystem::is_regular_file(status)) {
        throw std::runtime_error("capture log must be a regular file: " + path.string());
    }

    const auto parent = path.has_parent_path() ? path.parent_path() : std::filesystem::path(".");
    if (!std::filesystem::is_directory(parent, error) || error) {
        throw std::runtime_error("capture log parent is not a directory: " + parent.string());
    }

    std::ofstream output(path, std::ios::app);
    if (!output) {
        throw std::runtime_error("cannot open capture log: " + path.string());
    }
    if (!std::filesystem::is_regular_file(path, error) || error) {
        throw std::runtime_error("capture log did not resolve to a regular file: " + path.string());
    }
    return output;
}

}  // namespace aqua
