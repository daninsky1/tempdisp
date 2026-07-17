#include "aqua/hwmon.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <string_view>

#include <unistd.h>

namespace {

class Fixture {
public:
    Fixture()
        : root_(std::filesystem::temp_directory_path() /
                ("aqua-hwmon-test-" + std::to_string(::getpid()) + "-" + std::to_string(sequence_++))) {
        std::filesystem::create_directories(root_);
    }

    ~Fixture() { std::filesystem::remove_all(root_); }

    void write(std::string_view relative_path, std::string_view content) const {
        const auto path = root_ / relative_path;
        std::filesystem::create_directories(path.parent_path());
        std::ofstream output(path);
        output << content;
    }

    [[nodiscard]] const std::filesystem::path& root() const { return root_; }

private:
    inline static unsigned int sequence_{};
    std::filesystem::path root_;
};

}  // namespace

TEST_CASE("k10temp prefers Tdie over Tctl") {
    Fixture fixture;
    fixture.write("hwmon2/name", "k10temp\n");
    fixture.write("hwmon2/temp1_label", "Tctl\n");
    fixture.write("hwmon2/temp1_input", "45000\n");
    fixture.write("hwmon2/temp2_label", "Tdie\n");
    fixture.write("hwmon2/temp2_input", "42000\n");

    const auto result = aqua::discover_cpu_temperature(fixture.root());

    REQUIRE(result);
    CHECK(result->label == "Tdie");
    CHECK(result->millidegrees_celsius == 42000);
    CHECK(result->celsius() == Catch::Approx(42.0));
}

TEST_CASE("k10temp uses Tctl when Tdie is unavailable") {
    Fixture fixture;
    fixture.write("hwmon7/name", "k10temp\n");
    fixture.write("hwmon7/temp1_label", "Tctl\n");
    fixture.write("hwmon7/temp1_input", "29125\n");

    const auto result = aqua::discover_cpu_temperature(fixture.root());

    REQUIRE(result);
    CHECK(result->label == "Tctl");
    CHECK(result->celsius() == Catch::Approx(29.125));
}

TEST_CASE("k10temp falls back to an unlabeled input") {
    Fixture fixture;
    fixture.write("hwmon0/name", "k10temp\n");
    fixture.write("hwmon0/temp3_input", "-500\n");

    const auto result = aqua::discover_cpu_temperature(fixture.root());

    REQUIRE(result);
    CHECK(result->label.empty());
    CHECK(result->celsius() == Catch::Approx(-0.5));
}

TEST_CASE("other hwmon drivers and malformed values are ignored") {
    Fixture fixture;
    fixture.write("hwmon0/name", "acpitz\n");
    fixture.write("hwmon0/temp1_label", "Tctl\n");
    fixture.write("hwmon0/temp1_input", "33000\n");
    fixture.write("hwmon1/name", "k10temp\n");
    fixture.write("hwmon1/temp1_label", "Tdie\n");
    fixture.write("hwmon1/temp1_input", "not-a-number\n");

    CHECK_FALSE(aqua::discover_cpu_temperature(fixture.root()));
}

TEST_CASE("missing hwmon root returns no sensor") {
    Fixture fixture;
    CHECK_FALSE(aqua::discover_cpu_temperature(fixture.root() / "missing"));
}
