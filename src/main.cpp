#include "events.hpp"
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
#include <spdlog/sinks/rotating_file_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>  // Yes, the stderr sink is in this header. Don't ask me why, C++ is trash.
#include <spdlog/spdlog.h>
#include <systemd/sd-bus.h>
#include <thread>
#include <unistd.h>
auto setup_logging() -> void {
    // 1. Initialize the thread pool for the async loggers
    spdlog::init_thread_pool(1024, 1);

    // 2. The Main Console Logger (Async + Thread-safe)
    auto console_sink = std::make_shared<spdlog::sinks::stderr_color_sink_mt>();
    auto console_logger = std::make_shared<spdlog::async_logger>(
        "console", console_sink, spdlog::thread_pool(),
        spdlog::async_overflow_policy::block);

    console_logger->set_pattern(
        "[%^%l%$] %v [%s:%# %!][Thread %t][%Y-%m-%d-%H:%M:%S.%e]");
    console_logger->set_level(spdlog::level::debug);
    spdlog::set_default_logger(console_logger);

    // 3. The Vomit Logger (Async + Rotating file)
    auto vomit_sink = std::make_shared<spdlog::sinks::rotating_file_sink_mt>(
        "/tmp/unchain_atspi.vomit.jsonl", 1024 * 1024 * 2, 1);
    auto vomit_logger = std::make_shared<spdlog::async_logger>(
        "vomit", vomit_sink, spdlog::thread_pool(),
        spdlog::async_overflow_policy::block);

    vomit_logger->set_pattern("%v");
    vomit_logger->set_level(spdlog::level::debug);
    spdlog::register_logger(vomit_logger);

    // 4. The Speech Telemetry Logger (Async + Rotating file)
    // 5MB max, 1 file rotation. Clean JSON lines only.
    auto speech_sink = std::make_shared<spdlog::sinks::rotating_file_sink_mt>(
        "/tmp/unchain.speech.jsonl", 1024 * 1024 * 5, 1);
    auto speech_logger = std::make_shared<spdlog::async_logger>(
        "speech", speech_sink, spdlog::thread_pool(),
        spdlog::async_overflow_policy::block);

    // No timestamp prefixes. We will bake the timestamp directly into the JSON.
    speech_logger->set_pattern("%v");
    speech_logger->set_level(spdlog::level::info);
    spdlog::register_logger(speech_logger);

    SPDLOG_INFO(
        "Logging online. Main to stderr, vomit to AT-SPI, telemetry to "
        "/tmp/unchain.speech.jsonl. The void is listening.");
}

auto setup_server(Concurrent::Queue<Unchain::Event>& event_queue) -> void {
    SPDLOG_INFO(
        "Spawning HTTP server thread. Abandon all hope, ye who enter here.");

    // Spin up a detached background thread.
    // We capture event_queue by reference because it lives forever in main()
    // anyway.
    std::thread([&event_queue]() {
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
                std::make_shared<Unchain::Server>(objectMapper, event_queue);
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
                "HTTP API is live on port 8123. Send payloads or don't. I "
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

auto event_dispatch(Unchain::State& state, Unchain::Event& event) -> void {
    using namespace Unchain;
    // std::visit is just a switch statement for variants.
    std::visit(
        event_overload{
            [&state](const SimulateClickFocusCommand& s) {
                SPDLOG_DEBUG(
                    "Command received: SimulateClickFocus. Button: {} "
                    "x_offset: {} y_offset: {}",
                    s.button, s.x_offset, s.y_offset);

                auto focus = state.get_current_focus();
                if (!focus) {
                    SPDLOG_ERROR(
                        "Nothing is focused in the ring buffer. What am I "
                        "supposed to click? The void?");
                    return;
                }

                auto bbox = state.get_bounding_box(*focus);
                if (!bbox) {
                    SPDLOG_ERROR(
                        "Application refused to drop coordinates. So toxic. "
                        "Aborting.");
                    return;
                }

                auto [cx, cy] = bbox->center();

                inject_pointer_click(state, cx + s.x_offset, cy + s.y_offset,
                                     s.button);
            },
            [&state](const SimulateClickXYCommand& s) {
                SPDLOG_DEBUG(
                    "Command received: SimulateClickXY. X: {}, Y: {}. Blindly "
                    "firing.",
                    s.x, s.y);

                // Directly inject without AT-SPI interrogation
                inject_pointer_event(state, s.x, s.y, s.button, s.is_press);
            },

            [&state](const QueryFocusRequest& s) {
                SPDLOG_DEBUG("Command received: QueryFocus. URL: {}.",
                             s.callback_url);
                // TODO: Query focus
            },
            [&state](GetBoundingBoxRequest& g) {
                SPDLOG_DEBUG("Command received: GetBoundingBox.");

                // 1. Get current focus from our ring buffer
                auto current_focus = state.get_current_focus();

                if (!current_focus) {
                    SPDLOG_ERROR(
                        "GetBoundingBox failed: No focus currently in cache.");
                    g.promise.set_value(std::nullopt);
                    return;
                }

                // 2. Synchronously interrogate D-Bus for the coordinates
                auto bbox = state.get_bounding_box(*current_focus);

                // 3. Fulfill the future so the web thread wakes up
                g.promise.set_value(bbox);
            },
            [&state](const SelectConfigCommand& s) {
                SPDLOG_DEBUG(
                    "Command received: SelectConfigCommand. Swapping to "
                    "profile: {}",
                    s.profile_key);
                state.config_manager.select_config(s.profile_key);
            },
            [&state](const Unchain::UpdateConfigCommand& u) {
                SPDLOG_DEBUG(
                    "Command received: UpdateConfigCommand. Ingesting payload "
                    "for profile: {}",
                    u.profile_key);
                state.config_manager.patch_config(u.profile_key, u.config_data);

                // If you are updating the currently active profile, you might
                // want to force a re-select so the active_config_ pointer
                // refreshes its state.
                state.config_manager.select_config(u.profile_key);
            },
            [&state](const SaveConfigCommand& s) {
                if (s.config_key.has_value()) {
                    SPDLOG_DEBUG(
                        "Command received: SaveConfigCommand. Sniping profile: "
                        "{}",
                        s.config_key.value());
                    state.config_manager.save_config_to_disk(
                        s.config_key.value());
                } else {
                    SPDLOG_DEBUG(
                        "Command received: SaveConfigCommand. Carpet bombing "
                        "all configs to disk.");
                    state.config_manager.save_all_configs_to_disk();
                }
            },
            [&state](const Unchain::TTSStartEvent& e) {
                SPDLOG_DEBUG(
                    "Event received: TTSStartEvent. The void has started "
                    "speaking. Msg ID: {}",
                    e.msg_id);
                // TODO: State machine tracking goes here eventually
            },
            [&state](const Unchain::TTSFinishedEvent& e) {
                SPDLOG_DEBUG(
                    "Event received: TTSFinishedEvent. The void is silent once "
                    "more. Msg ID: {}",
                    e.msg_id);
                // TODO: Trigger the next paragraph if we are in "Read All" mode
            },
            [&state](const Unchain::TTSCancelEvent& e) {
                SPDLOG_DEBUG(
                    "Event received: TTSCancelEvent. We violently shushed the "
                    "daemon. Msg ID: {}",
                    e.msg_id);
                // TODO: Clean up whatever buffer was interrupted
            }},
        event);
}

auto main() -> int {
    try {
        setup_logging();
        // get the event queue ready first
        auto event_queue = Concurrent::Queue<Unchain::Event>{};

        // spawn the server. runs on its own thread
        setup_server(event_queue);
        // This spins up the context, steals the AT-SPI address, and links
        // everything
        Unchain::State state(event_queue);

        // Block until GNOME / Niri actually grants us a virtual device
        state.wait_for_device();

        SPDLOG_INFO(
            " Main loop engaged. Sitting around waiting for things to break.");

        while (true) {
            // check for commands
            auto event = event_queue.try_pop();
            if (event) {
                event_dispatch(state, *event);
            }

            // Get the live array of file descriptors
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
            short query_revents =
                fds[static_cast<size_t>(
                        Unchain::State::PollIndex::AtSpiQueryBus)]
                    .revents;

            // --- 1. Handle Libei Events ---
            if (libei_revents & POLLIN) {
                ei_dispatch(state.ei_ctx);
                while (auto ei_ev = ei_get_event(state.ei_ctx)) {
                    ei_event_unref(ei_ev);
                }
            }

            // --- 2. Handle Session Bus Events (The Portal Dance residuals) ---
            if (session_revents & POLLIN) {
                while (sd_bus_process(state.session_bus, nullptr) > 0) {
                }
            }

            // --- 3. Handle AT-SPI Monitor Bus Events (The Wiretap) ---
            if (atspi_revents & POLLIN) {
                int process_res;
                while ((process_res =
                            sd_bus_process(state.atspi_bus, nullptr)) > 0) {
                }
                if (process_res < 0) {
                    SPDLOG_ERROR(
                        "sd_bus_process threw a catastrophic error: {}",
                        process_res);
                }
            }

            // --- 4. Handle AT-SPI Query Bus Events (The Keylogger RPC Trap)
            // ---
            if (query_revents & POLLIN) {
                int process_res;
                while ((process_res = sd_bus_process(state.atspi_bus_query,
                                                     nullptr)) > 0) {
                }
                if (process_res < 0) {
                    SPDLOG_ERROR(
                        "Query bus sd_bus_process crashed. Keylogger is "
                        "cooked: {}",
                        process_res);
                }
            }
        }  // end while (true)

    } catch (const std::exception& e) {
        SPDLOG_ERROR("Fatal termination: {}", e.what());
        return 1;
    }

    return 0;
}
