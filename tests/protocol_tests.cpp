#include "aqua/protocol.hpp"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstdint>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {

constexpr std::array<std::uint8_t, aqua::frame_size> case_a{
    0x74, 0x00, 0x08, 0x02, 0x02, 0x02, 0x02, 0x02,
    0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02,
    0x02, 0x02, 0x02, 0x02, 0x02, 0x16, 0x1c,
};
constexpr std::array<std::uint8_t, aqua::frame_size> case_b{
    0x74, 0x00, 0x09, 0x02, 0x02, 0x02, 0x02, 0x02,
    0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02,
    0x02, 0x02, 0x02, 0x02, 0x02, 0x14, 0x23,
};
constexpr std::array<std::uint8_t, aqua::frame_size> case_c{
    0x74, 0x01, 0x09, 0x02, 0x02, 0x02, 0x02, 0x02,
    0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02,
    0x02, 0x02, 0x02, 0x02, 0x02, 0x14, 0x23,
};

aqua::AquaMetrics primary(std::uint8_t cpu, std::uint8_t gpu, std::uint8_t ram, bool fahrenheit) {
    aqua::AquaMetrics metrics;
    metrics.fahrenheit = fahrenheit;
    metrics.cpu_temperature = cpu;
    metrics.gpu_temperature = gpu;
    metrics.ram_usage = ram;
    return metrics;
}

}  // namespace

TEST_CASE("recovered controlled vectors encode exactly") {
    CHECK(aqua::encodeFrame(primary(10, 20, 30, false)) == case_a);
    CHECK(aqua::encodeFrame(primary(11, 22, 33, false)) == case_b);
    CHECK(aqua::encodeFrame(primary(11, 22, 33, true)) == case_c);
}

TEST_CASE("captured Fahrenheit-flag CPU 33 vector is reproduced exactly") {
    aqua::AquaMetrics metrics;
    metrics.fahrenheit = true;
    metrics.cpu_temperature = 33;
    constexpr std::array<std::uint8_t, aqua::frame_size> expected{
        0x74, 0x01, 0x23, 0x02, 0x02, 0x02, 0x02, 0x02,
        0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02,
        0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02,
    };
    CHECK(aqua::encodeFrame(metrics) == expected);
}

TEST_CASE("maximum integers use explicit big endian layout") {
    aqua::AquaMetrics metrics{
        .fahrenheit = true,
        .cpu_temperature = 0xff,
        .cpu_fan = 0xffff,
        .cpu_usage = 0xff,
        .cpu_frequency_mhz = 0xffff,
        .gpu_usage = 0xff,
        .gpu_frequency_mhz = 0xffff,
        .vram_used_mb = 0xffffffffU,
        .vram_total_mb = 0x12345678U,
        .gpu_fan = 0xffff,
        .gpu_temperature = 0xff,
        .ram_usage = 0xff,
    };
    const auto logical = aqua::makeLogicalFrame(metrics);
    CHECK(logical[3] == 0xff);
    CHECK(logical[4] == 0xff);
    CHECK(logical[11] == 0xff);
    CHECK(logical[14] == 0xff);
    CHECK(logical[15] == 0x12);
    CHECK(logical[16] == 0x34);
    CHECK(logical[17] == 0x56);
    CHECK(logical[18] == 0x78);
    CHECK(aqua::decodeFrame(aqua::encodeFrame(metrics)) == metrics);
}

TEST_CASE("round trip preserves every field") {
    const aqua::AquaMetrics metrics{
        .fahrenheit = false,
        .cpu_temperature = 61,
        .cpu_fan = 0x0102,
        .cpu_usage = 73,
        .cpu_frequency_mhz = 0x1234,
        .gpu_usage = 84,
        .gpu_frequency_mhz = 0x5678,
        .vram_used_mb = 0x01020304U,
        .vram_total_mb = 0x12345678U,
        .gpu_fan = 0x3456,
        .gpu_temperature = 67,
        .ram_usage = 42,
    };
    CHECK(aqua::decodeFrame(aqua::encodeFrame(metrics)) == metrics);
}

TEST_CASE("invalid frame sizes and headers have clear errors") {
    try {
        static_cast<void>(aqua::decodeFrame(std::vector<std::uint8_t>(22)));
        FAIL("a 22-byte frame was accepted");
    } catch (const std::invalid_argument& error) {
        CHECK(std::string_view(error.what()) ==
              "Aqua telemetry frame must contain exactly 23 bytes; got 22");
    }
    auto bad_command = case_a;
    bad_command[0] = 0x75;
    CHECK_THROWS(aqua::decodeFrame(bad_command));
    auto bad_unit = case_a;
    bad_unit[1] = 2;
    CHECK_THROWS(aqua::decodeFrame(bad_unit));
}

TEST_CASE("XOR excludes offsets zero and one and applies exactly once elsewhere") {
    const aqua::AquaMetrics metrics{
        .fahrenheit = true,
        .cpu_temperature = 0x10,
        .cpu_fan = 0x2030,
        .cpu_usage = 0x40,
        .cpu_frequency_mhz = 0x5060,
        .gpu_usage = 0x70,
        .gpu_frequency_mhz = 0x8090,
        .vram_used_mb = 0xa0b0c0d0U,
        .vram_total_mb = 0xe0f00112U,
        .gpu_fan = 0x2232,
        .gpu_temperature = 0x42,
        .ram_usage = 0x52,
    };
    const auto logical = aqua::makeLogicalFrame(metrics);
    const auto encoded = aqua::encodeFrame(metrics);
    CHECK(encoded[0] == logical[0]);
    CHECK(encoded[1] == logical[1]);
    for (std::size_t offset = 2; offset < encoded.size(); ++offset) {
        CHECK(encoded[offset] == static_cast<std::uint8_t>(logical[offset] ^ 0x02U));
        CHECK(static_cast<std::uint8_t>(encoded[offset] ^ 0x02U) == logical[offset]);
    }
}
