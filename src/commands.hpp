#pragma once

#include <cstdint>
#include <string_view>
#include <array>
#include <linux/input-event-codes.h> // The Linux hardware key spec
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

// The mapping struct for our zero-cost lookup
struct KeyMapping {
    std::string_view name;
    keycode_t code;
};

// The compile-time array. No heap allocations. No multimap garbage.
constexpr std::array<KeyMapping, 105> keycode_registry = {{
    // --- The Alphabet ---
    {"A", KEY_A}, {"B", KEY_B}, {"C", KEY_C}, {"D", KEY_D}, {"E", KEY_E},
    {"F", KEY_F}, {"G", KEY_G}, {"H", KEY_H}, {"I", KEY_I}, {"J", KEY_J},
    {"K", KEY_K}, {"L", KEY_L}, {"M", KEY_M}, {"N", KEY_N}, {"O", KEY_O},
    {"P", KEY_P}, {"Q", KEY_Q}, {"R", KEY_R}, {"S", KEY_S}, {"T", KEY_T},
    {"U", KEY_U}, {"V", KEY_V}, {"W", KEY_W}, {"X", KEY_X}, {"Y", KEY_Y},
    {"Z", KEY_Z},

    // --- Numbers ---
    {"1", KEY_1}, {"2", KEY_2}, {"3", KEY_3}, {"4", KEY_4}, {"5", KEY_5},
    {"6", KEY_6}, {"7", KEY_7}, {"8", KEY_8}, {"9", KEY_9}, {"0", KEY_0},

    // --- Function Keys ---
    {"F1", KEY_F1}, {"F2", KEY_F2}, {"F3", KEY_F3}, {"F4", KEY_F4},
    {"F5", KEY_F5}, {"F6", KEY_F6}, {"F7", KEY_F7}, {"F8", KEY_F8},
    {"F9", KEY_F9}, {"F10", KEY_F10}, {"F11", KEY_F11}, {"F12", KEY_F12},

    // --- The Basics ---
    {"ENTER", KEY_ENTER}, {"TAB", KEY_TAB}, {"ESC", KEY_ESC},
    {"SPACE", KEY_SPACE}, {"BACKSPACE", KEY_BACKSPACE},

    // --- Navigation ---
    {"UP", KEY_UP}, {"DOWN", KEY_DOWN}, {"LEFT", KEY_LEFT}, {"RIGHT", KEY_RIGHT},
    {"HOME", KEY_HOME}, {"END", KEY_END}, {"PAGEUP", KEY_PAGEUP},
    {"PAGEDOWN", KEY_PAGEDOWN}, {"INSERT", KEY_INSERT}, {"DELETE", KEY_DELETE},

    // --- Modifiers ---
    {"LEFTCTRL", KEY_LEFTCTRL}, {"RIGHTCTRL", KEY_RIGHTCTRL},
    {"LEFTSHIFT", KEY_LEFTSHIFT}, {"RIGHTSHIFT", KEY_RIGHTSHIFT},
    {"LEFTALT", KEY_LEFTALT}, {"RIGHTALT", KEY_RIGHTALT},
    {"LEFTMETA", KEY_LEFTMETA}, {"RIGHTMETA", KEY_RIGHTMETA},

    // --- Punctuation & Symbols ---
    {"MINUS", KEY_MINUS}, {"EQUAL", KEY_EQUAL}, {"LEFTBRACE", KEY_LEFTBRACE},
    {"RIGHTBRACE", KEY_RIGHTBRACE}, {"BACKSLASH", KEY_BACKSLASH},
    {"SEMICOLON", KEY_SEMICOLON}, {"APOSTROPHE", KEY_APOSTROPHE},
    {"GRAVE", KEY_GRAVE}, {"COMMA", KEY_COMMA}, {"DOT", KEY_DOT}, {"SLASH", KEY_SLASH},

    // --- Numpad Garbage ---
    {"KP0", KEY_KP0}, {"KP1", KEY_KP1}, {"KP2", KEY_KP2}, {"KP3", KEY_KP3},
    {"KP4", KEY_KP4}, {"KP5", KEY_KP5}, {"KP6", KEY_KP6}, {"KP7", KEY_KP7},
    {"KP8", KEY_KP8}, {"KP9", KEY_KP9}, {"KPMINUS", KEY_KPMINUS},
    {"KPPLUS", KEY_KPPLUS}, {"KPENTER", KEY_KPENTER}, {"KPDOT", KEY_KPDOT},
    {"KPSLASH", KEY_KPSLASH}, {"KPASTERISK", KEY_KPASTERISK},

    // --- State Locks ---
    {"CAPSLOCK", KEY_CAPSLOCK}, {"NUMLOCK", KEY_NUMLOCK}, {"SCROLLLOCK", KEY_SCROLLLOCK},
    
    // --- Media ---
    {"MUTE", KEY_MUTE}, {"VOLUMEDOWN", KEY_VOLUMEDOWN}, {"VOLUMEUP", KEY_VOLUMEUP},
    {"PLAYPAUSE", KEY_PLAYPAUSE}
}};
	

// String to Keycode (Used when parsing your YAML config)
constexpr auto string_to_keycode(std::string_view str) -> keycode_t {
    for (const auto& mapping : keycode_registry) {
        if (mapping.name == str) {
            return mapping.code;
        }
    }
    // Return 0 (KEY_RESERVED) if the user typo'd the YAML, because humans are flawed.
    return KEY_RESERVED; 
}

// Keycode to String (Used for debugging and telemetry)
constexpr auto keycode_to_string(keycode_t code) -> std::string_view {
    for (const auto& mapping : keycode_registry) {
        if (mapping.code == code) {
            return mapping.name;
        }
    }
    return "UNKNOWN";
}

} // namespace Unchain
