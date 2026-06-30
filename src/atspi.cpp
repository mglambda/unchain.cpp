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

// Helper to translate your safe enum into the GNOME string madness
auto get_interface_string(AtSpiInterface iface) -> const char* {
    switch (iface) {
        case AtSpiInterface::Action:
            return "org.a11y.atspi.Action";
        case AtSpiInterface::Component:
            return "org.a11y.atspi.Component";
        case AtSpiInterface::Document:
            return "org.a11y.atspi.Document";
        case AtSpiInterface::EditableText:
            return "org.a11y.atspi.EditableText";
        case AtSpiInterface::Image:
            return "org.a11y.atspi.Image";
        case AtSpiInterface::Selection:
            return "org.a11y.atspi.Selection";
        case AtSpiInterface::Table:
            return "org.a11y.atspi.Table";
        case AtSpiInterface::Text:
            return "org.a11y.atspi.Text";
        case AtSpiInterface::Value:
            return "org.a11y.atspi.Value";
        default:
            return "";
    }
}

// A macro-free helper to serialize the eldritch DBus match rule container
auto serialize_match_rule(sd_bus_message* m, const AtSpiMatch& rule) -> void {
    sd_bus_message_open_container(m, 'r', "aiia{ss}iaiiasib");

    // 1. States (ai)
    sd_bus_message_open_container(m, 'a', "i");
    int32_t state_match_type = 4;  // MATCH_EMPTY
    if (rule.state.has_value() && *rule.state != AtSpiState::Invalid) {
        int32_t target_state = static_cast<int32_t>(*rule.state);
        int32_t word_index = target_state / 32;
        int32_t bit_index = target_state % 32;
        for (int32_t i = 0; i <= word_index; ++i) {
            int32_t chunk = (i == word_index) ? (1 << bit_index) : 0;
            sd_bus_message_append_basic(m, 'i', &chunk);
        }
        state_match_type = 2;  // MATCH_ANY
    }
    sd_bus_message_close_container(m);
    sd_bus_message_append_basic(m, 'i', &state_match_type);

    // 2. Attributes (a{ss})
    sd_bus_message_open_container(m, 'a', "{ss}");
    int32_t attr_match_type = 4;
    if (rule.attribute_key && rule.attribute_value) {
        sd_bus_message_open_container(m, 'e', "ss");
        sd_bus_message_append_basic(m, 's', rule.attribute_key->c_str());
        sd_bus_message_append_basic(m, 's', rule.attribute_value->c_str());
        sd_bus_message_close_container(m);
        attr_match_type = 1;  // MATCH_ALL
    }
    sd_bus_message_close_container(m);
    sd_bus_message_append_basic(m, 'i', &attr_match_type);

    // 3. Roles (ai)
    sd_bus_message_open_container(m, 'a', "i");
    int32_t role_match_type = 4;
    if (rule.role.has_value() && *rule.role != AtSpiRole::Invalid) {
        int32_t target_role = static_cast<int32_t>(*rule.role);
        int32_t word_index = target_role / 32;
        int32_t bit_index = target_role % 32;
        for (int32_t i = 0; i <= word_index; ++i) {
            int32_t chunk = (i == word_index) ? (1 << bit_index) : 0;
            sd_bus_message_append_basic(m, 'i', &chunk);
        }
        role_match_type = 2;  // MATCH_ANY
    }
    sd_bus_message_close_container(m);
    sd_bus_message_append_basic(m, 'i', &role_match_type);

    // 4. Interfaces (as)
    sd_bus_message_open_container(m, 'a', "s");
    int32_t iface_match_type = 4;
    if (rule.interface.has_value()) {
        const char* iface_str = get_interface_string(*rule.interface);
        sd_bus_message_append_basic(m, 's', iface_str);
        iface_match_type = 2;  // MATCH_ANY
    }
    sd_bus_message_close_container(m);
    sd_bus_message_append_basic(m, 'i', &iface_match_type);

    // 5. Invert Search (b)
    int32_t invert = rule.invert_search ? 1 : 0;
    sd_bus_message_append_basic(m, 'b', &invert);

    sd_bus_message_close_container(m);  // Close the monster struct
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

// -----------------------------------------------------------------------------
// Global Navigation APIs (The DBus Boilerplate Void)
// -----------------------------------------------------------------------------

auto atspi_find_next(sd_bus* bus, const Unchain::AtSpiPath& root_document,
                     const Unchain::AtSpiPath& current_focus,
                     const Unchain::AtSpiMatch& rule)
    -> std::optional<Unchain::AtSpiPath> {
    sd_bus_message* m = nullptr;
    sd_bus_error error = SD_BUS_ERROR_NULL;

    if (sd_bus_message_new_method_call(bus, &m, root_document.bus_name.c_str(),
                                       root_document.object_path.c_str(),
                                       "org.a11y.atspi.Collection",
                                       "GetMatchesTo") < 0) {
        return std::nullopt;
    }

    sd_bus_message_append_basic(m, 'o', current_focus.object_path.c_str());
    serialize_match_rule(m, rule);

    uint32_t sortby = 1;  // Canonical order
    sd_bus_message_append_basic(m, 'u', &sortby);
    uint32_t tree = 0;
    sd_bus_message_append_basic(m, 'u', &tree);
    int32_t limit_scope = 0;
    sd_bus_message_append_basic(m, 'b', &limit_scope);
    int32_t count = 1;  // We only want one
    sd_bus_message_append_basic(m, 'i', &count);
    int32_t traverse = 1;
    sd_bus_message_append_basic(m, 'b', &traverse);

    sd_bus_message* reply = nullptr;
    if (sd_bus_call(bus, m, 0, &error, &reply) < 0) {
        SPDLOG_ERROR("GetMatchesTo failed. Shocker. Error: {}", error.message);
        sd_bus_error_free(&error);
        sd_bus_message_unref(m);
        return std::nullopt;
    }

    std::optional<Unchain::AtSpiPath> result = std::nullopt;
    if (sd_bus_message_enter_container(reply, 'a', "(so)") >= 0) {
        const char* out_bus = nullptr;
        const char* out_path = nullptr;
        if (sd_bus_message_read(reply, "(so)", &out_bus, &out_path) >= 0 &&
            out_bus && out_path) {
            result = Unchain::AtSpiPath{out_bus, out_path};
        }
        sd_bus_message_exit_container(reply);
    }

    sd_bus_message_unref(m);
    sd_bus_message_unref(reply);
    return result;
}

auto atspi_find_all(sd_bus* bus, const Unchain::AtSpiPath& root_document,
                    const Unchain::AtSpiMatch& rule)
    -> std::vector<Unchain::AtSpiPath> {
    std::vector<Unchain::AtSpiPath> results;
    sd_bus_message* m = nullptr;
    sd_bus_error error = SD_BUS_ERROR_NULL;

    if (sd_bus_message_new_method_call(bus, &m, root_document.bus_name.c_str(),
                                       root_document.object_path.c_str(),
                                       "org.a11y.atspi.Collection",
                                       "GetMatchesTo") < 0) {
        return results;
    }

    sd_bus_message_append_basic(m, 'o', root_document.object_path.c_str());
    serialize_match_rule(m, rule);

    uint32_t sortby = 1;
    sd_bus_message_append_basic(m, 'u', &sortby);
    uint32_t tree = 0;
    sd_bus_message_append_basic(m, 'u', &tree);
    int32_t limit_scope = 0;
    sd_bus_message_append_basic(m, 'b', &limit_scope);
    int32_t count = 0;  // 0 = Give me absolutely everything
    sd_bus_message_append_basic(m, 'i', &count);
    int32_t traverse = 1;
    sd_bus_message_append_basic(m, 'b', &traverse);

    sd_bus_message* reply = nullptr;
    if (sd_bus_call(bus, m, 0, &error, &reply) < 0) {
        sd_bus_error_free(&error);
        sd_bus_message_unref(m);
        return results;
    }

    if (sd_bus_message_enter_container(reply, 'a', "(so)") >= 0) {
        const char* out_bus = nullptr;
        const char* out_path = nullptr;
        while (sd_bus_message_read(reply, "(so)", &out_bus, &out_path) > 0) {
            if (out_bus && out_path) {
                results.push_back(Unchain::AtSpiPath{out_bus, out_path});
            }
        }
        sd_bus_message_exit_container(reply);
    }

    sd_bus_message_unref(m);
    sd_bus_message_unref(reply);
    return results;
}

}  // namespace Unchain
