#include "aqua/device.hpp"
#include "aqua/diagnostics.hpp"

#include "monitor-cli.hpp"

#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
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

const aqua::HidInterface& select_interface(
    const std::vector<aqua::HidInterface>& interfaces,
    const std::optional<std::filesystem::path>& requested) {
    const aqua::HidInterface* selected = nullptr;
    for (const auto& interface : interfaces) {
        if (!interface.is_display_interface()) {
            continue;
        }
        if (requested && !aqua::monitor_cli::same_file(interface.path, *requested)) {
            continue;
        }
        if (selected != nullptr) {
            throw std::runtime_error("multiple matching HID interfaces; select one with --device");
        }
        selected = &interface;
    }
    if (selected == nullptr) {
        throw std::runtime_error("no matching Aqua 120X HID interface 02 was found");
    }
    return *selected;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        const auto options = aqua::monitor_cli::parse_options(argc, argv);
        if (options.help) {
            std::cout << "Usage: aqua-monitor [--device /dev/hidrawN] [--duration SECONDS] [--output FILE]\n"
                         "Reads only Aqua 120X HID interface 02. It never sends a report.\n";
            return 0;
        }

        const auto interfaces = aqua::enumerate_aqua_interfaces();
        const auto& interface = select_interface(interfaces, options.device);

        const int raw_fd = ::open(interface.path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (raw_fd < 0) {
            std::cerr << aqua::format_access_failure(interface.path, errno) << '\n';
            return 3;
        }
        const FileDescriptor descriptor(raw_fd);

        std::ofstream file;
        std::ostream* output = &std::cout;
        if (options.output) {
            file = aqua::open_capture_log(*options.output);
            output = &file;
        }

        const auto started_at = std::chrono::system_clock::now();
        *output << "# aqua-monitor session=" << aqua::format_timestamp_utc(started_at)
                << " opened_device=" << interface.path
                << " validated_vid=0x1a86 validated_pid=0x484a"
                << " validated_interface=2 validated_usage_page=0xff00 mode=read-only\n";
        output->flush();
        std::cerr << "Opened device read-only: " << interface.path << '\n'
                  << "Validated VID=0x1a86 PID=0x484a interface=2 Usage Page=0xff00\n"
                  << "Monitoring incoming reports; press Ctrl-C to stop.\n";

        std::signal(SIGINT, request_stop);
        std::signal(SIGTERM, request_stop);
        const auto duration = options.duration
                                  ? std::optional(std::chrono::duration_cast<std::chrono::milliseconds>(*options.duration))
                                  : std::nullopt;
        const auto summary = aqua::monitor_read_only_fd(
            descriptor.get(), *output, "hidraw-if02", duration, [] { return stop_requested != 0; });
        const std::string summary_line = aqua::format_capture_summary(summary);
        *output << summary_line << '\n';
        output->flush();
        std::cerr << summary_line << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "aqua-monitor: " << error.what() << '\n';
        return 1;
    }
}
