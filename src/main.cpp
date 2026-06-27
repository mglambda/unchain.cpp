#include "commands.hpp"
#include "oatpp/network/Server.hpp"
#include "oatpp/network/tcp/server/ConnectionProvider.hpp"
#include "oatpp/parser/json/mapping/ObjectMapper.hpp"
#include "oatpp/web/server/HttpConnectionHandler.hpp"
#include "oatpp/web/server/HttpRouter.hpp"
#include "queue.hpp"
#include "server.hpp"
#include "state.hpp"
#include <iostream>
#include <poll.h>
#include <spdlog/async.h>
#include <spdlog/sinks/stdout_color_sinks.h>  // Yes, the stderr sink is in this header. Don't ask me why, C++ is trash.
#include <spdlog/spdlog.h>
#include <systemd/sd-bus.h>
#include <thread>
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

auto setup_server(Concurrent::Queue<Unchain::Command>& command_queue) -> void {
    SPDLOG_INFO(
        "Spawning HTTP server thread. Abandon all hope, ye who enter here.");

    // Spin up a detached background thread.
    // We capture command_queue by reference because it lives forever in main()
    // anyway.
    std::thread([&command_queue]() {
        try {
            // Oat++ requires you to explicitly initialize its internal
            // environment. If you forget this, it segfaults. Classic C++.
            oatpp::base::Environment::init();

            // 1. Create the object mapper (for JSON serialization)
            auto objectMapper =
                oatpp::parser::json::mapping::ObjectMapper::createShared();

            // 2. Create the router
            auto router = oatpp::web::server::HttpRouter::createShared();

            // 3. Instantiate your custom controller and wire it to the router
            auto myController =
                std::make_shared<Unchain::Server>(objectMapper, command_queue);
            router->addController(myController);

            // 4. Create the connection handler
            auto connectionHandler =
                oatpp::web::server::HttpConnectionHandler::createShared(router);

            // 5. Create TCP connection provider on port 8123
            // (Listening on all interfaces "0.0.0.0" because security is a
            // myth)
            auto connectionProvider =
                oatpp::network::tcp::server::ConnectionProvider::createShared(
                    {"0.0.0.0", 8123, oatpp::network::Address::IP_4});

            // 6. Create the actual server
            oatpp::network::Server server(connectionProvider,
                                          connectionHandler);

            SPDLOG_INFO(
                "HTTP API is live on port 9123. Send payloads or don't. I "
                "literally don't care.");

            // 7. Run the server (this blocks the thread forever)
            server.run();

            // We will never reach this line unless the server crashes, which is
            // highly probable.
            oatpp::base::Environment::destroy();

        } catch (const std::exception& e) {
            SPDLOG_ERROR("The web server thread violently collapsed: {}",
                         e.what());
            SPDLOG_CRITICAL(
                "The API is dead, so this daemon is useless. Committing "
                "seppuku.");
            std::exit(1);  // Take the whole process down immediately.
        }
    }).detach();  // Detach is mandatory so the thread object going out of scope
                  // doesn't kill the app.
}

auto command_dispatch(Unchain::State& state, const Unchain::Command& cmd)
    -> void {
    // std::visit is literally just a glorified switch statement for variants.
    // We pass the overloaded struct full of lambdas, and it picks the right
    // one.
    std::visit(
        Unchain::overloaded{
            [&state]([[maybe_unused]]const Unchain::SimulateClickFocus& s) {
                SPDLOG_DEBUG(
                    "Command received: SimulateClickFocus. Button: {}, Press: "
                    "{}. "
                    "Like whatever, let's pretend we know what's focused.",
                    static_cast<int>(s.button), s.is_press);

                // TODO: Query D-Bus for the currently focused element's X/Y
                // and violently shove it into state.ei_ctx.
            },
            [&state](const Unchain::SimulateClickXY& s) {
                SPDLOG_DEBUG(
                    "Command received: SimulateClickXY. X: {}, Y: {}. "
                    "Blindly firing missiles into the void, no cap.",
                    s.x, s.y);

                // TODO: Just directly call the libei injection functions here.
            },
            [&state](const Unchain::QueryFocus& s) {
                SPDLOG_DEBUG(
                    "Command received: QueryFocus. Callback URL: {}. "
                    "Because apparently we are a web scraper now.",
                    s.callback_url);

                // TODO: Ask D-Bus what's focused and fire an HTTP POST back to
                // the python script.
            }},
        cmd);
}

auto main() -> int {
    try {
        setup_logging();
        // get the command queue ready first
        auto command_queue = Concurrent::Queue<Unchain::Command>{};

        // spawn the server. runs on its own thread
        setup_server(command_queue);
        // This spins up the context, steals the AT-SPI address, and links
        // everything
        Unchain::State state;

        // Block until GNOME / Niri actually grants us a virtual device
        state.wait_for_device();

        SPDLOG_INFO(
            " Main loop engaged. Sitting around waiting for things to break.");

        while (true) {
            // check for commands
            auto cmd = command_queue.try_pop();
            if (cmd) {
                command_dispatch(state, *cmd);
            }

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
                fds[static_cast<size_t>(Unchain::State::PollIndex::Libei)]
                    .revents;
            short session_revents =
                fds[static_cast<size_t>(Unchain::State::PollIndex::SessionBus)]
                    .revents;
            short atspi_revents =
                fds[static_cast<size_t>(Unchain::State::PollIndex::AtSpiBus)]
                    .revents;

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
