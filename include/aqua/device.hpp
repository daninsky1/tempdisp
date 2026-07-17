#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace aqua {

inline constexpr std::uint16_t aqua_vendor_id = 0x1a86;
inline constexpr std::uint16_t aqua_product_id = 0x484a;
inline constexpr int display_interface_number = 2;
inline constexpr std::uint16_t display_usage_page = 0xff00;

struct HidInterface {
    std::filesystem::path path;
    std::uint16_t vendor_id{};
    std::uint16_t product_id{};
    std::uint16_t release_number{};
    std::string serial_number;
    std::string manufacturer;
    std::string product;
    std::uint16_t usage_page{};
    std::uint16_t usage{};
    int interface_number{-1};
    int bus_type{};

    [[nodiscard]] bool is_display_interface() const noexcept;
};

// Enumeration deliberately does not open a hid_device and cannot write reports.
[[nodiscard]] std::vector<HidInterface> enumerate_aqua_interfaces();

// Reads the report descriptor cached by usbhid in sysfs. No USB transfer occurs.
[[nodiscard]] std::vector<std::uint8_t> read_cached_report_descriptor(
    const HidInterface& interface,
    const std::filesystem::path& hidraw_class = "/sys/class/hidraw");

}  // namespace aqua
