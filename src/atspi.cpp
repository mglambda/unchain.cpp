#include "atspi.hpp"
#include <spdlog/spdlog.h>

namespace Unchain {

// The upgraded interrogation helper
auto atspi_interrogate_target(sd_bus* bus, const Unchain::AtSpiPath& target)
    -> AtSpiIntel {
    AtSpiIntel intel{"Unknown", "unknown", ""};
    sd_bus_error error = SD_BUS_ERROR_NULL;

    // 1. Interrogate Name (Property)
    char* name_ptr = nullptr;
    if (sd_bus_get_property_string(
            bus, target.bus_name.c_str(), target.object_path.c_str(),
            "org.a11y.atspi.Accessible", "Name", &error, &name_ptr) >= 0) {
        if (name_ptr && name_ptr[0] != '\0') intel.name = name_ptr;
        free(name_ptr);
    }
    sd_bus_error_free(&error);
    error = SD_BUS_ERROR_NULL;

    // 2. Interrogate Description (Property)
    char* desc_ptr = nullptr;
    if (sd_bus_get_property_string(bus, target.bus_name.c_str(),
                                   target.object_path.c_str(),
                                   "org.a11y.atspi.Accessible", "Description",
                                   &error, &desc_ptr) >= 0) {
        if (desc_ptr && desc_ptr[0] != '\0') intel.description = desc_ptr;
        free(desc_ptr);
    }
    sd_bus_error_free(&error);
    error = SD_BUS_ERROR_NULL;

    // 3. Interrogate Role (Method Call)
    sd_bus_message* reply = nullptr;
    if (sd_bus_call_method(bus, target.bus_name.c_str(),
                           target.object_path.c_str(),
                           "org.a11y.atspi.Accessible", "GetRoleName", &error,
                           &reply, "") >= 0) {
        const char* role_ptr = nullptr;
        if (sd_bus_message_read(reply, "s", &role_ptr) >= 0 && role_ptr) {
            intel.role = role_ptr;
        }
        sd_bus_message_unref(reply);
    }
    sd_bus_error_free(&error);

    return intel;
}

// Climbs the existential hierarchy to find the DOM root
auto atspi_find_document_root(sd_bus* bus, Unchain::AtSpiPath current_node)
    -> std::optional<Unchain::AtSpiPath> {
    // A hard limit because Linux UI toolkits frequently create circular
    // reference loops and I refuse to let your CPU melt just because GTK had a
    // stroke.
    int depth = 0;
    const int MAX_DEPTH = 50;

    while (depth++ < MAX_DEPTH) {
        AtSpiIntel intel = atspi_interrogate_target(bus, current_node);

        // We found the holy grail of web structural navigation
        if (intel.role == "document web" || intel.role == "document frame" ||
            intel.role == "document") {
            SPDLOG_DEBUG("🕸️ DOM ROOT SECURED at depth {}: {}", depth,
                         current_node.object_path);
            return current_node;
        }

        // We hit the ceiling. No web document exists in this ancestral line.
        if (intel.role == "application" || intel.role == "desktop frame") {
            SPDLOG_DEBUG(
                "🧱 Hit application ceiling. No DOM here. Touching grass.");
            break;
        }

        // Interrogate the DBus for the Parent property
        sd_bus_error error = SD_BUS_ERROR_NULL;
        sd_bus_message* reply = nullptr;

        // The signature "(so)" means it returns a Struct containing a String
        // (bus name) and an ObjectPath
        int r = sd_bus_get_property(bus, current_node.bus_name.c_str(),
                                    current_node.object_path.c_str(),
                                    "org.a11y.atspi.Accessible", "Parent",
                                    &error, &reply, "(so)");

        if (r < 0) {
            sd_bus_error_free(&error);
            break;  // Dead end. Parent disowned this node.
        }

        const char* parent_bus = nullptr;
        const char* parent_path = nullptr;
        r = sd_bus_message_read(reply, "(so)", &parent_bus, &parent_path);

        if (r < 0 || !parent_bus || !parent_path ||
            std::string(parent_path) == "/org/a11y/atspi/null") {
            sd_bus_message_unref(reply);
            sd_bus_error_free(&error);
            break;  // Reached the absolute void
        }

        // Move our pointer up to the parent and try again
        Unchain::AtSpiPath next_node{parent_bus, parent_path};
        sd_bus_message_unref(reply);
        sd_bus_error_free(&error);

        current_node = std::move(next_node);
    }

    return std::nullopt;
}

}  // end namespace Unchain
