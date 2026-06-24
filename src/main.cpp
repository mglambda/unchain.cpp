#include "state.hpp"
#include <iostream>

int main() {
    try {
        State state; 
        
        // Block until Wayland actually gives us permission to exist
        state.wait_for_device();

        std::cout << "Entering the main void. Waiting for Orca DBus events..." << std::endl;

        while (true) {
            auto fds = state.get_poll_fds();
            
            if (poll(fds.data(), fds.size(), -1) < 0) {
                std::cerr << "Main poll loop crashed. RIP." << std::endl;
                break;
            }

            auto libei_idx = static_cast<size_t>(State::PollIndex::Libei);
            auto dbus_idx = static_cast<size_t>(State::PollIndex::SessionBus);

            // 1. Handle libei background events (keepalives, disconnects, etc.)
            if (fds[libei_idx].revents & POLLIN) {
                ei_dispatch(state.ei_ctx);
                
                // You still have to unref events here so memory doesn't leak
                while (auto event = ei_get_event(state.ei_ctx)) {
                    ei_event_unref(event);
                }
            }

            // 2. Handle DBus events (where you will intercept Orca)
            if (fds[dbus_idx].revents & POLLIN) {
                sd_bus_process(state.session_bus, nullptr);
                // TODO: Read the DBus message, extract X/Y, trigger libei click.
            }
        }
        
    } catch (const std::exception& e) {
        std::cerr << "Fatal L: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}
