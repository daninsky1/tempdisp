#include "aqua/diagnostics.hpp"

#include "monitor-cli.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <poll.h>
#include <span>
#include <stdexcept>
#include <string>
#include <termios.h>
#include <unistd.h>
#include <vector>

namespace {

volatile std::sig_atomic_t stop_requested{};

extern "C" void request_stop(int) {
    stop_requested = 1;
}

class FileDescriptor {
public:
    explicit FileDescriptor(int value) : value_(value) {}
    ~FileDescriptor() {
        if (value_ >= 0) {
            ::close(value_);
        }
    }
    FileDescriptor(const FileDescriptor&) = delete;
    FileDescriptor& operator=(const FileDescriptor&) = delete;
    [[nodiscard]] int get() const noexcept { return value_; }

private:
    int value_;
};

const aqua::SerialInterface& select_interface(
    const std::vector<aqua::SerialInterface>& interfaces,
    const std::optional<std::filesystem::path>& requested) {
    const aqua::SerialInterface* selected = nullptr;
    for (const auto& interface : interfaces) {
        if (interface.interface_number != 0 || interface.driver != "cdc_acm") {
            continue;
        }
        if (requested && !aqua::monitor_cli::same_file(interface.path, *requested)) {
            continue;
        }
        if (selected != nullptr) {
            throw std::runtime_error("multiple matching serial interfaces; select one with --device");
        }
        selected = &interface;
    }
    if (selected == nullptr) {
        throw std::runtime_error("no Aqua 120X cdc_acm interface 00 was found");
    }
    return *selected;
}

std::string baud_name(speed_t value) {
    switch (value) {
        case B0: return "0";
        case B9600: return "9600";
        case B19200: return "19200";
        case B38400: return "38400";
        case B57600: return "57600";
        case B115200: return "115200";
#ifdef B230400
        case B230400: return "230400";
#endif
#ifdef B250000
        case B250000: return "250000";
#endif
#ifdef B300000
        case B300000: return "300000";
#endif
        default: return "encoded(" + std::to_string(static_cast<unsigned long>(value)) + ")";
    }
}

int poll_timeout(
    std::chrono::steady_clock::time_point started,
    const std::optional<std::chrono::seconds>& duration) {
    if (!duration) {
        return 1000;
    }
    const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
        started + *duration - std::chrono::steady_clock::now());
    if (remaining <= std::chrono::milliseconds::zero()) {
        return 0;
    }
    return static_cast<int>(std::min(remaining, std::chrono::milliseconds(1000)).count());
}

}  // namespace

int main(int argc, char** argv) {
    try {
        const auto options = aqua::monitor_cli::parse_options(argc, argv);
        if (options.help) {
            std::cout << "Usage: aqua-serial-monitor [--device /dev/ttyACMN] [--duration SECONDS] [--output FILE]\n"
                         "Opens only the Aqua 120X CDC ACM node with O_RDONLY and never calls write or tcsetattr.\n";
            return 0;
        }

        const auto interfaces = aqua::enumerate_aqua_serial_interfaces();
        const auto& interface = select_interface(interfaces, options.device);

        const int raw_fd = ::open(interface.path.c_str(), O_RDONLY | O_NONBLOCK | O_NOCTTY | O_CLOEXEC);
        if (raw_fd < 0) {
            throw std::runtime_error("cannot open " + interface.path.string() + " read-only: " + std::strerror(errno));
        }
        const FileDescriptor descriptor(raw_fd);

        termios settings{};
        if (::tcgetattr(descriptor.get(), &settings) != 0) {
            throw std::runtime_error(std::string("tcgetattr failed: ") + std::strerror(errno));
        }

        std::ofstream file;
        std::ostream* output = &std::cout;
        if (options.output) {
            file.open(*options.output, std::ios::app);
            if (!file) {
                throw std::runtime_error("cannot open log file: " + options.output->string());
            }
            output = &file;
        }

        *output << "# aqua-serial-monitor session=" << aqua::format_timestamp_utc(std::chrono::system_clock::now())
                << " device=" << interface.path << " vid=1a86 pid=484a interface=0 driver=cdc_acm mode=read-only"
                << " input_baud=" << baud_name(::cfgetispeed(&settings))
                << " output_baud=" << baud_name(::cfgetospeed(&settings))
                << " canonical=" << ((settings.c_lflag & ICANON) != 0 ? "yes" : "no") << '\n';
        output->flush();
        std::cerr << "Monitoring " << interface.path << " with its existing termios settings; press Ctrl-C to stop.\n"
                     "No baud rate, line coding, DTR/RTS, or local tty flag is changed.\n";

        std::signal(SIGINT, request_stop);
        std::signal(SIGTERM, request_stop);
        const auto started = std::chrono::steady_clock::now();
        std::array<std::uint8_t, 4096> buffer{};
        std::size_t chunks{};

        while (stop_requested == 0) {
            const int timeout = poll_timeout(started, options.duration);
            if (options.duration && timeout == 0) {
                break;
            }
            pollfd state{.fd = descriptor.get(), .events = POLLIN, .revents = 0};
            const int result = ::poll(&state, 1, timeout);
            if (result < 0) {
                if (errno == EINTR) {
                    continue;
                }
                throw std::runtime_error(std::string("poll failed: ") + std::strerror(errno));
            }
            if ((state.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0) {
                throw std::runtime_error("serial device disconnected or became unavailable");
            }
            if ((state.revents & POLLIN) == 0) {
                continue;
            }

            const ssize_t count = ::read(descriptor.get(), buffer.data(), buffer.size());
            if (count < 0) {
                if (errno == EAGAIN || errno == EINTR) {
                    continue;
                }
                throw std::runtime_error(std::string("read failed: ") + std::strerror(errno));
            }
            if (count == 0) {
                continue;
            }
            const auto bytes = std::span(buffer).first(static_cast<std::size_t>(count));
            *output << aqua::format_packet_record(std::chrono::system_clock::now(), "ttyACM-if00", bytes) << '\n';
            output->flush();
            ++chunks;
        }

        *output << "# end=" << aqua::format_timestamp_utc(std::chrono::system_clock::now())
                << " chunks=" << chunks << '\n';
        output->flush();
        std::cerr << "Captured " << chunks << " incoming serial read chunks.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "aqua-serial-monitor: " << error.what() << '\n';
        return 1;
    }
}
