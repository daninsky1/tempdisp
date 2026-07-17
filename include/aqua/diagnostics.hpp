#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <optional>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace aqua {

struct SerialInterface {
    std::filesystem::path path;
    std::filesystem::path sysfs_path;
    std::string serial_number;
    std::string driver;
    int interface_number{-1};
};

enum class CaptureTermination {
    timeout,
    stop_requested,
};

struct CaptureSummary {
    std::chrono::milliseconds actual_duration{};
    std::size_t report_count{};
    std::size_t total_bytes{};
    std::optional<std::chrono::system_clock::time_point> first_timestamp;
    std::optional<std::chrono::system_clock::time_point> last_timestamp;
    CaptureTermination termination{CaptureTermination::timeout};
};

// Discovers only ttyACM nodes whose USB ancestor is exactly 1a86:484a.
[[nodiscard]] std::vector<SerialInterface> enumerate_aqua_serial_interfaces(
    const std::filesystem::path& tty_class = "/sys/class/tty",
    const std::filesystem::path& dev_root = "/dev");

[[nodiscard]] std::string format_timestamp_utc(
    std::chrono::system_clock::time_point timestamp);

[[nodiscard]] std::string format_hex(std::span<const std::uint8_t> bytes);

[[nodiscard]] std::string format_packet_record(
    std::chrono::system_clock::time_point timestamp,
    std::string_view source,
    std::span<const std::uint8_t> bytes);

[[nodiscard]] CaptureSummary monitor_read_only_fd(
    int fd,
    std::ostream& output,
    std::string_view source,
    std::optional<std::chrono::milliseconds> duration,
    const std::function<bool()>& should_stop = {});

[[nodiscard]] std::string format_capture_summary(const CaptureSummary& summary);

[[nodiscard]] std::string format_access_failure(
    const std::filesystem::path& device,
    int error_number);

// Refuses symlinks and non-regular targets before opening an append-only log.
[[nodiscard]] std::ofstream open_capture_log(const std::filesystem::path& path);

}  // namespace aqua
