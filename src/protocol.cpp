#include "aqua/protocol.hpp"

#include <stdexcept>
#include <string>

namespace aqua {
namespace {

void append_u16(AquaFrame& frame, std::size_t offset, std::uint16_t value) {
    frame[offset] = static_cast<std::uint8_t>(value >> 8U);
    frame[offset + 1U] = static_cast<std::uint8_t>(value & 0xffU);
}

void append_u32(AquaFrame& frame, std::size_t offset, std::uint32_t value) {
    frame[offset] = static_cast<std::uint8_t>(value >> 24U);
    frame[offset + 1U] = static_cast<std::uint8_t>((value >> 16U) & 0xffU);
    frame[offset + 2U] = static_cast<std::uint8_t>((value >> 8U) & 0xffU);
    frame[offset + 3U] = static_cast<std::uint8_t>(value & 0xffU);
}

std::uint16_t read_u16(std::span<const std::uint8_t> bytes, std::size_t offset) {
    return static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(bytes[offset]) << 8U) |
        static_cast<std::uint16_t>(bytes[offset + 1U]));
}

std::uint32_t read_u32(std::span<const std::uint8_t> bytes, std::size_t offset) {
    return (static_cast<std::uint32_t>(bytes[offset]) << 24U) |
           (static_cast<std::uint32_t>(bytes[offset + 1U]) << 16U) |
           (static_cast<std::uint32_t>(bytes[offset + 2U]) << 8U) |
           static_cast<std::uint32_t>(bytes[offset + 3U]);
}

}  // namespace

AquaFrame makeLogicalFrame(const AquaMetrics& metrics) {
    AquaFrame frame{};
    frame[0] = telemetry_command;
    frame[1] = metrics.fahrenheit ? 1U : 0U;
    frame[2] = metrics.cpu_temperature;
    append_u16(frame, 3, metrics.cpu_fan);
    frame[5] = metrics.cpu_usage;
    append_u16(frame, 6, metrics.cpu_frequency_mhz);
    frame[8] = metrics.gpu_usage;
    append_u16(frame, 9, metrics.gpu_frequency_mhz);
    append_u32(frame, 11, metrics.vram_used_mb);
    append_u32(frame, 15, metrics.vram_total_mb);
    append_u16(frame, 19, metrics.gpu_fan);
    frame[21] = metrics.gpu_temperature;
    frame[22] = metrics.ram_usage;
    return frame;
}

AquaFrame encodeFrame(const AquaMetrics& metrics) {
    AquaFrame frame = makeLogicalFrame(metrics);
    for (std::size_t offset = 2; offset < frame.size(); ++offset) {
        frame[offset] ^= telemetry_xor_mask;
    }
    return frame;
}

AquaMetrics decodeFrame(std::span<const std::uint8_t> transmitted) {
    if (transmitted.size() != frame_size) {
        throw std::invalid_argument(
            "Aqua telemetry frame must contain exactly 23 bytes; got " +
            std::to_string(transmitted.size()));
    }
    if (transmitted[0] != telemetry_command) {
        throw std::invalid_argument("Aqua telemetry frame has an invalid command byte");
    }
    if (transmitted[1] > 1U) {
        throw std::invalid_argument("Aqua telemetry frame has an invalid Fahrenheit flag");
    }

    AquaFrame logical{};
    for (std::size_t offset = 0; offset < logical.size(); ++offset) {
        logical[offset] = transmitted[offset];
        if (offset >= 2U) {
            logical[offset] ^= telemetry_xor_mask;
        }
    }

    return AquaMetrics{
        .fahrenheit = logical[1] != 0U,
        .cpu_temperature = logical[2],
        .cpu_fan = read_u16(logical, 3),
        .cpu_usage = logical[5],
        .cpu_frequency_mhz = read_u16(logical, 6),
        .gpu_usage = logical[8],
        .gpu_frequency_mhz = read_u16(logical, 9),
        .vram_used_mb = read_u32(logical, 11),
        .vram_total_mb = read_u32(logical, 15),
        .gpu_fan = read_u16(logical, 19),
        .gpu_temperature = logical[21],
        .ram_usage = logical[22],
    };
}

}  // namespace aqua
