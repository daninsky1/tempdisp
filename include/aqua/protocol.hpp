#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace aqua {

inline constexpr std::size_t frame_size = 23;
inline constexpr std::uint8_t telemetry_command = 0x74;
inline constexpr std::uint8_t telemetry_xor_mask = 0x02;

struct AquaMetrics {
    bool fahrenheit{};
    std::uint8_t cpu_temperature{};
    std::uint16_t cpu_fan{};
    std::uint8_t cpu_usage{};
    std::uint16_t cpu_frequency_mhz{};
    std::uint8_t gpu_usage{};
    std::uint16_t gpu_frequency_mhz{};
    std::uint32_t vram_used_mb{};
    std::uint32_t vram_total_mb{};
    std::uint16_t gpu_fan{};
    std::uint8_t gpu_temperature{};
    std::uint8_t ram_usage{};

    friend bool operator==(const AquaMetrics&, const AquaMetrics&) = default;
};

using AquaFrame = std::array<std::uint8_t, frame_size>;

[[nodiscard]] AquaFrame makeLogicalFrame(const AquaMetrics& metrics);
[[nodiscard]] AquaFrame encodeFrame(const AquaMetrics& metrics);

// Throws std::invalid_argument for an incorrect size, command, or Fahrenheit flag.
[[nodiscard]] AquaMetrics decodeFrame(std::span<const std::uint8_t> transmitted);

}  // namespace aqua
