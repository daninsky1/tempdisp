#include "aqua/serial.hpp"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <filesystem>

#include <fcntl.h>
#include <termios.h>
#include <unistd.h>

namespace {

class FileDescriptor {
public:
    explicit FileDescriptor(int value) : value_(value) {}
    ~FileDescriptor() {
        if (value_ >= 0) ::close(value_);
    }
    FileDescriptor(const FileDescriptor&) = delete;
    FileDescriptor& operator=(const FileDescriptor&) = delete;
    [[nodiscard]] int get() const { return value_; }

private:
    int value_;
};

}  // namespace

TEST_CASE("serial identity rejects arbitrary tty paths drivers and interfaces") {
    const aqua::SerialInterface valid{
        .path = "/dev/ttyACM7",
        .sysfs_path = "/sys/class/tty/ttyACM7/device",
        .serial_number = "test",
        .driver = "cdc_acm",
        .interface_number = 0,
    };
    CHECK(aqua::isValidatedAquaSerial(valid));

    auto wrong_path = valid;
    wrong_path.path = "/dev/ttyS0";
    CHECK_FALSE(aqua::isValidatedAquaSerial(wrong_path));

    auto wrong_driver = valid;
    wrong_driver.driver = "serial8250";
    CHECK_FALSE(aqua::isValidatedAquaSerial(wrong_driver));

    auto wrong_interface = valid;
    wrong_interface.interface_number = 2;
    CHECK_FALSE(aqua::isValidatedAquaSerial(wrong_interface));
}

TEST_CASE("future serial configuration is one megabaud 8N1 without flow control") {
    FileDescriptor master(::posix_openpt(O_RDWR | O_NOCTTY));
    REQUIRE(master.get() >= 0);
    REQUIRE(::grantpt(master.get()) == 0);
    REQUIRE(::unlockpt(master.get()) == 0);
    const char* slave_name = ::ptsname(master.get());
    REQUIRE(slave_name != nullptr);
    FileDescriptor slave(::open(slave_name, O_RDWR | O_NOCTTY));
    REQUIRE(slave.get() >= 0);

    aqua::configureAquaSerialFd(slave.get());

    termios settings{};
    REQUIRE(::tcgetattr(slave.get(), &settings) == 0);
    CHECK(::cfgetispeed(&settings) == B1000000);
    CHECK(::cfgetospeed(&settings) == B1000000);
    CHECK((settings.c_cflag & CSIZE) == CS8);
    CHECK((settings.c_cflag & PARENB) == 0);
    CHECK((settings.c_cflag & CSTOPB) == 0);
#ifdef CRTSCTS
    CHECK((settings.c_cflag & CRTSCTS) == 0);
#endif
    CHECK((settings.c_iflag & (IXON | IXOFF | IXANY)) == 0);
}

TEST_CASE("single-frame helper makes one complete 23-byte PTY transmission") {
    FileDescriptor master(::posix_openpt(O_RDWR | O_NOCTTY));
    REQUIRE(master.get() >= 0);
    REQUIRE(::grantpt(master.get()) == 0);
    REQUIRE(::unlockpt(master.get()) == 0);
    const char* slave_name = ::ptsname(master.get());
    REQUIRE(slave_name != nullptr);
    FileDescriptor slave(::open(slave_name, O_WRONLY | O_NOCTTY));
    REQUIRE(slave.get() >= 0);

    aqua::AquaMetrics metrics;
    metrics.cpu_temperature = 10;
    metrics.gpu_temperature = 20;
    metrics.ram_usage = 30;
    const auto expected = aqua::encodeFrame(metrics);
    const auto started = std::chrono::steady_clock::now();
    const auto result =
        aqua::writeAquaFrameOnce(slave.get(), expected, std::chrono::milliseconds(20));
    const auto elapsed = std::chrono::steady_clock::now() - started;

    CHECK(result.write_return == static_cast<std::ptrdiff_t>(expected.size()));
    CHECK(result.write_errno == 0);
    CHECK_FALSE(result.partial);
    CHECK(result.drain_attempted);
    CHECK(result.drain_return == 0);
    CHECK(elapsed >= std::chrono::milliseconds(20));

    std::array<std::uint8_t, aqua::frame_size> received{};
    REQUIRE(::read(master.get(), received.data(), received.size()) ==
            static_cast<ssize_t>(received.size()));
    CHECK(received == expected);

    REQUIRE(::fcntl(master.get(), F_SETFL, O_NONBLOCK) == 0);
    std::uint8_t extra{};
    CHECK(::read(master.get(), &extra, 1) == -1);
    CHECK(errno == EAGAIN);
}
