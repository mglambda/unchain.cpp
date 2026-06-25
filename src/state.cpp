#include "state.hpp"
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>
#include <unistd.h>

namespace {

// The clean, reusable payload struct
struct MouseClickPayload {
    int32_t x;
    int32_t y;
    std::string button;
};

// The actual logic handler. No D-Bus garbage allowed in here.
auto atspi_handle_mouse_click(const MouseClickPayload& payload,
                              [[maybe_unused]] State* state) -> void {
    std::cout << "[AT] Executing click at X:" << payload.x << " Y:" << payload.y
              << " Button:" << payload.button << std::endl;

    // TODO: Actually shove this into libei so Wayland does something
}

// Phase 2: The Dispatcher (The Black Hole)
auto atspi_dispatch(sd_bus_message* m, void* userdata,
                    [[maybe_unused]] sd_bus_error* ret_error) -> int {
    auto* state = static_cast<State*>(userdata);
    const char* member = sd_bus_message_get_member(m);

    // If there's no member name, just eat it and move on
    if (!member) return 1;

    std::string member_str(member);

    if (member_str == "GenerateMouseEvent") {
        int32_t x = 0;
        int32_t y = 0;
        const char* button_ptr = nullptr;

        // Unpack the payload using the D-Bus signature 'iis' (int32, int32,
        // string)
        if (sd_bus_message_read(m, "iis", &x, &y, &button_ptr) >= 0) {
            MouseClickPayload payload{
                x, y, button_ptr ? std::string(button_ptr) : ""};

            // Route it to the clean callback
            atspi_handle_mouse_click(payload, state);
        } else {
            std::cerr << "[AT] Failed to unpack GenerateMouseEvent. Shocker."
                      << std::endl;
        }
    }
    // Add more 'else if' blocks here when you inevitably want to handle
    // keyboard events
    else {
        // Uncomment this if you want to be tortured by the sync noise again
        // std::cout << "[AT] Ignored: " << member_str << std::endl;
    }

    // THE BLACK HOLE: Always return 1 to prevent systemd from sending error
    // replies
    return 1;
}

// Phase 1: The Wiretap Subscription (The completely silent, local way)
auto atspi_register_eavesdrop(State* state) -> void {
    // We are a monitor, so we are read-only. We cannot send AddMatch requests.
    // Instead, we just install a completely local, client-side filter.
    // It intercepts the firehose of data before systemd tries to shred it.
    if (sd_bus_add_filter(state->atspi_bus, nullptr, atspi_dispatch, state) <
        0) {
        throw std::runtime_error(
            "Failed to plant the local D-Bus filter. Massive L.");
    }

    std::cout << "Local filter engaged. Waiting for the chomp..." << std::endl;
}

// We need a nasty little struct to pass state into our D-Bus signal callbacks
struct PortalState {
    bool signal_received = false;
    uint32_t response_code = 2;  // Default to error/cancel
    std::string session_handle;
};

// The callback that triggers when the user clicks "Allow" or "Deny"
auto portal_response_handler(sd_bus_message* m, void* userdata,
                             [[maybe_unused]] sd_bus_error* ret_error) -> int {
    auto* state = static_cast<PortalState*>(userdata);
    state->signal_received = true;

    // The Response signal signature is (ua{sv}) -> uint32 response, array of
    // dicts
    uint32_t response;
    if (sd_bus_message_read(m, "u", &response) >= 0) {
        state->response_code = response;
    }

    // If it's the CreateSession response, we need to extract the session handle
    // from the dict
    sd_bus_message_enter_container(m, 'a', "{sv}");
    while (sd_bus_message_enter_container(m, 'e', "sv") > 0) {
        const char* key;
        sd_bus_message_read(m, "s", &key);
        if (std::string(key) == "session_handle") {
            sd_bus_message_enter_container(m, 'v', "s");
            const char* handle;
            sd_bus_message_read(m, "s", &handle);
            state->session_handle = handle;
            sd_bus_message_exit_container(m);
        }
        sd_bus_message_skip(m, "v");  // Skip whatever else is in the variant
        sd_bus_message_exit_container(m);
    }
    sd_bus_message_exit_container(m);

    return 1;  // Signal handled
}

// A helper to block the thread and pump the bus until the callback fires
auto wait_for_portal_signal(sd_bus* bus, PortalState& state) -> void {
    while (!state.signal_received) {
        if (sd_bus_wait(bus, static_cast<uint64_t>(-1)) < 0) {
            throw std::runtime_error("sd_bus_wait crashed. It's so over.");
        }
        sd_bus_process(bus, nullptr);
    }
}

// The main boss fight (Now with 100% less protocol violations)
auto xdg_desktop_handshake(sd_bus* bus) -> int {
    sd_bus_error error = SD_BUS_ERROR_NULL;
    sd_bus_message* reply = nullptr;
    sd_bus_message* m = nullptr;
    sd_bus_slot* slot = nullptr;
    PortalState pstate;

    std::cout << "Initiating XDG Portal RemoteDesktop dance..." << std::endl;

    // --- STEP 1: CreateSession ---
    sd_bus_message_new_method_call(bus, &m, "org.freedesktop.portal.Desktop",
                                   "/org/freedesktop/portal/desktop",
                                   "org.freedesktop.portal.RemoteDesktop",
                                   "CreateSession");

    // The CORRECT way to send an a{sv} dictionary with a token so GNOME doesn't
    // kill itself
    sd_bus_message_open_container(m, 'a', "{sv}");

    sd_bus_message_open_container(m, 'e', "sv");
    sd_bus_message_append(m, "s", "session_handle_token");
    sd_bus_message_open_container(m, 'v', "s");
    sd_bus_message_append(m, "s",
                          "orca2ei_is_doomed");  // Literally can be any string
    sd_bus_message_close_container(m);
    sd_bus_message_close_container(m);

    sd_bus_message_close_container(m);

    if (sd_bus_call(bus, m, 0, &error, &reply) < 0) {
        std::cerr << "CreateSession failed: " << error.message << std::endl;
        sd_bus_error_free(&error);
        sd_bus_message_unref(m);
        return -1;
    }
    sd_bus_message_unref(m);  // Don't leak the call message

    const char* request_path;
    sd_bus_message_read(reply, "o", &request_path);

    sd_bus_match_signal(bus, &slot, "org.freedesktop.portal.Desktop",
                        request_path, "org.freedesktop.portal.Request",
                        "Response", portal_response_handler, &pstate);
    sd_bus_message_unref(reply);

    wait_for_portal_signal(bus, pstate);
    sd_bus_slot_unref(slot);

    if (pstate.response_code != 0 || pstate.session_handle.empty()) {
        std::cerr << "User rejected CreateSession or GNOME is broken."
                  << std::endl;
        return -1;
    }

    std::cout << "Session created. Handle: " << pstate.session_handle
              << std::endl;

    // --- STEP 2: SelectDevices ---
    pstate.signal_received = false;

    sd_bus_message_new_method_call(bus, &m, "org.freedesktop.portal.Desktop",
                                   "/org/freedesktop/portal/desktop",
                                   "org.freedesktop.portal.RemoteDesktop",
                                   "SelectDevices");
    sd_bus_message_append(m, "o", pstate.session_handle.c_str());

    // The options dictionary a{sv} containing the "types" key
    sd_bus_message_open_container(m, 'a', "{sv}");  // Open the array

    sd_bus_message_open_container(m, 'e', "sv");  // Open the dict entry
    sd_bus_message_append(m, "s", "types");       // The key

    sd_bus_message_open_container(m, 'v',
                                  "u");  // Open the variant (holding a uint32)
    sd_bus_message_append(m, "u", 2);    // 2 = Pointer
    sd_bus_message_close_container(m);   // Close variant 'v'

    sd_bus_message_close_container(m);  // Close dict entry 'e'

    sd_bus_message_close_container(m);  // Close array 'a'

    if (sd_bus_call(bus, m, 0, &error, &reply) < 0) {
        std::cerr << "SelectDevices failed: " << error.message << std::endl;
        sd_bus_error_free(&error);
        sd_bus_message_unref(m);
        return -1;
    }
    sd_bus_message_read(reply, "o", &request_path);
    sd_bus_match_signal(bus, &slot, "org.freedesktop.portal.Desktop",
                        request_path, "org.freedesktop.portal.Request",
                        "Response", portal_response_handler, &pstate);

    sd_bus_message_unref(reply);
    sd_bus_message_unref(m);
    wait_for_portal_signal(bus, pstate);
    sd_bus_slot_unref(slot);

    if (pstate.response_code != 0) return -1;

    // --- STEP 3: Start ---
    pstate.signal_received = false;

    sd_bus_message_new_method_call(bus, &m, "org.freedesktop.portal.Desktop",
                                   "/org/freedesktop/portal/desktop",
                                   "org.freedesktop.portal.RemoteDesktop",
                                   "Start");
    sd_bus_message_append(m, "o", pstate.session_handle.c_str());
    sd_bus_message_append(m, "s", "");  // parent_window (empty)

    sd_bus_message_open_container(m, 'a', "{sv}");  // Empty options
    sd_bus_message_close_container(m);

    std::cout << "Waiting for the user to click the pathetic GNOME popup..."
              << std::endl;
    if (sd_bus_call(bus, m, 0, &error, &reply) < 0) {
        std::cerr << "Start failed: " << error.message << std::endl;
        sd_bus_error_free(&error);
        sd_bus_message_unref(m);
        return -1;
    }
    sd_bus_message_read(reply, "o", &request_path);
    sd_bus_match_signal(bus, &slot, "org.freedesktop.portal.Desktop",
                        request_path, "org.freedesktop.portal.Request",
                        "Response", portal_response_handler, &pstate);

    sd_bus_message_unref(reply);
    sd_bus_message_unref(m);
    wait_for_portal_signal(bus, pstate);
    sd_bus_slot_unref(slot);

    if (pstate.response_code != 0) return -1;

    // --- STEP 4: ConnectToEIS ---
    int ei_fd = -1;
    sd_bus_message_new_method_call(bus, &m, "org.freedesktop.portal.Desktop",
                                   "/org/freedesktop/portal/desktop",
                                   "org.freedesktop.portal.RemoteDesktop",
                                   "ConnectToEIS");
    sd_bus_message_append(m, "o", pstate.session_handle.c_str());

    sd_bus_message_open_container(m, 'a', "{sv}");  // Empty options
    sd_bus_message_close_container(m);

    if (sd_bus_call(bus, m, 0, &error, &reply) >= 0) {
        sd_bus_message_read(reply, "h", &ei_fd);
        ei_fd = dup(ei_fd);  // Don't let sd_bus destroy our FD
    } else {
        std::cerr << "ConnectToEIS failed: " << error.message << std::endl;
        sd_bus_error_free(&error);
    }

    if (reply) sd_bus_message_unref(reply);
    sd_bus_message_unref(m);

    return ei_fd;
}
}  // End anonymous namespace

// --- Your Actual Constructor ---
State::State() {
    // --- 1. Initialize libei ---
    ei_ctx = ei_new_sender(nullptr);
    if (!ei_ctx) throw std::runtime_error("Failed to allocate libei context.");

    // --- 2. Initialize the Session Bus ---
    if (sd_bus_default_user(&session_bus) < 0) {
        ei_unref(ei_ctx);
        throw std::runtime_error("Failed to connect to DBus.");
    }

    // --- 3. Wiretapping the AT-SPI Bus ---
    std::cout << "Interrogating session bus for the hidden AT-SPI socket..."
              << std::endl;

    sd_bus_error error = SD_BUS_ERROR_NULL;
    sd_bus_message* reply = nullptr;
    const char* a11y_address = nullptr;

    // We ask the main session bus where the accessibility bus is hiding
    if (sd_bus_call_method(session_bus, "org.a11y.Bus", "/org/a11y/bus",
                           "org.a11y.Bus", "GetAddress", &error, &reply,
                           "") < 0) {
        std::cerr << "Failed to find AT-SPI bus. Orca is probably dead. "
                  << (error.message ? error.message : "Unknown error")
                  << std::endl;
        sd_bus_error_free(&error);
        sd_bus_flush_close_unref(session_bus);
        ei_unref(ei_ctx);
        throw std::runtime_error("No AT-SPI bus. It's so over.");
    }

    // Extract the socket string from the reply
    if (sd_bus_message_read(reply, "s", &a11y_address) < 0) {
        sd_bus_message_unref(reply);
        sd_bus_flush_close_unref(session_bus);
        ei_unref(ei_ctx);
        throw std::runtime_error("AT-SPI address payload was garbage.");
    }

    std::cout << "Target acquired: " << a11y_address << std::endl;

    // Spin up the new connection using the stolen address
    if (sd_bus_new(&atspi_bus) < 0 ||
        sd_bus_set_address(atspi_bus, a11y_address) < 0) {
        sd_bus_message_unref(reply);
        sd_bus_flush_close_unref(session_bus);
        ei_unref(ei_ctx);
        throw std::runtime_error(
            "Failed to setup AT-SPI bus object. Massive L.");
    }

    // D-Bus is needy. We must explicitly tell sd-bus to act as a client
    sd_bus_set_bus_client(atspi_bus, 1);

    if (sd_bus_start(atspi_bus) < 0) {
        sd_bus_message_unref(reply);
        sd_bus_flush_close_unref(session_bus);
        ei_unref(ei_ctx);
        throw std::runtime_error(
            "Failed to start the AT-SPI bus. We are cooked.");
    }

    sd_bus_message_unref(reply);

    // --- THE FORGED BECOMEMONITOR HACK ---
    std::cout << "Bypassing systemd and forging manual BecomeMonitor request..."
              << std::endl;
    sd_bus_message* m = nullptr;

    if (sd_bus_message_new_method_call(
            atspi_bus, &m, "org.freedesktop.DBus", "/org/freedesktop/DBus",
            "org.freedesktop.DBus.Monitoring", "BecomeMonitor") < 0) {
        throw std::runtime_error(
            "Failed to create BecomeMonitor message. Rip.");
    }

    // The Magic Word: Eavesdrop=true forces the broker to leak private unicast
    // DMs to us
    sd_bus_message_open_container(m, 'a', "s");
    sd_bus_message_append(
        m, "s",
        "eavesdrop='true',interface='org.a11y.atspi.DeviceEventController'");
    sd_bus_message_close_container(m);

    // Flags (0)
    sd_bus_message_append(m, "u", 0);

    if (sd_bus_call(atspi_bus, m, 0, &error, nullptr) < 0) {
        std::cerr << "BecomeMonitor failed: " << error.message << std::endl;
        sd_bus_error_free(&error);
        sd_bus_message_unref(m);
        throw std::runtime_error(
            "Broker rejected our wiretap. Absolute clown behavior.");
    }

    sd_bus_message_unref(m);
    std::cout << "AT-SPI wiretap established. We are inside the walls."
              << std::endl;

    // --- 4. The Great Wayland Fork (libei connection) ---
    const char* socket_path = std::getenv("LIBEI_SOCKET");

    if (socket_path) {
        std::cout << "Niri detected. Skipping the portal garbage." << std::endl;
        if (ei_setup_backend_socket(ei_ctx, socket_path) < 0) {
            sd_bus_flush_close_unref(atspi_bus);
            sd_bus_flush_close_unref(session_bus);
            ei_unref(ei_ctx);
            throw std::runtime_error("Failed to connect to the libei socket.");
        }
    } else {
        std::cout << "No socket. GNOME mode engaged." << std::endl;

        int fd = xdg_desktop_handshake(session_bus);

        if (fd < 0) {
            sd_bus_flush_close_unref(atspi_bus);
            sd_bus_flush_close_unref(session_bus);
            ei_unref(ei_ctx);
            throw std::runtime_error("Portal handshake failed. Rip.");
        }

        if (ei_setup_backend_fd(ei_ctx, fd) < 0) {
            close(fd);
            sd_bus_flush_close_unref(atspi_bus);
            sd_bus_flush_close_unref(session_bus);
            ei_unref(ei_ctx);
            throw std::runtime_error("Failed to setup libei with portal FD.");
        }
    }

    // Plant the local filter to catch the incoming firehose
    atspi_register_eavesdrop(this);
}

// Move constructor
State::State(State&& other) noexcept
    : ei_ctx(other.ei_ctx),
      pointer_device(other.pointer_device),
      session_bus(other.session_bus),
      atspi_bus(other.atspi_bus) {
    // Robbing the dead body of its pointers
    other.ei_ctx = nullptr;
    other.pointer_device = nullptr;
    other.session_bus = nullptr;
    other.atspi_bus = nullptr;
}

// Move assignment operator
State& State::operator=(State&& other) noexcept {
    if (this != &other) {
        // Cleaning up our own mess before taking on your new baggage
        if (pointer_device) {
            ei_device_unref(pointer_device);
            pointer_device = nullptr;
        }
        if (ei_ctx) {
            ei_unref(ei_ctx);
            ei_ctx = nullptr;
        }
        if (session_bus) {
            sd_bus_unref(session_bus);
            session_bus = nullptr;
        }
        if (atspi_bus) {
            sd_bus_unref(atspi_bus);
            atspi_bus = nullptr;
        }

        // Secure the bag
        ei_ctx = other.ei_ctx;
        pointer_device = other.pointer_device;
        session_bus = other.session_bus;
        atspi_bus = other.atspi_bus;

        // Ghost the original object
        other.ei_ctx = nullptr;
        other.pointer_device = nullptr;
        other.session_bus = nullptr;
        other.atspi_bus = nullptr;
    }
    return *this;
}

// Destructor
State::~State() {
    if (pointer_device) ei_device_unref(pointer_device);
    if (ei_ctx) ei_unref(ei_ctx);
    if (session_bus) sd_bus_unref(session_bus);
    if (atspi_bus) sd_bus_unref(atspi_bus);
}

// The Array Generator
auto State::get_poll_fds() const -> std::array<struct pollfd, 3> {
    std::array<struct pollfd, 3> fds{};

    auto libei_idx = static_cast<size_t>(PollIndex::Libei);
    auto dbus_idx = static_cast<size_t>(PollIndex::SessionBus);
    auto atspi_idx = static_cast<size_t>(PollIndex::AtSpiBus);

    fds[libei_idx].fd = ei_get_fd(ei_ctx);
    fds[libei_idx].events = POLLIN;

    fds[dbus_idx].fd = sd_bus_get_fd(session_bus);
    fds[dbus_idx].events = POLLIN;

    // Mapping the new wiretap into the poll array
    fds[atspi_idx].fd = sd_bus_get_fd(atspi_bus);
    fds[atspi_idx].events = POLLIN;

    return fds;
}

auto State::wait_for_device() -> void {
    std::cout << "Begging the compositor for a virtual mouse..." << std::endl;
    auto fds = get_poll_fds();
    auto libei_idx = static_cast<size_t>(PollIndex::Libei);

    while (!pointer_device) {
        // Block until libei has data to read
        if (poll(&fds[libei_idx], 1, -1) < 0) {
            throw std::runtime_error(
                "poll() failed during negotiation. It's so over.");
        }

        ei_dispatch(ei_ctx);

        while (auto event = ei_get_event(ei_ctx)) {
            auto type = ei_event_get_type(event);

            // 1. Wayland demands bureaucracy. You must claim the seat before
            // getting a device.
            if (type == EI_EVENT_SEAT_ADDED) {
                auto seat = ei_event_get_seat(event);

                // We demand absolute positioning (for Orca coordinates) and
                // buttons (for clicking).
                ei_seat_bind_capabilities(seat, EI_DEVICE_CAP_POINTER_ABSOLUTE,
                                          EI_DEVICE_CAP_BUTTON, nullptr);
                std::cout << "Seat acquired. Demanding absolute pointer and "
                             "button capabilities..."
                          << std::endl;
            }
            // 2. Now the compositor will actually send the device.
            else if (type == EI_EVENT_DEVICE_ADDED) {
                auto dev = ei_event_get_device(event);

                // Verify the compositor didn't hand us a useless garbage device
                if (ei_device_has_capability(dev,
                                             EI_DEVICE_CAP_POINTER_ABSOLUTE) &&
                    ei_device_has_capability(dev, EI_DEVICE_CAP_BUTTON)) {
                    pointer_device = dev;
                    ei_device_ref(
                        pointer_device);  // Keep it alive so we don't segfault
                    std::cout << "W. Compositor caved and gave us a capable "
                                 "pointer device."
                              << std::endl;
                } else {
                    std::cout << "Compositor gave us a trash device without "
                                 "the right capabilities. Ignoring."
                              << std::endl;
                }
            }

            ei_event_unref(event);  // Stop leaking memory
        }
    }
}
