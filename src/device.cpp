#include "aqua/device.hpp"

#include <hidapi/hidapi.h>

#include <fstream>
#include <stdexcept>
#include <string_view>

namespace aqua {
namespace {

void append_utf8(std::string& result, std::uint32_t codepoint) {
    if (codepoint <= 0x7fU) {
        result.push_back(static_cast<char>(codepoint));
    } else if (codepoint <= 0x7ffU) {
        result.push_back(static_cast<char>(0xc0U | (codepoint >> 6U)));
        result.push_back(static_cast<char>(0x80U | (codepoint & 0x3fU)));
    } else if (codepoint <= 0xffffU) {
        result.push_back(static_cast<char>(0xe0U | (codepoint >> 12U)));
        result.push_back(static_cast<char>(0x80U | ((codepoint >> 6U) & 0x3fU)));
        result.push_back(static_cast<char>(0x80U | (codepoint & 0x3fU)));
    } else if (codepoint <= 0x10ffffU) {
        result.push_back(static_cast<char>(0xf0U | (codepoint >> 18U)));
        result.push_back(static_cast<char>(0x80U | ((codepoint >> 12U) & 0x3fU)));
        result.push_back(static_cast<char>(0x80U | ((codepoint >> 6U) & 0x3fU)));
        result.push_back(static_cast<char>(0x80U | (codepoint & 0x3fU)));
    }
}

std::string from_wide(const wchar_t* value) {
    if (value == nullptr) {
        return {};
    }

    std::string result;
    for (const wchar_t* cursor = value; *cursor != L'\0'; ++cursor) {
        std::uint32_t codepoint = static_cast<std::uint32_t>(*cursor);
        if constexpr (sizeof(wchar_t) == 2U) {
            if (codepoint >= 0xd800U && codepoint <= 0xdbffU) {
                const std::uint32_t low = static_cast<std::uint32_t>(cursor[1]);
                if (low >= 0xdc00U && low <= 0xdfffU) {
                    codepoint = 0x10000U + ((codepoint - 0xd800U) << 10U) + (low - 0xdc00U);
                    ++cursor;
                }
            }
        }
        append_utf8(result, codepoint);
    }
    return result;
}

class HidApiSession {
public:
    HidApiSession() {
        if (hid_init() != 0) {
            throw std::runtime_error("hid_init failed");
        }
    }

    ~HidApiSession() { hid_exit(); }

    HidApiSession(const HidApiSession&) = delete;
    HidApiSession& operator=(const HidApiSession&) = delete;
};

class HidInfoList {
public:
    explicit HidInfoList(hid_device_info* head) : head_(head) {}
    ~HidInfoList() { hid_free_enumeration(head_); }

    HidInfoList(const HidInfoList&) = delete;
    HidInfoList& operator=(const HidInfoList&) = delete;

private:
    hid_device_info* head_;
};

bool is_hidraw_name(std::string_view value) {
    return value.starts_with("hidraw") && value.size() > std::string_view("hidraw").size();
}

}  // namespace

bool HidInterface::is_display_interface() const noexcept {
    return vendor_id == aqua_vendor_id && product_id == aqua_product_id &&
           interface_number == display_interface_number && usage_page == display_usage_page;
}

std::vector<HidInterface> enumerate_aqua_interfaces() {
    const HidApiSession session;
    hid_device_info* const head = hid_enumerate(aqua_vendor_id, aqua_product_id);
    const HidInfoList owner(head);

    std::vector<HidInterface> interfaces;
    for (const hid_device_info* current = head; current != nullptr; current = current->next) {
        interfaces.push_back(HidInterface{
            .path = current->path == nullptr ? std::filesystem::path{} : current->path,
            .vendor_id = current->vendor_id,
            .product_id = current->product_id,
            .release_number = current->release_number,
            .serial_number = from_wide(current->serial_number),
            .manufacturer = from_wide(current->manufacturer_string),
            .product = from_wide(current->product_string),
            .usage_page = current->usage_page,
            .usage = current->usage,
            .interface_number = current->interface_number,
            .bus_type = static_cast<int>(current->bus_type),
        });
    }
    return interfaces;
}

std::vector<std::uint8_t> read_cached_report_descriptor(
    const HidInterface& interface,
    const std::filesystem::path& hidraw_class) {
    const std::string node = interface.path.filename().string();
    if (!is_hidraw_name(node)) {
        return {};
    }

    const std::filesystem::path descriptor = hidraw_class / node / "device" / "report_descriptor";
    std::ifstream input(descriptor, std::ios::binary);
    if (!input) {
        return {};
    }

    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

}  // namespace aqua
