#pragma once

#include <cstdint>
#include <string_view>

namespace Unchain {

// The singular source of truth for everything the user can actually do
enum class Command : uint32_t {
    invalid = 0,

    // --- Core System Control ---
    core_screenreader_toggle,
    core_mode_focus_toggle,

    // --- Structural Navigation ---
    nav_button_next,
    nav_heading_next,
    nav_paragraph_next,
    nav_paragraph_prev,

    // --- TTS Control ---
    tts_rate_decrease,
    tts_rate_increase,
    tts_stop
};

// The zero-cost stringifier.
// Uses std::string_view so we don't allocate memory on the heap just to print a
// log.
constexpr auto to_string(Command cmd) -> std::string_view {
    switch (cmd) {
        case Command::invalid:
            return "invalid";

        case Command::core_screenreader_toggle:
            return "core_screenreader_toggle";
        case Command::core_mode_focus_toggle:
            return "core_mode_focus_toggle";

        case Command::nav_button_next:
            return "nav_button_next";
        case Command::nav_heading_next:
            return "nav_heading_next";
        case Command::nav_paragraph_next:
            return "nav_paragraph_next";
        case Command::nav_paragraph_prev:
            return "nav_paragraph_prev";

        case Command::tts_rate_decrease:
            return "tts_rate_decrease";
        case Command::tts_rate_increase:
            return "tts_rate_increase";
        case Command::tts_stop:
            return "tts_stop";

        default:
            return "unknown";
    }
}

using keycode_t = uint32_t;

}  // namespace Unchain
