#include "aqua/diagnostics.hpp"
#include "aqua/device.hpp"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string_view>
#include <vector>

#include <cerrno>
#include <unistd.h>

namespace {

class DiagnosticsFixture {
public:
    DiagnosticsFixture()
        : root_(std::filesystem::temp_directory_path() /
                ("aqua-diagnostics-test-" + std::to_string(::getpid()) + "-" + std::to_string(sequence_++))) {
        std::filesystem::create_directories(root_ / "class/tty");
        std::filesystem::create_directories(root_ / "dev");
    }

    ~DiagnosticsFixture() { std::filesystem::remove_all(root_); }

    void write(std::string_view relative_path, std::string_view content) const {
        const auto path = root_ / relative_path;
        std::filesystem::create_directories(path.parent_path());
        std::ofstream output(path);
        output << content;
    }

    void add_tty(
        std::string_view name,
        std::string_view vendor,
        std::string_view product,
        std::string_view interface_number) const {
        const auto usb = root_ / "devices" / std::string(name) / "usb-device";
        const auto interface = usb / "interface";
        std::filesystem::create_directories(interface);
        write(std::filesystem::relative(usb / "idVendor", root_).string(), vendor);
        write(std::filesystem::relative(usb / "idProduct", root_).string(), product);
        write(std::filesystem::relative(usb / "serial", root_).string(), "fixture-serial\n");
        write(std::filesystem::relative(interface / "bInterfaceNumber", root_).string(), interface_number);
        std::filesystem::create_directory_symlink(interface, root_ / "class/tty" / std::string(name));
        std::filesystem::create_directory_symlink(interface, root_ / "class/tty" / std::string(name) / "device");
    }

    [[nodiscard]] std::filesystem::path tty_class() const { return root_ / "class/tty"; }
    [[nodiscard]] std::filesystem::path dev_root() const { return root_ / "dev"; }

private:
    inline static unsigned int sequence_{};
    std::filesystem::path root_;
};

}  // namespace

TEST_CASE("packet records use UTC, input direction, length and lowercase hex") {
    const auto timestamp = std::chrono::system_clock::time_point(std::chrono::seconds(0)) +
                           std::chrono::microseconds(123456);
    const std::vector<std::uint8_t> bytes{0x00, 0x7f, 0xa5, 0xff};

    CHECK(aqua::format_packet_record(timestamp, "hidraw-if02", bytes) ==
          "ts=1970-01-01T00:00:00.123456Z direction=IN source=hidraw-if02 length=4 hex=00 7f a5 ff");
}

TEST_CASE("empty payload has a stable representation") {
    CHECK(aqua::format_hex({}).empty());
}

TEST_CASE("zero-report summary explicitly identifies a valid quiet capture") {
    const aqua::CaptureSummary summary{
        .actual_duration = std::chrono::milliseconds(60000),
        .report_count = 0,
        .total_bytes = 0,
        .first_timestamp = std::nullopt,
        .last_timestamp = std::nullopt,
        .termination = aqua::CaptureTermination::timeout,
    };

    CHECK(aqua::format_capture_summary(summary) ==
          "# summary status=valid termination=timeout duration_ms=60000 reports=0 bytes=0 first=none last=none message=\"0 reports received\"");
}

TEST_CASE("permission failure is distinct from a valid quiet capture") {
    const auto message = aqua::format_access_failure("/dev/hidraw5", EACCES);
    CHECK(message.find("capture_status=access-failure") != std::string::npos);
    CHECK(message.find("errno=13") != std::string::npos);
}

TEST_CASE("display predicate rejects the keyboard interface") {
    const aqua::HidInterface keyboard{
        .path = "/dev/hidraw6",
        .vendor_id = aqua::aqua_vendor_id,
        .product_id = aqua::aqua_product_id,
        .release_number = 0x0001,
        .serial_number = "fixture",
        .manufacturer = "gz-hjzn",
        .product = "Temp-DISP",
        .usage_page = 0x0001,
        .usage = 0x0006,
        .interface_number = 3,
        .bus_type = 1,
    };
    CHECK_FALSE(keyboard.is_display_interface());
}

TEST_CASE("capture log creation accepts regular files and rejects symlinks") {
    DiagnosticsFixture fixture;
    const auto regular = fixture.dev_root() / "capture.log";
    {
        auto output = aqua::open_capture_log(regular);
        output << "# test\n";
    }
    CHECK(std::filesystem::is_regular_file(regular));

    const auto link = fixture.dev_root() / "capture-link.log";
    std::filesystem::create_symlink(regular, link);
    CHECK_THROWS(aqua::open_capture_log(link));
}

TEST_CASE("read-only monitor exits by timeout with no reports") {
    int descriptors[2]{};
    REQUIRE(::pipe(descriptors) == 0);
    std::ostringstream output;

    const auto summary = aqua::monitor_read_only_fd(
        descriptors[0], output, "test-source", std::chrono::milliseconds(20));

    ::close(descriptors[0]);
    ::close(descriptors[1]);
    CHECK(summary.termination == aqua::CaptureTermination::timeout);
    CHECK(summary.report_count == 0);
    CHECK(summary.total_bytes == 0);
    CHECK(summary.actual_duration >= std::chrono::milliseconds(15));
}

TEST_CASE("serial discovery accepts only the exact Aqua VID and PID") {
    DiagnosticsFixture fixture;
    fixture.add_tty("ttyACM0", "1a86\n", "484a\n", "00\n");
    fixture.add_tty("ttyACM1", "1a86\n", "484b\n", "00\n");

    const auto interfaces = aqua::enumerate_aqua_serial_interfaces(fixture.tty_class(), fixture.dev_root());

    REQUIRE(interfaces.size() == 1);
    CHECK(interfaces.front().path == fixture.dev_root() / "ttyACM0");
    CHECK(interfaces.front().serial_number == "fixture-serial");
    CHECK(interfaces.front().interface_number == 0);
}
