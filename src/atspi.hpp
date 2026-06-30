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
// -----------------------------------------------------------------------------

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

// States define the current condition of a node (e.g., is it clickable right now?)
enum class AtSpiState : int32_t {
    Invalid = 0,
    Active = 1,
    Armed = 2,
    Busy = 3,
    Checked = 4,
    Defunct = 5,
    Editable = 6,
    Enabled = 7,
    Expandable = 8,
    Expanded = 9,
    Focusable = 10,
    Focused = 11,
    HasTooltip = 12,
    Horizontal = 13,
    Iconified = 14,
    Modal = 15,
    MultiLine = 16,
    Multiselectable = 17,
    Opaque = 18,
    Pressed = 19,
    Resizable = 20,
    Selectable = 21,
    Selected = 22,
    Sensitive = 23,
    Showing = 24,
    SingleLine = 25,
    Stale = 26,
    Transient = 27,
    Vertical = 28,
    Visible = 29
};

// Interfaces define what a node can actually *do*. 
// DBus expects strings, but enums protect you from your own typos.
enum class AtSpiInterface {
    Action,         // Things you can click/activate
    Component,      // Things that have visual geometry (X/Y coordinates)
    Document,       // Root containers
    EditableText,   // Input fields
    Image,          // Pictures
    Selection,      // List boxes
    Table,          // Data grids
    Text,           // Things that contain readable strings
    Value           // Sliders, progress bars
};

// -----------------------------------------------------------------------------
// The God Object: MatchRule Builder
// -----------------------------------------------------------------------------

struct AtSpiMatch {
    std::optional<AtSpiRole> role = std::nullopt;
    std::optional<AtSpiState> state = std::nullopt;
    std::optional<AtSpiInterface> interface = std::nullopt;
    
    // HTML attributes or ARIA tags
    std::optional<std::string> attribute_key = std::nullopt;
    std::optional<std::string> attribute_value = std::nullopt;

    bool invert_search = false; // Set to true to search backwards
};

// -----------------------------------------------------------------------------
// Global APIs
// -----------------------------------------------------------------------------

auto atspi_interrogate_target(sd_bus* bus, const AtSpiPath& target) -> AtSpiIntel;
auto atspi_find_document_root(sd_bus* bus, AtSpiPath current_node) -> std::optional<AtSpiPath>;

auto atspi_find_next(sd_bus* bus, 
                     const AtSpiPath& root_document, 
                     const AtSpiPath& current_focus, 
                     const AtSpiMatch& rule) -> std::optional<AtSpiPath>;

auto atspi_find_all(sd_bus* bus, 
                    const AtSpiPath& root_document, 
                    const AtSpiMatch& rule) -> std::vector<AtSpiPath>;

} // namespace Unchain
