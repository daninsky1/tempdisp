#include "aqua/sensors.hpp"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string_view>

#include <unistd.h>

namespace {

class SensorFixture {
public:
    SensorFixture()
        : root_(std::filesystem::temp_directory_path() /
                ("aqua-sensors-test-" + std::to_string(::getpid()) + "-" +
                 std::to_string(sequence_++))) {
        std::filesystem::create_directories(root_);
    }
    ~SensorFixture() { std::filesystem::remove_all(root_); }

    void write(std::string_view relative, std::string_view content) const {
        const auto path = root_ / relative;
        std::filesystem::create_directories(path.parent_path());
        std::ofstream output(path);
        output << content;
    }

    [[nodiscard]] aqua::SensorRoots roots() const {
        return aqua::SensorRoots{
            .hwmon = root_ / "hwmon",
            .proc_stat = root_ / "proc-stat",
            .cpufreq = root_ / "cpufreq",
            .proc_meminfo = root_ / "meminfo",
        };
    }

private:
    inline static unsigned int sequence_{};
    std::filesystem::path root_;
};

}  // namespace

TEST_CASE("Linux collectors read k10temp cpufreq and MemAvailable without fixed indices") {
    SensorFixture fixture;
    fixture.write("hwmon/hwmon7/name", "k10temp\n");
    fixture.write("hwmon/hwmon7/temp1_label", "Tctl\n");
    fixture.write("hwmon/hwmon7/temp1_input", "42600\n");
    fixture.write("cpufreq/policy0/scaling_cur_freq", "3500000\n");
    fixture.write("cpufreq/policy4/scaling_cur_freq", "3700000\n");
    fixture.write("meminfo", "MemTotal: 1000 kB\nMemAvailable: 700 kB\n");
    fixture.write("proc-stat", "unavailable\n");

    const auto sensors = aqua::collectLinuxSensors(fixture.roots(), std::chrono::milliseconds(0));

    REQUIRE(sensors.cpu_temperature);
    CHECK(*sensors.cpu_temperature == 43);
    CHECK_FALSE(sensors.cpu_usage);
    REQUIRE(sensors.cpu_frequency_mhz);
    CHECK(*sensors.cpu_frequency_mhz == 3600);
    REQUIRE(sensors.ram_usage);
    CHECK(*sensors.ram_usage == 30);
}

TEST_CASE("unsupported metrics remain explicit zeroes") {
    const aqua::LinuxSensorValues sensors{
        .cpu_temperature = 40,
        .cpu_usage = 25,
        .cpu_frequency_mhz = 3200,
        .ram_usage = 50,
    };
    const auto metrics = aqua::metricsFromLinuxSensors(sensors);
    CHECK(metrics.cpu_temperature == 40);
    CHECK(metrics.cpu_usage == 25);
    CHECK(metrics.cpu_frequency_mhz == 3200);
    CHECK(metrics.ram_usage == 50);
    CHECK(metrics.cpu_fan == 0);
    CHECK(metrics.gpu_usage == 0);
    CHECK(metrics.gpu_frequency_mhz == 0);
    CHECK(metrics.vram_used_mb == 0);
    CHECK(metrics.vram_total_mb == 0);
    CHECK(metrics.gpu_fan == 0);
    CHECK(metrics.gpu_temperature == 0);
}

TEST_CASE("CPU temperature daemon metrics leave every other field zero") {
    SensorFixture fixture;
    fixture.write("hwmon/hwmon3/name", "k10temp\n");
    fixture.write("hwmon/hwmon3/temp1_label", "Tdie\n");
    fixture.write("hwmon/hwmon3/temp1_input", "35499\n");

    const auto temperature = aqua::collectCpuTemperature(fixture.roots().hwmon);
    REQUIRE(temperature);
    CHECK(*temperature == 35);

    const auto metrics = aqua::cpuTemperatureMetrics(*temperature);
    CHECK_FALSE(metrics.fahrenheit);
    CHECK(metrics.cpu_temperature == 35);
    CHECK(metrics.cpu_fan == 0);
    CHECK(metrics.cpu_usage == 0);
    CHECK(metrics.cpu_frequency_mhz == 0);
    CHECK(metrics.gpu_usage == 0);
    CHECK(metrics.gpu_frequency_mhz == 0);
    CHECK(metrics.vram_used_mb == 0);
    CHECK(metrics.vram_total_mb == 0);
    CHECK(metrics.gpu_fan == 0);
    CHECK(metrics.gpu_temperature == 0);
    CHECK(metrics.ram_usage == 0);

    const auto fahrenheit_metrics = aqua::cpuTemperatureMetrics(*temperature, true);
    CHECK(fahrenheit_metrics.fahrenheit);
    CHECK(fahrenheit_metrics.cpu_temperature == 35);
}
