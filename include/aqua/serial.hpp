#pragma once

#include "aqua/diagnostics.hpp"
#include "aqua/protocol.hpp"

#include <cstddef>
#include <chrono>
#include <filesystem>
#include <vector>

namespace aqua {

inline constexpr unsigned int aqua_serial_baud = 1'000'000U;

[[nodiscard]] bool isValidatedAquaSerial(const SerialInterface& interface) noexcept;

[[nodiscard]] std::vector<SerialInterface> discoverValidatedAquaSerial(
    const std::filesystem::path& tty_class = "/sys/class/tty",
    const std::filesystem::path& dev_root = "/dev");

// Changes termios on an already-open, validated descriptor.
void configureAquaSerialFd(int fd);

struct SerialWriteResult {
    std::ptrdiff_t write_return{-1};
    int write_errno{};
    bool partial{};
    bool drain_attempted{};
    int drain_return{-1};
    int drain_errno{};
};

// Performs exactly one write(2) call. A partial write is reported and never
// completed by another call. The caller owns and closes fd.
[[nodiscard]] SerialWriteResult writeAquaFrameOnce(
    int fd,
    const AquaFrame& frame,
    std::chrono::milliseconds delay_after_configuration = std::chrono::milliseconds::zero());

// Writes one frame without changing an already-configured descriptor.
// Performs one write(2), never retries a partial write, then drains accepted bytes.
[[nodiscard]] SerialWriteResult writeAquaFrameConfiguredOnce(
    int fd, const AquaFrame& frame);

}  // namespace aqua
