#pragma once

#include <future>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include "config.hpp"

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

struct SimulateClickFocus {
    std::string button;
    int32_t x_offset = 0;
    int32_t y_offset = 0;
};

struct GetBoundingBox {
    // No more shared_ptr. Just the promise itself.
    // The variant will handle the move-only semantics for us.
    std::promise<std::optional<BoundingBox>> promise;
};

struct SimulateClickXY {
    int32_t x;
    int32_t y;
    std::string button;
    bool is_press;
};

struct QueryFocus {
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
    oatpp::Object<Config> config_data;
};



struct SaveConfigCommand {
    // If it has a value, we snipe it. If nullopt, we carpet bomb the disk.
    std::optional<config_key_t> config_key;
};


	
// The Sum Type
using Command =
    std::variant<SimulateClickFocus, SimulateClickXY, QueryFocus,
                 GetBoundingBox, UpdateConfigCommand, SelectConfigCommand, SaveConfigCommand>;

// Pattern matching boilerplate
template <class... Ts>
struct overloaded : Ts... {
    using Ts::operator()...;
};
template <class... Ts>
overloaded(Ts...) -> overloaded<Ts...>;

}  // namespace Unchain
