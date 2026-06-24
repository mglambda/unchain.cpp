#include "state.hpp"
#include <iostream>
#include <cstdlib>
#include <string>
#include <stdexcept>
#include <unistd.h>

namespace {

// We need a nasty little struct to pass state into our D-Bus signal callbacks
struct PortalState {
    bool signal_received = false;
    uint32_t response_code = 2; // Default to error/cancel
    std::string session_handle;
};

// The callback that triggers when the user clicks "Allow" or "Deny"
auto portal_response_handler(sd_bus_message *m, void *userdata, [[maybe_unused]] sd_bus_error *ret_error) -> int {
    auto *state = static_cast<PortalState*>(userdata);
    state->signal_received = true;

    // The Response signal signature is (ua{sv}) -> uint32 response, array of dicts
    uint32_t response;
    if (sd_bus_message_read(m, "u", &response) >= 0) {
        state->response_code = response;
    }

    // If it's the CreateSession response, we need to extract the session handle from the dict
    sd_bus_message_enter_container(m, 'a', "{sv}");
    while (sd_bus_message_enter_container(m, 'e', "sv") > 0) {
        const char *key;
        sd_bus_message_read(m, "s", &key);
        if (std::string(key) == "session_handle") {
            sd_bus_message_enter_container(m, 'v', "s");
            const char *handle;
            sd_bus_message_read(m, "s", &handle);
            state->session_handle = handle;
            sd_bus_message_exit_container(m);
        }
        sd_bus_message_skip(m, "v"); // Skip whatever else is in the variant
        sd_bus_message_exit_container(m);
    }
    sd_bus_message_exit_container(m);

    return 1; // Signal handled
}

// A helper to block the thread and pump the bus until the callback fires
auto wait_for_portal_signal(sd_bus *bus, PortalState &state) -> void {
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
    sd_bus_message *reply = nullptr;
    sd_bus_message *m = nullptr;
    sd_bus_slot *slot = nullptr;
    PortalState pstate;

    std::cout << "Initiating XDG Portal RemoteDesktop dance..." << std::endl;

// --- STEP 1: CreateSession ---
    sd_bus_message_new_method_call(bus, &m, "org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop",
                                   "org.freedesktop.portal.RemoteDesktop", "CreateSession");
    
    // The CORRECT way to send an a{sv} dictionary with a token so GNOME doesn't kill itself
    sd_bus_message_open_container(m, 'a', "{sv}");
    
    sd_bus_message_open_container(m, 'e', "sv");
    sd_bus_message_append(m, "s", "session_handle_token");
    sd_bus_message_open_container(m, 'v', "s");
    sd_bus_message_append(m, "s", "orca2ei_is_doomed"); // Literally can be any string
    sd_bus_message_close_container(m);
    sd_bus_message_close_container(m);

    sd_bus_message_close_container(m);

    if (sd_bus_call(bus, m, 0, &error, &reply) < 0) {
        std::cerr << "CreateSession failed: " << error.message << std::endl;
        sd_bus_error_free(&error);
        sd_bus_message_unref(m);
        return -1;
    }
    sd_bus_message_unref(m); // Don't leak the call message

    const char *request_path;
    sd_bus_message_read(reply, "o", &request_path);
    
    sd_bus_match_signal(bus, &slot, "org.freedesktop.portal.Desktop", request_path,
                        "org.freedesktop.portal.Request", "Response", portal_response_handler, &pstate);
    sd_bus_message_unref(reply);
    
    wait_for_portal_signal(bus, pstate);
    sd_bus_slot_unref(slot);

    if (pstate.response_code != 0 || pstate.session_handle.empty()) {
        std::cerr << "User rejected CreateSession or GNOME is broken." << std::endl;
        return -1;
    }

    std::cout << "Session created. Handle: " << pstate.session_handle << std::endl;

// --- STEP 2: SelectDevices ---
    pstate.signal_received = false; 
    
    sd_bus_message_new_method_call(bus, &m, "org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop",
                                   "org.freedesktop.portal.RemoteDesktop", "SelectDevices");
    sd_bus_message_append(m, "o", pstate.session_handle.c_str());
    
    // The options dictionary a{sv} containing the "types" key
    sd_bus_message_open_container(m, 'a', "{sv}"); // Open the array
    
    sd_bus_message_open_container(m, 'e', "sv"); // Open the dict entry
    sd_bus_message_append(m, "s", "types"); // The key
    
    sd_bus_message_open_container(m, 'v', "u"); // Open the variant (holding a uint32)
    sd_bus_message_append(m, "u", 2); // 2 = Pointer
    sd_bus_message_close_container(m); // Close variant 'v'
    
    sd_bus_message_close_container(m); // Close dict entry 'e'
    
    sd_bus_message_close_container(m); // Close array 'a'

    if (sd_bus_call(bus, m, 0, &error, &reply) < 0) {
        std::cerr << "SelectDevices failed: " << error.message << std::endl;
        sd_bus_error_free(&error);
        sd_bus_message_unref(m);
        return -1;
    }
    sd_bus_message_read(reply, "o", &request_path);
    sd_bus_match_signal(bus, &slot, "org.freedesktop.portal.Desktop", request_path,
                        "org.freedesktop.portal.Request", "Response", portal_response_handler, &pstate);
        
    sd_bus_message_unref(reply);
    sd_bus_message_unref(m);
    wait_for_portal_signal(bus, pstate);
    sd_bus_slot_unref(slot);

    if (pstate.response_code != 0) return -1;
	
    // --- STEP 3: Start ---
    pstate.signal_received = false;

    sd_bus_message_new_method_call(bus, &m, "org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop",
                                   "org.freedesktop.portal.RemoteDesktop", "Start");
    sd_bus_message_append(m, "o", pstate.session_handle.c_str());
    sd_bus_message_append(m, "s", ""); // parent_window (empty)
    
    sd_bus_message_open_container(m, 'a', "{sv}"); // Empty options
    sd_bus_message_close_container(m);

    std::cout << "Waiting for the user to click the pathetic GNOME popup..." << std::endl;
    if (sd_bus_call(bus, m, 0, &error, &reply) < 0) {
        std::cerr << "Start failed: " << error.message << std::endl;
        sd_bus_error_free(&error);
        sd_bus_message_unref(m);
        return -1;
    }
    sd_bus_message_read(reply, "o", &request_path);
    sd_bus_match_signal(bus, &slot, "org.freedesktop.portal.Desktop", request_path,
                        "org.freedesktop.portal.Request", "Response", portal_response_handler, &pstate);
    
    sd_bus_message_unref(reply);
    sd_bus_message_unref(m);
    wait_for_portal_signal(bus, pstate);
    sd_bus_slot_unref(slot);

    if (pstate.response_code != 0) return -1;

    // --- STEP 4: ConnectToEIS ---
    int ei_fd = -1;
    sd_bus_message_new_method_call(bus, &m, "org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop",
                                   "org.freedesktop.portal.RemoteDesktop", "ConnectToEIS");
    sd_bus_message_append(m, "o", pstate.session_handle.c_str());
    
    sd_bus_message_open_container(m, 'a', "{sv}"); // Empty options
    sd_bus_message_close_container(m);

    if (sd_bus_call(bus, m, 0, &error, &reply) >= 0) {
        sd_bus_message_read(reply, "h", &ei_fd);
        ei_fd = dup(ei_fd); // Don't let sd_bus destroy our FD
    } else {
        std::cerr << "ConnectToEIS failed: " << error.message << std::endl;
        sd_bus_error_free(&error);
    }

    if (reply) sd_bus_message_unref(reply);
    sd_bus_message_unref(m);

    return ei_fd;
}
	

} // End anonymous namespace


// --- Your Actual Constructor ---

State::State() {
    ei_ctx = ei_new_sender(nullptr);
    if (!ei_ctx) throw std::runtime_error("Failed to allocate libei context.");

    if (sd_bus_default_user(&session_bus) < 0) {
        ei_unref(ei_ctx); 
        throw std::runtime_error("Failed to connect to DBus.");
    }

    const char* socket_path = std::getenv("LIBEI_SOCKET");
    
    if (socket_path) {
        std::cout << "Niri detected. Skipping the portal garbage." << std::endl;
        if (ei_setup_backend_socket(ei_ctx, socket_path) < 0) {
            sd_bus_flush_close_unref(session_bus);
            ei_unref(ei_ctx);
            throw std::runtime_error("Failed to connect to the libei socket.");
        }
    } else {
        std::cout << "No socket. GNOME mode engaged." << std::endl;
        int fd = xdg_desktop_handshake(session_bus); 
        
        if (fd < 0) {
            sd_bus_flush_close_unref(session_bus);
            ei_unref(ei_ctx);
            throw std::runtime_error("Portal handshake failed. Rip.");
        }
        
        if (ei_setup_backend_fd(ei_ctx, fd) < 0) {
            close(fd);
            sd_bus_flush_close_unref(session_bus);
            ei_unref(ei_ctx);
            throw std::runtime_error("Failed to setup libei with portal FD.");
        }
    }
}

// Move semantics because C++ demands manual labor
State::State(State&& other) noexcept {
    ei_ctx = other.ei_ctx;
    pointer_device = other.pointer_device;
    session_bus = other.session_bus;

    other.ei_ctx = nullptr;
    other.pointer_device = nullptr;
    other.session_bus = nullptr;
}

State::~State() {
    if (pointer_device) ei_device_unref(pointer_device);
    if (ei_ctx) ei_unref(ei_ctx);
    if (session_bus) sd_bus_flush_close_unref(session_bus);
}


// Move Assignment Operator with trailing return type
auto State::operator=(State&& other) noexcept -> State& {
    if (this != &other) {
        if (pointer_device) ei_device_unref(pointer_device);
        if (ei_ctx) ei_unref(ei_ctx);
        if (session_bus) sd_bus_flush_close_unref(session_bus);

        ei_ctx = other.ei_ctx;
        pointer_device = other.pointer_device;
        session_bus = other.session_bus;

        other.ei_ctx = nullptr;
        other.pointer_device = nullptr;
        other.session_bus = nullptr;
    }
    return *this;
}

// The Array Generator
auto State::get_poll_fds() const -> std::array<struct pollfd, 3> {
    std::array<struct pollfd, 3> fds{};
    
    auto libei_idx = static_cast<size_t>(PollIndex::Libei);
    auto dbus_idx = static_cast<size_t>(PollIndex::SessionBus);

    fds[libei_idx].fd = ei_get_fd(ei_ctx);
    fds[libei_idx].events = POLLIN;

    fds[dbus_idx].fd = sd_bus_get_fd(session_bus);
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

