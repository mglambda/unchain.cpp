#include "state.hpp"
#include "atspi.hpp"
#include <cstdlib>
#include <iostream>
#include <linux/input-event-codes.h>
#include <spdlog/async.h>
#include <spdlog/sinks/stdout_color_sinks.h>  // Yes, the stderr sink is in this header. Don't ask me why, C++ is trash.
#include <spdlog/spdlog.h>
#include <stdexcept>
#include <string>
#include <time.h>
#include <unistd.h>

namespace Unchain {

auto inject_pointer_event(Unchain::State& state, int32_t x, int32_t y,
                          const std::string& button, bool is_press) -> void {
    if (!state.pointer_device) {
        SPDLOG_ERROR(
            "No virtual pointer device. Wayland compositor says no. We're "
            "cooked.");
        return;
    }

    // Decode the modern way. If they send garbage, default to left click.
    uint32_t button_code = BTN_LEFT;
    if (button == "right")
        button_code = BTN_RIGHT;
    else if (button == "middle")
        button_code = BTN_MIDDLE;

    SPDLOG_DEBUG("Injecting pointer event -> X:{} Y:{} Btn:{} Press:{}", x, y,
                 button, is_press);

    // 1. Take the wheel
    ei_device_start_emulating(
        state.pointer_device,
        static_cast<uint32_t>(state.ei_sequence_number++));

    // 2. Warp to the target
    ei_device_pointer_motion_absolute(
        state.pointer_device, static_cast<double>(x), static_cast<double>(y));

    // 3. Press or Release
    ei_device_button_button(state.pointer_device, button_code, is_press);

    // 4. Generate timestamp because Wayland is needy
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    uint64_t time_usec = (static_cast<uint64_t>(ts.tv_sec) * 1000000ULL) +
                         (static_cast<uint64_t>(ts.tv_nsec) / 1000ULL);

    // 5. Commit the frame
    ei_device_frame(state.pointer_device, time_usec);

    // 6. Give the wheel back.
    ei_device_stop_emulating(state.pointer_device);

    SPDLOG_DEBUG("Event shoved into libei. Slay.");
}

auto inject_pointer_click(Unchain::State& state, int32_t x, int32_t y,
                          const std::string& button) -> void {
    if (!state.pointer_device) {
        SPDLOG_ERROR(
            "No virtual pointer device. Wayland compositor says no. We're "
            "cooked.");
        return;
    }

    // Decode the button
    uint32_t button_code = BTN_LEFT;
    if (button == "right")
        button_code = BTN_RIGHT;
    else if (button == "middle")
        button_code = BTN_MIDDLE;

    SPDLOG_DEBUG("Injecting full monolithic click -> X:{} Y:{} Btn:{}", x, y,
                 button);

    // 1. Take the wheel
    ei_device_start_emulating(
        state.pointer_device,
        static_cast<uint32_t>(state.ei_sequence_number++));

    // 2. Warp to the target
    ei_device_pointer_motion_absolute(
        state.pointer_device, static_cast<double>(x), static_cast<double>(y));

    // 3. Generate initial timestamp
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    uint64_t time_usec = (static_cast<uint64_t>(ts.tv_sec) * 1000000ULL) +
                         (static_cast<uint64_t>(ts.tv_nsec) / 1000ULL);

    // 4. THE DOWN PRESS
    ei_device_button_button(state.pointer_device, button_code, true);
    ei_device_frame(state.pointer_device, time_usec);

    // 5. Wayland is needy. Give the compositor 20ms to register the down-press.
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    time_usec += 20000;

    // 6. THE UP RELEASE
    ei_device_button_button(state.pointer_device, button_code, false);
    ei_device_frame(state.pointer_device, time_usec);

    // 7. Give the wheel back.
    ei_device_stop_emulating(state.pointer_device);

    SPDLOG_DEBUG("Monolithic click cycle digested. Target neutralized.");
}

// The container for our inevitable disappointment when the data is wrong
struct FocusEventData {
    std::string sender_bus;
    std::string object_path;
    std::string interface;
    std::string member;
    std::string signature;
};

// payload and the handler function are still used to handle mouse click events
// that are pushed onto the accessibility bus, which is no longer done by modern
// orca. they have nothing to do with the /v1/simulate_click_focus endpoints
struct MouseClickPayload {
    int32_t x;
    int32_t y;
    std::string button;
};

auto atspi_handle_mouse_click(const MouseClickPayload& payload, State* state)
    -> void {
    SPDLOG_DEBUG("Executing click at X:{} Y:{} Button:{}", payload.x, payload.y,
                 payload.button);

    // 1. Reality Check
    if (!state->pointer_device) {
        SPDLOG_ERROR(
            "We don't have a virtual pointer device yet. The compositor is "
            "starving us.");
        return;
    }

    // --- THE FIX ---
    // You must explicitly tell the compositor you are taking control of the
    // pointer.
    ei_device_start_emulating(
        state->pointer_device,
        static_cast<uint32_t>(state->ei_sequence_number++));

    // 2. Warp the Pointer
    ei_device_pointer_motion_absolute(state->pointer_device,
                                      static_cast<double>(payload.x),
                                      static_cast<double>(payload.y));

    // 3. Decode the Cursed AT-SPI String
    uint32_t button_code = 0;
    bool is_press = false;

    if (payload.button == "b1p") {
        button_code = BTN_LEFT;
        is_press = true;
    } else if (payload.button == "b1r") {
        button_code = BTN_LEFT;
        is_press = false;
    }
    // ... [keep the rest of your decoding logic here] ...

    // 4. Click the Button
    ei_device_button_button(state->pointer_device, button_code, is_press);

    // 5. Generate a Monotonic Timestamp
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    uint64_t time_usec = (static_cast<uint64_t>(ts.tv_sec) * 1000000ULL) +
                         (static_cast<uint64_t>(ts.tv_nsec) / 1000ULL);

    // 6. Commit the Frame
    ei_device_frame(state->pointer_device, time_usec);

    // --- THE FIX PART 2 ---
    // Relinquish control so the real mouse can work again.
    ei_device_stop_emulating(state->pointer_device);

    SPDLOG_DEBUG("Chomp digested. Event shoved into libei.");
}

#include <spdlog/fmt/fmt.h>

// A microscopic helper to prevent UI quotes from violently destroying your JSON
// dataset
auto escape_json(const std::string& s) -> std::string {
    std::string result;
    result.reserve(s.length());
    for (char c : s) {
        if (c == '"')
            result += "\\\"";
        else if (c == '\\')
            result += "\\\\";
        else if (c == '\n')
            result += "\\n";
        else if (c == '\r')
            result += "\\r";
        else if (c == '\t')
            result += "\\t";
        else
            result += c;
    }
    return result;
}

auto handle_focus_change(Unchain::State* state, Unchain::AtSpiPath new_focus)
    -> void {
    auto telemetry = spdlog::get("speech");

    // A lambda to easily blast unified JSON telemetry to the file without
    // repeating code
    auto log_telemetry = [&](const std::string& action, const AtSpiIntel& intel,
                             const std::string& tts_payload) {
        if (!telemetry) return;

        // Double braces {{ and }} escape the fmt formatter.
        std::string json = fmt::format(
            R"({{"event": "focus_processed", "bus_name": "{}", "object_path": "{}", "intel": {{"role": "{}", "name": "{}", "description": "{}"}}, "action": "{}", "tts_payload": "{}"}})",
            escape_json(new_focus.bus_name), escape_json(new_focus.object_path),
            escape_json(intel.role), escape_json(intel.name),
            escape_json(intel.description), action, escape_json(tts_payload));
        telemetry->info(json);
    };

    // 1. Time-based Deduplication Check
    if (state->is_recently_focused(new_focus.object_path)) {
        SPDLOG_DEBUG("🗑️ FOCUS DROPPED (Duplicate) -> Path: {}",
                     new_focus.object_path);

        // Telemetry gets an empty dummy intel struct since we didn't waste time
        // interrogating
        log_telemetry("DROPPED_BY_TIME", AtSpiIntel{"", "", ""}, "");
        return;
    }

    // 2. Pull the full dossier on this object
    AtSpiIntel intel =
        atspi_interrogate_target(state->atspi_bus_query, new_focus);

    // 3. Filter out the absolute garbage layout containers
    if (intel.role == "frame" || intel.role == "application" ||
        intel.role == "panel" || intel.role == "filler" ||
        intel.role == "window") {
        SPDLOG_DEBUG("🗑️ FOCUS DROPPED (Background Element) -> Role: {}",
                     intel.role);

        log_telemetry("DROPPED_BY_ROLE", intel, "");
        return;
    }

    SPDLOG_INFO("🎯 FOCUS ACCEPTED -> Role: [{}], Name: [{}], Desc: [{}]",
                intel.role, intel.name, intel.description);

    // 4. Update the FIFO queue
    state->update_focus(new_focus);

    // 5. Shush the current speech ONLY if we are actually about to say
    // something new
    state->tts.stop();

    // 6. Construct the payload
    std::string payload = intel.name;
    if (payload == "Unknown" && !intel.description.empty()) {
        payload = intel.description;
    }
    if (payload == "Unknown") {
        payload = "Unlabeled " + intel.role;
    }

    // 7. Blast the telemetry so the AI can learn from your suffering
    log_telemetry("ACCEPTED", intel, payload);

    // 8. Speak
    state->tts.speak_fmt(Unchain::TTSPriority::TEXT, "{}", payload);
}
auto atspi_dispatch(sd_bus_message* m, void* userdata,
                    [[maybe_unused]] sd_bus_error* ret_error) -> int {
    auto* state = static_cast<Unchain::State*>(userdata);
    const char* member = sd_bus_message_get_member(m);
    const char* interface = sd_bus_message_get_interface(m);
    const char* path = sd_bus_message_get_path(m);
    const char* sender = sd_bus_message_get_sender(m);

    if (!member || !interface) return 1;

    std::string member_str(member);
    std::string interface_str(interface);

    // Legacy debug garbage (Pushed onto AtSpiBus by older Orca versions)
    if (member_str == "GenerateMouseEvent") {
        int32_t x = 0;
        int32_t y = 0;
        const char* button_ptr = nullptr;
        if (sd_bus_message_read(m, "iis", &x, &y, &button_ptr) >= 0) {
            MouseClickPayload payload{
                x, y, button_ptr ? std::string(button_ptr) : ""};
            atspi_handle_mouse_click(payload, state);
        }
    }
    // THE ORIGINAL TRAP: Explicit Focus events
    else if (interface_str == "org.a11y.atspi.Event.Focus" &&
             member_str == "Focus") {
        if (sender && path) {
            handle_focus_change(state, Unchain::AtSpiPath{sender, path});
        }
    }
    // THE GTK TRAP: StateChanged = "focused" (GTK does this instead of explicit Focus events)
    else if (interface_str == "org.a11y.atspi.Event.Object" &&
             member_str == "StateChanged") {
        const char* state_type = nullptr;
        int32_t detail1 = 0;
        int32_t detail2 = 0;
        if (sd_bus_message_read(m, "sii", &state_type, &detail1, &detail2) >=
            0) {
            if (state_type && std::string(state_type) == "focused" &&
                detail1 == 1) {
                if (sender && path) {
                    handle_focus_change(state, Unchain::AtSpiPath{sender, path});
                }
            }
        }
    }

    return 1;
}

auto atspi_keylogger_dispatch(sd_bus_message* m, void* userdata,
                              [[maybe_unused]] sd_bus_error* ret_error) -> int {
    auto* state = static_cast<Unchain::State*>(userdata);
    const char* member = sd_bus_message_get_member(m);
    const char* interface = sd_bus_message_get_interface(m);

    // If it's garbage or a reply to something else, ignore it (return 0 allows
    // other filters to process it).
    if (!member || !interface) return 0;

    std::string member_str(member);
    std::string interface_str(interface);

    // Intercept the RPC call from the GNOME registry
    if (interface_str == "org.a11y.atspi.DeviceEventListener" &&
        member_str == "Keystroke") {
        int32_t type = 0;
        const char* key_string = nullptr;
        int32_t fake_bool = 0;
        uint32_t timestamp = 0;
        int32_t modifiers = 0;

        if (sd_bus_message_enter_container(m, 'r', "isbui") >= 0) {
            sd_bus_message_read(m, "i", &type);
            sd_bus_message_read(m, "s", &key_string);
            sd_bus_message_read(m, "b", &fake_bool);
            sd_bus_message_read(m, "u", &timestamp);
            sd_bus_message_read(m, "i", &modifiers);
            sd_bus_message_exit_container(m);

            int32_t keycode =
                fake_bool;  // The GNOME integer-stuffed-in-a-boolean hack
            SPDLOG_INFO("Intercepted Keycode: {} ({}) with mods {}", keycode,
                        key_string, modifiers);

            const auto& active_keymap = state->config_manager.get_keymap();
            auto it = active_keymap.find(static_cast<uint32_t>(keycode));

            int32_t consume =
                0;  // Default: 0 means false (let the app type the key)

            if (it != active_keymap.end() && it->second != Command::invalid) {
                SPDLOG_INFO("Match found. Consuming key and executing.");
                state->dispatch_command(it->second);
                consume = 1;  // True, vaporize the keystroke
            }

            // You MUST reply to the RPC call, otherwise the entire Linux
            // desktop freezes waiting for your screen reader to respond.
            sd_bus_message* reply = nullptr;
            if (sd_bus_message_new_method_return(m, &reply) >= 0) {
                sd_bus_message_append(reply, "b", consume);
                sd_bus_send(state->atspi_bus_query, reply, nullptr);
                sd_bus_message_unref(reply);
            }
            return 1;  // We fully handled this message
        }
    }
    return 0;
}
	
auto atspi_register_keylogger(State* state) -> void {
    SPDLOG_INFO(
        "Injecting AT-SPI Keystroke Listener payload (with the correct GNOME "
        "signature)...");

    sd_bus_error error = SD_BUS_ERROR_NULL;
    sd_bus_message* m = nullptr;

    // 1. MUST use the 2-way query bus
    if (sd_bus_message_new_method_call(
            state->atspi_bus_query, &m, "org.a11y.atspi.Registry",
            "/org/a11y/atspi/registry/deviceeventcontroller",
            "org.a11y.atspi.DeviceEventController",
            "RegisterKeystrokeListener") < 0) {
        throw std::runtime_error(
            "Failed to construct keylogger registration. Massive L.");
    }

    // 2. The Listener Object Path (o)
    sd_bus_message_append(m, "o", "/org/unchain/Keylogger");

    // 3. The Keys Array a(iisi)
    sd_bus_message_open_container(m, 'a', "(iisi)");
    sd_bus_message_open_container(m, 'r', "iisi");
    sd_bus_message_append(m, "i", static_cast<int32_t>(KEY_P));
    sd_bus_message_append(m, "i", 0);
    sd_bus_message_append(m, "s", "");
    sd_bus_message_append(m, "i", 0);
    sd_bus_message_close_container(m);
    sd_bus_message_close_container(m);

    // 4. Keymask (u) - 0 means ignore modifiers
    sd_bus_message_append(m, "u", 0u);

    // 5. Eventmask (u) - 1 = ATSPI_KEY_PRESSED
    sd_bus_message_append(m, "u", 1u);

    // 6. The Mode Struct (bbb) -> (synchronous, preemptive, global)
    // This is what caused the rejection. GNOME requires a struct of 3 booleans.
    sd_bus_message_open_container(m, 'r', "bbb");
    sd_bus_message_append(m, "b", 1);  // Synchronous (OS waits for us to reply)
    sd_bus_message_append(m, "b",
                          1);  // Preemptive (We are allowed to consume the key)
    sd_bus_message_append(
        m, "b", 0);  // Global (Leave at 0. Global X11 grabs fail on Wayland)
    sd_bus_message_close_container(m);

    if (sd_bus_call(state->atspi_bus_query, m, 0, &error, nullptr) < 0) {
        SPDLOG_ERROR("Keystroke Listener rejected: {}", error.message);
        sd_bus_error_free(&error);
        sd_bus_message_unref(m);
        throw std::runtime_error(
            "Keylogger registration failed. The void wins.");
    }

    sd_bus_message_unref(m);

    // 7. Plant the callback on the QUERY bus to catch the RPC calls
    sd_bus_add_filter(state->atspi_bus_query, nullptr, atspi_keylogger_dispatch,
                      state);

    SPDLOG_INFO(
        "Keystroke Listener locked and loaded on the query bus. We are in.");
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

    SPDLOG_INFO("Local filter engaged. Waiting for the chomp...");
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

    SPDLOG_INFO("Initiating XDG Portal RemoteDesktop dance...");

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
        SPDLOG_ERROR("CreateSession failed: {}", error.message);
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
        SPDLOG_ERROR("User rejected CreateSession or GNOME is broken.");

        return -1;
    }

    SPDLOG_INFO("Session created. Handle: {}", pstate.session_handle);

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
        SPDLOG_ERROR("SelectDevices failed: {}", error.message);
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

    SPDLOG_INFO("Waiting for the user to click the pathetic GNOME popup...");

    if (sd_bus_call(bus, m, 0, &error, &reply) < 0) {
        SPDLOG_ERROR("Start failed: {}", error.message);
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
        SPDLOG_ERROR("ConnectToEIS failed: ", error.message);
        sd_bus_error_free(&error);
    }

    if (reply) sd_bus_message_unref(reply);
    sd_bus_message_unref(m);

    return ei_fd;
}

// --- The Monolith Constructor ---
// Notice the initializer list. Order matters. The queue is stored,
// the config manager boots, and the TTS binds to both of them.
State::State(Concurrent::Queue<Event>& queue)
    : event_queue_(queue), config_manager(), tts(queue, config_manager) {
    // we do this here because config_manager is not available in the logging
    // setup
    auto telemetry = spdlog::get("speech");
    if (telemetry) {
        if (config_manager.get_config().telemetry_enabled) {
            // Let the void listen
            telemetry->set_level(spdlog::level::info);
            SPDLOG_DEBUG(
                "Telemetry pipeline online. SSD lifespan is now decaying.");
        } else {
            // Gag the logger completely
            telemetry->set_level(spdlog::level::off);
            SPDLOG_DEBUG("Telemetry pipeline muted. Your SSD is safe for now.");
        }
    }

    // --- 1. Initialize libei ---
    ei_ctx = ei_new_sender(nullptr);
    if (!ei_ctx) throw std::runtime_error("Failed to allocate libei context.");

    // --- 2. Initialize the Session Bus ---
    if (sd_bus_default_user(&session_bus) < 0) {
        ei_unref(ei_ctx);
        throw std::runtime_error("Failed to connect to DBus.");
    }

    // --- 3. Wiretapping the AT-SPI Bus ---
    SPDLOG_INFO("Interrogating session bus for the hidden AT-SPI socket...");
    sd_bus_error error = SD_BUS_ERROR_NULL;
    sd_bus_message* reply = nullptr;
    const char* a11y_address = nullptr;

    // Ask the main session bus where the accessibility bus is hiding
    if (sd_bus_call_method(session_bus, "org.a11y.Bus", "/org/a11y/bus",
                           "org.a11y.Bus", "GetAddress", &error, &reply,
                           "") < 0) {
        SPDLOG_ERROR("Failed to find AT-SPI bus. Orca is probably dead. {}",
                     (error.message ? error.message : "Unknown error"));
        sd_bus_error_free(&error);
        sd_bus_flush_close_unref(session_bus);
        ei_unref(ei_ctx);
        throw std::runtime_error("No AT-SPI bus. It's so over.");
    }

    if (sd_bus_message_read(reply, "s", &a11y_address) < 0) {
        sd_bus_message_unref(reply);
        sd_bus_flush_close_unref(session_bus);
        ei_unref(ei_ctx);
        throw std::runtime_error("AT-SPI address payload was garbage.");
    }

    SPDLOG_INFO("Target acquired: {}", a11y_address);

    // --- CONNECTION 1: THE WIRETAP (MONITOR) ---
    if (sd_bus_new(&atspi_bus) < 0 ||
        sd_bus_set_address(atspi_bus, a11y_address) < 0) {
        sd_bus_message_unref(reply);
        sd_bus_flush_close_unref(session_bus);
        ei_unref(ei_ctx);
        throw std::runtime_error(
            "Failed to setup AT-SPI monitor bus. Massive L.");
    }

    sd_bus_set_bus_client(atspi_bus, 1);
    if (sd_bus_start(atspi_bus) < 0) {
        sd_bus_message_unref(reply);
        sd_bus_flush_close_unref(session_bus);
        ei_unref(ei_ctx);
        throw std::runtime_error(
            "Failed to start the AT-SPI monitor bus. Cooked.");
    }

    // --- CONNECTION 2: THE INTERROGATOR (QUERY) ---
    if (sd_bus_new(&atspi_bus_query) < 0 ||
        sd_bus_set_address(atspi_bus_query, a11y_address) < 0) {
        sd_bus_message_unref(reply);
        sd_bus_flush_close_unref(atspi_bus);
        sd_bus_flush_close_unref(session_bus);
        ei_unref(ei_ctx);
        throw std::runtime_error("Failed to setup AT-SPI query bus. Double L.");
    }

    sd_bus_set_bus_client(atspi_bus_query, 1);
    if (sd_bus_start(atspi_bus_query) < 0) {
        sd_bus_message_unref(reply);
        sd_bus_flush_close_unref(atspi_bus);
        sd_bus_flush_close_unref(session_bus);
        ei_unref(ei_ctx);
        throw std::runtime_error(
            "Failed to start the AT-SPI query bus. Mega cooked.");
    }
    sd_bus_message_unref(reply);

    // --- THE FORGED BECOMEMONITOR HACK (ONLY ON BUS 1) ---
    SPDLOG_INFO(
        "Bypassing systemd and forging manual BecomeMonitor request...");
    sd_bus_message* m = nullptr;

    if (sd_bus_message_new_method_call(
            atspi_bus, &m, "org.freedesktop.DBus", "/org/freedesktop/DBus",
            "org.freedesktop.DBus.Monitoring", "BecomeMonitor") < 0) {
        throw std::runtime_error(
            "Failed to create BecomeMonitor message. Rip.");
    }

    sd_bus_message_open_container(m, 'a', "s");
    sd_bus_message_append(
        m, "s",
        "eavesdrop='true',interface='org.a11y.atspi.DeviceEventController'");
    sd_bus_message_append(m, "s",
                          "eavesdrop='true',type='signal',interface='org.a11y."
                          "atspi.Event.Object'");
    sd_bus_message_append(m, "s",
                          "eavesdrop='true',type='signal',interface='org.a11y."
                          "atspi.Event.Focus'");
    sd_bus_message_close_container(m);
    sd_bus_message_append(m, "u", 0);  // Flags

    if (sd_bus_call(atspi_bus, m, 0, &error, nullptr) < 0) {
        SPDLOG_ERROR("BecomeMonitor failed: ", error.message);
        sd_bus_error_free(&error);
        sd_bus_message_unref(m);
        throw std::runtime_error(
            "Broker rejected our wiretap. Absolute clown behavior.");
    }
    sd_bus_message_unref(m);
    SPDLOG_INFO("AT-SPI wiretap established. We are inside the walls.");

    // --- 4. The Great Wayland Fork (libei connection) ---
    const char* socket_path = std::getenv("LIBEI_SOCKET");
    if (socket_path) {
        SPDLOG_INFO("Niri detected. Skipping the portal garbage.");
        if (ei_setup_backend_socket(ei_ctx, socket_path) < 0) {
            sd_bus_flush_close_unref(atspi_bus_query);
            sd_bus_flush_close_unref(atspi_bus);
            sd_bus_flush_close_unref(session_bus);
            ei_unref(ei_ctx);
            throw std::runtime_error("Failed to connect to the libei socket.");
        }
    } else {
        SPDLOG_INFO("No socket. GNOME mode engaged.");
        int fd = xdg_desktop_handshake(session_bus);
        if (fd < 0) {
            sd_bus_flush_close_unref(atspi_bus_query);
            sd_bus_flush_close_unref(atspi_bus);
            sd_bus_flush_close_unref(session_bus);
            ei_unref(ei_ctx);
            throw std::runtime_error("Portal handshake failed. Rip.");
        }

        if (ei_setup_backend_fd(ei_ctx, fd) < 0) {
            close(fd);
            sd_bus_flush_close_unref(atspi_bus_query);
            sd_bus_flush_close_unref(atspi_bus);
            sd_bus_flush_close_unref(session_bus);
            ei_unref(ei_ctx);
            throw std::runtime_error("Failed to setup libei with portal FD.");
        }
    }

    // Plant the local filter to catch the incoming firehose
    atspi_register_eavesdrop(this);
    atspi_register_keylogger(this);
}

// Destructor (The Move semantics have been purged)
State::~State() {
    if (pointer_device) ei_device_unref(pointer_device);
    if (ei_ctx) ei_unref(ei_ctx);
    if (session_bus) sd_bus_unref(session_bus);
    if (atspi_bus) sd_bus_unref(atspi_bus);
    if (atspi_bus_query) sd_bus_unref(atspi_bus_query);
}
auto State::get_poll_fds() const -> std::array<struct pollfd, 4> {
    std::array<struct pollfd, 4> fds{};

    // Ripping the indexes straight from the enum so the compiler stays happy
    auto libei_idx = static_cast<size_t>(PollIndex::Libei);
    auto dbus_idx = static_cast<size_t>(PollIndex::SessionBus);
    auto atspi_idx = static_cast<size_t>(PollIndex::AtSpiBus);
    auto query_idx = static_cast<size_t>(PollIndex::AtSpiQueryBus);

    fds[libei_idx].fd = ei_get_fd(ei_ctx);
    fds[libei_idx].events = POLLIN;

    fds[dbus_idx].fd = sd_bus_get_fd(session_bus);
    fds[dbus_idx].events = POLLIN;

    fds[atspi_idx].fd = sd_bus_get_fd(atspi_bus);
    fds[atspi_idx].events = POLLIN;

    // We must poll the query bus now so it can receive the Keystroke RPC calls
    fds[query_idx].fd = sd_bus_get_fd(atspi_bus_query);
    fds[query_idx].events = POLLIN;

    return fds;
}

auto State::wait_for_device() -> void {
    SPDLOG_INFO("Begging the compositor for a virtual mouse...");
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
                SPDLOG_INFO(
                    "Seat acquired. Demanding absolute pointer and button "
                    "capabilities.");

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
                    SPDLOG_INFO(
                        "W. Compositor caved and gave us a capable pointer "
                        "device.");

                } else {
                    SPDLOG_INFO(
                        "Compositor gave us a trash device without the right "
                        "capabilities. Ignoring.");
                }
            }

            ei_event_unref(event);  // Stop leaking memory
        }
    }
}

auto State::get_bounding_box(const AtSpiPath& target)
    -> std::optional<BoundingBox> {
    sd_bus_error error = SD_BUS_ERROR_NULL;
    sd_bus_message* reply = nullptr;

    SPDLOG_DEBUG("Interrogating {} at {} for bounding box...", target.bus_name,
                 target.object_path);

    // The arguments for GetExtents:
    // "u" (uint32) -> 0 means ATSPI_COORD_TYPE_SCREEN (absolute screen
    // coordinates)
    int res = sd_bus_call_method(
        atspi_bus_query, target.bus_name.c_str(), target.object_path.c_str(),
        "org.a11y.atspi.Component", "GetExtents", &error, &reply, "u", 0);

    if (res < 0) {
        SPDLOG_ERROR("GetExtents completely failed for {}: {}",
                     target.object_path, error.message);
        sd_bus_error_free(&error);
        return std::nullopt;
    }

    int32_t x = 0, y = 0, w = 0, h = 0;

    // AT-SPI standard dictates it returns a struct containing 4 ints: (iiii)
    res = sd_bus_message_read(reply, "(iiii)", &x, &y, &w, &h);

    if (res < 0) {
        // GNOME developers apparently can't read their own specs.
        // Rewind the tape and try reading them as flat ints because the
        // ecosystem is garbage.
        sd_bus_message_rewind(reply, true);
        res = sd_bus_message_read(reply, "iiii", &x, &y, &w, &h);
    }

    // Free the reply message so we don't leak memory and crash the system
    sd_bus_message_unref(reply);

    if (res < 0) {
        SPDLOG_ERROR(
            "Failed to unpack the bounding box payload. Wayland strikes again, "
            "no cap.");
        return std::nullopt;
    }

    SPDLOG_DEBUG("Extents acquired -> X:{} Y:{} W:{} H:{}", x, y, w, h);
    return BoundingBox{x, y, w, h};
}

// The modernized deduplication scanner
auto State::is_recently_focused(const std::string& path) const -> bool {
    auto now = std::chrono::steady_clock::now();

    for (const auto& item : focus_cache) {
        if (item.path.object_path == path) {
            // Notice how clean this is now. No manual .count() casting required
            // because we are comparing chrono types directly.
            if ((now - item.timestamp) < DEDUPE_THRESHOLD) {
                return true;
            }
        }
    }
    return false;
}

auto State::get_current_focus() const -> std::optional<AtSpiPath> {
    // 1. The Shadow Override
    if (virtual_focus.has_value()) {
        return virtual_focus;
    }

    // 2. The Physical Reality
    if (focus_cache.empty()) {
        return std::nullopt;
    }
    return focus_cache.back().path;
}

auto State::update_focus(AtSpiPath new_focus) -> void {
    auto now = std::chrono::steady_clock::now();

    // If it already exists elsewhere in the cache from an older interaction,
    // we clean it out so we don't hoard stale entries.
    auto it = std::remove_if(focus_cache.begin(), focus_cache.end(),
                             [&new_focus](const FocusCacheItem& item) {
                                 return item.path.object_path ==
                                        new_focus.object_path;
                             });
    focus_cache.erase(it, focus_cache.end());

    // Maintain the ceiling of your precious ring buffer
    if (focus_cache.size() >= MAX_CACHE_SIZE) {
        focus_cache.erase(focus_cache.begin());
    }

    // Push the fresh navigation data with its birth certificate
    focus_cache.push_back(FocusCacheItem{std::move(new_focus), now});
}

auto State::dispatch_command(Command cmd) -> void {
    // We stringify it for the telemetry/debug logs because
    // staring at raw uint32_t values is a toxic way to live.
    SPDLOG_DEBUG("Command Dispatcher received: {}", to_string(cmd));

    switch (cmd) {
        case Command::invalid:
            SPDLOG_WARN("Dispatched an invalid command. The void stares back.");
            break;

        // --- Core System Control ---
        case Command::core_screenreader_toggle:
            SPDLOG_DEBUG(
                "TODO: Toggle the screenreader entirely. (Let them have "
                "silence)");
            break;
        case Command::core_mode_focus_toggle:
            SPDLOG_DEBUG(
                "TODO: Swap between focus and browse mode. (As if it matters)");
            break;

        // --- Structural Navigation ---
        case Command::nav_button_next:
            SPDLOG_DEBUG("TODO: Fire AT-SPI MatchRule for next Button.");
            break;
        case Command::nav_heading_next:
            SPDLOG_DEBUG("TODO: Fire AT-SPI MatchRule for next Heading.");
            break;
        case Command::nav_paragraph_next:
            SPDLOG_DEBUG("TODO: Fire AT-SPI MatchRule for next Paragraph.");
            break;
        case Command::nav_paragraph_prev:
            SPDLOG_DEBUG(
                "TODO: Fire AT-SPI MatchRule with invert=true for prev "
                "Paragraph.");
            break;

        // --- TTS Control ---
        case Command::tts_rate_decrease:
            SPDLOG_DEBUG("TODO: Decrease TTS rate. (Slow down the misery)");
            break;
        case Command::tts_rate_increase:
            SPDLOG_DEBUG("TODO: Increase TTS rate. (Speed run the suffering)");
            break;
        case Command::tts_stop:
            SPDLOG_DEBUG("TODO: Stop TTS. (Finally, peace)");
            break;

        // If you hit this, you added an enum value but forgot to update the
        // switch. Massive L.
        default:
            SPDLOG_ERROR(
                "Unknown command dispatched. The simulation is broken.");
            break;
    }
}

}  // namespace Unchain
