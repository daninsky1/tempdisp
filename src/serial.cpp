#include "aqua/serial.hpp"

#include <algorithm>
#include <cerrno>
#include <thread>
#include <stdexcept>
#include <system_error>
#include <termios.h>
#include <unistd.h>

namespace aqua {

bool isValidatedAquaSerial(const SerialInterface& interface) noexcept {
    return interface.path.filename().string().starts_with("ttyACM") &&
           interface.interface_number == 0 && interface.driver == "cdc_acm";
}

std::vector<SerialInterface> discoverValidatedAquaSerial(
    const std::filesystem::path& tty_class,
    const std::filesystem::path& dev_root) {
    auto interfaces = enumerate_aqua_serial_interfaces(tty_class, dev_root);
    std::erase_if(interfaces, [](const SerialInterface& interface) {
        return !isValidatedAquaSerial(interface);
    });
    return interfaces;
}

void configureAquaSerialFd(int fd) {
    if (fd < 0) {
        throw std::invalid_argument("cannot configure an invalid serial descriptor");
    }
    termios settings{};
    if (::tcgetattr(fd, &settings) != 0) {
        throw std::system_error(errno, std::generic_category(), "tcgetattr");
    }

    ::cfmakeraw(&settings);
    settings.c_cflag &= static_cast<tcflag_t>(~(PARENB | CSTOPB | CSIZE));
    settings.c_cflag |= static_cast<tcflag_t>(CS8 | CLOCAL | CREAD);
#ifdef CRTSCTS
    settings.c_cflag &= static_cast<tcflag_t>(~CRTSCTS);
#endif
    settings.c_iflag &= static_cast<tcflag_t>(~(IXON | IXOFF | IXANY));
    settings.c_cc[VMIN] = 0;
    settings.c_cc[VTIME] = 0;

#ifdef B1000000
    if (::cfsetispeed(&settings, B1000000) != 0 ||
        ::cfsetospeed(&settings, B1000000) != 0) {
        throw std::system_error(errno, std::generic_category(), "cfsetspeed(1000000)");
    }
#else
#error "This Linux build does not expose termios B1000000"
#endif

    if (::tcsetattr(fd, TCSANOW, &settings) != 0) {
        throw std::system_error(errno, std::generic_category(), "tcsetattr");
    }
}

SerialWriteResult writeAquaFrameOnce(
    int fd,
    const AquaFrame& frame,
    std::chrono::milliseconds delay_after_configuration) {
    if (delay_after_configuration < std::chrono::milliseconds::zero()) {
        throw std::invalid_argument("serial initial delay cannot be negative");
    }
    configureAquaSerialFd(fd);
    if (delay_after_configuration > std::chrono::milliseconds::zero()) {
        std::this_thread::sleep_for(delay_after_configuration);
    }

    return writeAquaFrameConfiguredOnce(fd, frame);
}

SerialWriteResult writeAquaFrameConfiguredOnce(int fd, const AquaFrame& frame) {
    SerialWriteResult result;
    errno = 0;
    const ssize_t written = ::write(fd, frame.data(), frame.size());
    result.write_return = static_cast<std::ptrdiff_t>(written);
    result.write_errno = written < 0 ? errno : 0;
    result.partial = written >= 0 && static_cast<std::size_t>(written) != frame.size();

    if (written > 0) {
        result.drain_attempted = true;
        errno = 0;
        result.drain_return = ::tcdrain(fd);
        result.drain_errno = result.drain_return != 0 ? errno : 0;
    }
    return result;
}

}  // namespace aqua
