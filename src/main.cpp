#include "commands.hpp"
#include "server.hpp"
#include "queue.hpp"
#include "state.hpp"
#include <iostream>
#include <poll.h>
#include <spdlog/async.h>
#include <spdlog/sinks/stdout_color_sinks.h>  // Yes, the stderr sink is in this header. Don't ask me why, C++ is trash.
#include <spdlog/spdlog.h>
#include <systemd/sd-bus.h>
#include <unistd.h>

auto setup_logging() -> void {
    spdlog::init_thread_pool(8192, 1);

    // Force the default global logger to dump everything into stderr with
    // colors
    auto stderr_logger =
        spdlog::stderr_color_mt<spdlog::async_factory>("console");
    spdlog::set_default_logger(stderr_logger);

    // Customize the format so it looks less depressing
    // [%Y-%m-%d %H:%M:%S.%e] = Timestamp with milliseconds
    // [%^%l%$] = Color-coded log level (INFO, ERR)
    // [%t] = Thread ID (useful when your AI web server dreams come true)
    // %v = The actual message
    // %s = File name (short version, not the full miserable path)
    // %# = Line number
    // spdlog::set_pattern("[%H:%M:%S.%e] [%^%l%$] [%s:%# %!] %v");
    // %! = Function name
    spdlog::set_pattern(
        "[%^%l%$] %v [%s:%# %!][Thread %t][%Y-%m-%d-%H:%M:%S.%e]");
    spdlog::set_level(spdlog::level::debug);

    SPDLOG_INFO("Logging started.");
}

auto main() -> int {
    try {
        setup_logging();
        // get the command queue ready first
        auto command_queue = Concurrent::Queue<Unchain::Command>{};

        // This spins up the context, steals the AT-SPI address, and links
        // everything
		Unchain::State state;

        // Block until GNOME / Niri actually grants us a virtual device
        state.wait_for_device();

        SPDLOG_INFO(
            " Main loop engaged. Sitting around waiting for things to break.");

        while (true) {
            // Get the live array of file descriptors (Libei, SessionBus,
            // AtSpiBus)
            auto fds = state.get_poll_fds();

            // Block infinitely until someone yells on a socket
            int ret = poll(fds.data(), fds.size(), -1);
            if (ret < 0) {
                if (errno == EINTR) continue;  // Ignore signals, keep suffering
                throw std::runtime_error(
                    "Poll failed catastrophically. The OS has given up.");
            }

            // Ripping the raw event flags straight from the kernel
            short libei_revents =
                fds[static_cast<size_t>(Unchain::State::PollIndex::Libei)].revents;
            short session_revents =
                fds[static_cast<size_t>(Unchain::State::PollIndex::SessionBus)].revents;
            short atspi_revents =
                fds[static_cast<size_t>(Unchain::State::PollIndex::AtSpiBus)].revents;

            // --- 1. Handle Libei Events ---
            if (libei_revents & POLLIN) {
                // Actually read the socket so Wayland doesn't deadlock us
                ei_dispatch(state.ei_ctx);

                // Drain the event queue silently like a civilized program
                while (auto event = ei_get_event(state.ei_ctx)) {
                    // Do absolutely nothing with it. Throw it in the trash
                    // where it belongs, just like our hopes for a stable
                    // desktop.
                    ei_event_unref(event);
                }
            }

            // --- 2. Handle Session Bus Events (The Portal Dance residuals) ---
            if (session_revents & POLLIN) {
                // Drain any incoming garbage on the main user bus silently
                while (sd_bus_process(state.session_bus, nullptr) > 0) {
                    // Intentionally left blank. Just draining the swamp.
                }
            }

            // --- 3. Handle AT-SPI Bus Events (The Wiretap) ---
            if (atspi_revents & POLLIN) {
                int process_res;

                // Systemd routes messages to our local filter callback directly
                // from inside this loop
                while ((process_res =
                            sd_bus_process(state.atspi_bus, nullptr)) > 0) {
                    // We just let the bouncer do its job.
                }

                if (process_res < 0) {
                    SPDLOG_ERROR(
                        "sd_bus_process threw a catastrophic error: {}",
                        process_res);
                }
            }
        }
    } catch (const std::exception& e) {
        SPDLOG_ERROR("Fatal termination: {}", e.what());
        return 1;
    }

    return 0;
}
