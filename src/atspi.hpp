#pragma once

#include <string>
#include <vector>
#include <optional>
#include <cstdint>
#include <systemd/sd-bus.h>

namespace Unchain {

// The universal DBus coordinate
struct AtSpiPath {
    std::string bus_name;
    std::string object_path;
};

// The basic dossier for any node
struct AtSpiIntel {
    std::string name;
    std::string role;
    std::string description;
};

// -----------------------------------------------------------------------------
// The AT-SPI Enum Dictionary 
// (Curated so your LLM doesn't have to guess the GNOME spec)
// -----------------------------------------------------------------------------

// The absolute nightmare that is the AT-SPI2 Role Enum.
// Mapped to exact int32_t values so the DBus bitmasking math actually works.
enum class AtSpiRole : int32_t {
    Invalid = 0,
    Application = 1,
    Button = 2,
    CheckBox = 7,
    ComboBox = 11,
    DocumentFrame = 15,
    Frame = 19,
    Heading = 29, 
    Image = 23,
    Label = 26,
    Link = 30,
    List = 33,
    ListItem = 34,
    Menu = 37,
    MenuItem = 40,
    PageTab = 42,
    PageTabList = 43,
    Panel = 44,
    Paragraph = 41,
    PasswordText = 45,
    ProgressBar = 47,
    PushButton = 48,
    RadioButton = 49,
    ScrollBar = 51,
    Section = 53,
    Slider = 55,
    SpinButton = 56,
    Table = 59,
    TableCell = 60,
    Text = 65,
    ToggleButton = 66,
    ToolTip = 67,
    Window = 71,
    DocumentWeb = 84
};

// How strictly we want the DBus to match our rules
enum class AtSpiMatchType : int32_t {
    Invalid = 0,
    MatchAll = 1,
    MatchAny = 2,
    MatchNone = 3,
    MatchEmpty = 4 // Use this to tell the DBus "I don't care about this field"
};

// How the DBus should traverse the tree to find our match
enum class AtSpiSortOrder : uint32_t {
    Invalid = 0,
    Canonical = 1,        // The standard DOM top-to-bottom reading order
    Flow = 2,
    Tab = 3,
    ReverseCanonical = 4, // Use for Shift+Nav (going backwards)
    ReverseFlow = 5,
    ReverseTab = 6
};

// -----------------------------------------------------------------------------
// The High-Level Abstractions
// -----------------------------------------------------------------------------

// A deeply civilized struct that hides the (aiia{ss}iaiiasib) DBus signature.
// Your LLM agent only needs to fill this out, and the C++ engine does the rest.
struct AtSpiMatch {
    std::optional<AtSpiRole> role = std::nullopt;
    
    // Future proofing: If you ever want to search for specific HTML classes or states
     std::optional<std::string> attribute_key = std::nullopt;
     std::optional<std::string> attribute_value = std::nullopt;

    bool invert_search = false; // Set to true to search backwards
};

// -----------------------------------------------------------------------------
// Global Interrogation APIs
// -----------------------------------------------------------------------------

// Grabs the Name, Role string, and Description of a target
auto atspi_interrogate_target(sd_bus* bus, const AtSpiPath& target) -> AtSpiIntel;

// Climbs the existential tree until it finds a web document root
auto atspi_find_document_root(sd_bus* bus, AtSpiPath current_node) -> std::optional<AtSpiPath>;

// -----------------------------------------------------------------------------
// Global Navigation APIs (The LLM Toolkit)
// -----------------------------------------------------------------------------

// Executes a Collection query to find the VERY NEXT element matching the rule
auto atspi_find_next(sd_bus* bus, 
                     const AtSpiPath& root_document, 
                     const AtSpiPath& current_focus, 
                     const AtSpiMatch& rule) -> std::optional<AtSpiPath>;

// Executes a Collection query to find ALL elements matching the rule in the document
// (Useful if your AI agent wants to scrape all links on a page instantly)
auto atspi_find_all(sd_bus* bus, 
                    const AtSpiPath& root_document, 
                    const AtSpiMatch& rule) -> std::vector<AtSpiPath>;

} // namespace Unchain
