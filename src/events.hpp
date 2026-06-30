#pragma once

#include "config.hpp"
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <variant>

namespace Unchain {
struct BoundingBox {
    int32_t x;
    int32_t y;
    int32_t width;
    int32_t height;

    // Calculates the absolute dead-center of the UI element
    [[nodiscard]]
    auto center() const -> std::pair<int32_t, int32_t> {
        return {x + (width / 2), y + (height / 2)};
    }
};

// stuff below goes on the event queue

struct SimulateClickFocusCommand {
    std::string button;
    int32_t x_offset = 0;
    int32_t y_offset = 0;
};

struct GetBoundingBoxRequest {
    // No more shared_ptr. Just the promise itself.
    // The variant will handle the move-only semantics for us.
    std::promise<std::optional<BoundingBox>> promise;
};

struct SimulateClickXYCommand {
    int32_t x;
    int32_t y;
    std::string button;
    bool is_press;
};

struct QueryFocusRequest {
    std::string callback_url;
};

// Command to hot-swap the active configuration profile
struct SelectConfigCommand {
    config_key_t profile_key;
};

// Command to update the settings of a specific profile (and eventually save to
// disk)
struct UpdateConfigCommand {
    config_key_t profile_key;
    oatpp::Object<ConfigDTO> config_data;
};

struct SaveConfigCommand {
    // If it has a value, we snipe it. If nullopt, we carpet bomb the disk.
    std::optional<config_key_t> config_key;
};

// --- TTS Fact Events ---
struct TTSStartEvent {
    size_t msg_id;
};

struct TTSFinishedEvent {
    size_t msg_id;
};

struct TTSCancelEvent {
    size_t msg_id;
};

// The Sum Type
using Event =
    std::variant<SimulateClickFocusCommand, SimulateClickXYCommand,
                 QueryFocusRequest, GetBoundingBoxRequest, UpdateConfigCommand,
                 SelectConfigCommand, SaveConfigCommand, TTSStartEvent,
                 TTSFinishedEvent, TTSCancelEvent>;

// Pattern matching boilerplate
template <class... Ts>
struct event_overload : Ts... {
    using Ts::operator()...;
};
template <class... Ts>
event_overload(Ts...) -> event_overload<Ts...>;

}  // namespace Unchain
