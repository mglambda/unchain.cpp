#include "state.hpp"
#include <poll.h>
#include <iostream>
#include <systemd/sd-bus.h>
#include <unistd.h>

int main() {
    try {
        // This spins up the context, steals the AT-SPI address, and links everything
        State state;

        // Block until GNOME / Niri actually grants us a virtual device
        state.wait_for_device();

        std::cout << "Main loop engaged. Sitting around waiting for things to break..." << std::endl;

        while (true) {
            // Get the live array of file descriptors (Libei, SessionBus, AtSpiBus)
            auto fds = state.get_poll_fds();

            // Block infinitely until someone yells on a socket
            int ret = poll(fds.data(), fds.size(), -1);
            if (ret < 0) {
                if (errno == EINTR) continue; // Ignore signals, keep suffering
                throw std::runtime_error("Poll failed catastrophically. The OS has given up.");
            }

            // --- 1. Handle Libei Events ---
            if (fds[static_cast<size_t>(State::PollIndex::Libei)].revents & POLLIN) {
                // You'll need to call your libei event dispatcher here.
                // Usually something like: ei_dispatch(state.ei_ctx);
                // Followed by draining events with ei_get_event(state.ei_ctx);
            }

            // --- 2. Handle Session Bus Events (The Portal Dance residuals) ---
            if (fds[static_cast<size_t>(State::PollIndex::SessionBus)].revents & POLLIN) {
                // Drain any incoming garbage on the main user bus so it doesn't deadlock
                while (sd_bus_process(state.session_bus, nullptr) > 0) {
                    // Intentionally left blank. Just draining the swamp.
                }
            }

            // --- 3. Handle AT-SPI Bus Events (The Wiretap) ---
            if (fds[static_cast<size_t>(State::PollIndex::AtSpiBus)].revents & POLLIN) {
                // This is where the magic happens. Every time Orca requests a click, 
                // this loop triggers and calls your atspi_callback_mouse_click function.
                while (sd_bus_process(state.atspi_bus, nullptr) > 0) {
					std::cout << "Chomp chomp" << std::endl;
                    // Processing messages until the queue leaves no crumbs
                }
            }
        }
    } catch (const std::exception &e) {
        std::cerr << "Fatal termination: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}
