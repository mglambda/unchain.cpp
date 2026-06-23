#include "state.hpp"
#include <cstdlib>

// Constructor and Destructor stay the same because they don't return anything.
// [...]

// Move Assignment Operator with trailing return type
auto State::operator=(State&& other) noexcept -> State& {
    if (this != &other) {
        if (pointer_device) ei_device_unref(pointer_device);
        if (ei_ctx) ei_unref(ei_ctx);
        if (bus) sd_bus_flush_close_unref(bus);

        ei_ctx = other.ei_ctx;
        pointer_device = other.pointer_device;
        bus = other.bus;

        other.ei_ctx = nullptr;
        other.pointer_device = nullptr;
        other.bus = nullptr;
    }
    return *this;
}

// The Array Generator
auto State::get_poll_fds() const -> std::array<struct pollfd, 2> {
    std::array<struct pollfd, 2> fds{};
    
    auto libei_idx = static_cast<size_t>(PollIndex::Libei);
    auto dbus_idx = static_cast<size_t>(PollIndex::DBus);

    fds[libei_idx].fd = ei_get_fd(ei_ctx);
    fds[libei_idx].events = POLLIN;

    fds[dbus_idx].fd = sd_bus_get_fd(bus);
    fds[dbus_idx].events = POLLIN;

    return fds;
}



auto State::wait_for_device() -> void {
    std::cout << "Begging the compositor for a virtual mouse..." << std::endl;

    auto fds = get_poll_fds();
    auto libei_idx = static_cast<size_t>(PollIndex::Libei);

    while (!pointer_device) {
        // Block until libei has data to read
        if (poll(&fds[libei_idx], 1, -1) < 0) {
            throw std::runtime_error("poll() failed during negotiation. It's so over.");
        }

        ei_dispatch(ei_ctx);

        while (auto event = ei_get_event(ei_ctx)) {
            auto type = ei_event_get_type(event);

            // We literally only care about getting a device
            if (type == EI_EVENT_DEVICE_ADDED) {
                auto dev = ei_event_get_device(event);
                
                // Check if this device actually has pointer capabilities
                if (ei_device_has_capability(dev, EI_DEVICE_CAP_POINTER)) {
                    pointer_device = dev;
                    ei_device_ref(pointer_device); // Keep it alive
                    std::cout << "W. Compositor gave us a pointer device." << std::endl;
                }
            }

            ei_event_unref(event); // Don't leak memory like a peasant
        }
    }
}
