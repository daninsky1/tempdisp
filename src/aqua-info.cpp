#include "aqua/device.hpp"

#include <iomanip>
#include <iostream>
#include <string_view>

namespace {

void print_hex(std::string_view name, unsigned int value, int width = 4) {
    std::cout << "  " << name << ": 0x" << std::hex << std::setw(width) << std::setfill('0')
              << value << std::dec << std::setfill(' ') << '\n';
}

void print_descriptor(const std::vector<std::uint8_t>& descriptor) {
    std::cout << "  report descriptor (sysfs, " << descriptor.size() << " bytes):";
    if (descriptor.empty()) {
        std::cout << " unavailable\n";
        return;
    }

    for (std::size_t index = 0; index < descriptor.size(); ++index) {
        if (index % 16U == 0U) {
            std::cout << "\n    ";
        }
        std::cout << std::hex << std::setw(2) << std::setfill('0')
                  << static_cast<unsigned int>(descriptor[index]) << ' ';
    }
    std::cout << std::dec << std::setfill(' ') << '\n';
}

std::string_view bus_type_name(int bus_type) {
    switch (bus_type) {
        case 1:
            return "USB";
        case 2:
            return "Bluetooth";
        case 3:
            return "I2C";
        case 4:
            return "SPI";
        default:
            return "unknown";
    }
}

}  // namespace

int main() {
    try {
        const auto interfaces = aqua::enumerate_aqua_interfaces();
        std::cout << "Pichau Aqua 120X HID interfaces: " << interfaces.size() << "\n";
        std::cout << "Enumeration only: no HID device was opened and no report was sent.\n";

        for (std::size_t index = 0; index < interfaces.size(); ++index) {
            const auto& interface = interfaces[index];
            std::cout << "\nInterface " << index << (interface.is_display_interface() ? " [display candidate]" : " [ignored]") << "\n";
            std::cout << "  path: " << interface.path << '\n';
            print_hex("vendor ID", interface.vendor_id);
            print_hex("product ID", interface.product_id);
            print_hex("release", interface.release_number);
            std::cout << "  manufacturer: " << interface.manufacturer << '\n';
            std::cout << "  product: " << interface.product << '\n';
            std::cout << "  serial: " << interface.serial_number << '\n';
            std::cout << "  interface number: " << interface.interface_number << '\n';
            print_hex("usage page", interface.usage_page);
            print_hex("usage", interface.usage);
            std::cout << "  HIDAPI bus type: " << bus_type_name(interface.bus_type)
                      << " (" << interface.bus_type << ")\n";
            print_descriptor(aqua::read_cached_report_descriptor(interface));
        }

        return interfaces.empty() ? 2 : 0;
    } catch (const std::exception& error) {
        std::cerr << "aqua-info: " << error.what() << '\n';
        return 1;
    }
}
