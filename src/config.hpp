#pragma once

#include "oatpp/core/Types.hpp"
#include "oatpp/core/macro/codegen.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <spdlog/spdlog.h>
#include <string>
#include <unordered_map>
#include <yaml-cpp/yaml.h>

#include "commands.hpp"  // Required for the Command enum

#include OATPP_CODEGEN_BEGIN(DTO)

namespace Unchain {

// --- The Boundary DTO (No defaults. Pure JSON mirror) ---
class ConfigDTO : public oatpp::DTO {
    DTO_INIT(ConfigDTO, DTO)
    DTO_FIELD(Boolean, debug);
    DTO_FIELD(Boolean, tts);
    DTO_FIELD(String, http_host);
    DTO_FIELD(Int32, http_port);
    DTO_FIELD(String, tts_language);
    DTO_FIELD(String, tts_voice);
    DTO_FIELD(Int32, tts_rate);
    DTO_FIELD(Int32, tts_pitch);
    DTO_FIELD(Int32, tts_volume);
    DTO_FIELD(Boolean, telemetry_enabled);
};

} // namespace Unchain - closed here for the OATPP macro

#include OATPP_CODEGEN_END(DTO)

namespace Unchain {
// --- The Single Source of Truth ---
struct Config {
    bool debug = false;
    bool tts = true;
    std::string http_host = "127.0.0.1";
    int32_t http_port = 8123;
    std::string tts_language = "en";
    std::string tts_voice = "male1";
    int32_t tts_rate = 0;
    int32_t tts_pitch = 0;
    int32_t tts_volume = 0;
    bool telemetry_enabled = false;
};

// The explicit default generator you begged for
inline auto get_default_config() -> Config { return Config{}; }

using config_key_t = std::string;

// --- The Engine ---
struct ConfigManager {
    ConfigManager() {
        SPDLOG_DEBUG(
            "ConfigManager: Initializing system. Spinning up the baseline "
            "default void.");

        configs_["default"] = get_default_config();
        active_key_ = "default";

        auto target_dir = get_config_dir();
        if (!std::filesystem::exists(target_dir)) {
            SPDLOG_INFO(
                "ConfigManager: Virgin filesystem detected. Claiming "
                "territory.");
            save_all_configs_to_disk();
        } else {
            load_configs_from_disk();
        }
    }

    // The O(1) getter. Returns a reference to the active profile in the map.
    auto get_config() const -> const Config& {
        auto it = configs_.find(active_key_);
        if (it != configs_.end()) {
            return it->second;
        }

        // If the sky falls and the map is corrupted, return a static default so
        // we don't segfault
        SPDLOG_ERROR(
            "ConfigManager: Active key '{}' vanished. Returning hardcoded "
            "void.",
            active_key_);
        static const Config fallback_void = get_default_config();
        return fallback_void;
    }

    // Returns the keymap for the currently active application context
    auto get_active_keymap() const
        -> const std::unordered_map<uint32_t, Command>& {
        auto it = keymaps_.find(active_key_);
        if (it != keymaps_.end()) {
            return it->second;
        }

        // Fallback to the default keymap if the app has no custom bindings
        auto def_it = keymaps_.find("default");
        if (def_it != keymaps_.end()) {
            return def_it->second;
        }

        static const std::unordered_map<uint32_t, Command> empty_void;
        return empty_void;
    }

    auto add_config_from_dto(const config_key_t& key,
                             oatpp::Object<ConfigDTO> dto) -> void {
        if (!dto) return;

        Config c = get_default_config();

        c.debug = dto->debug.getValue(c.debug);
        c.tts = dto->tts.getValue(c.tts);
        c.http_host = dto->http_host.getValue(c.http_host);
        c.http_port = dto->http_port.getValue(c.http_port);
        c.tts_language = dto->tts_language.getValue(c.tts_language);
        c.tts_voice = dto->tts_voice.getValue(c.tts_voice);
        c.tts_rate = dto->tts_rate.getValue(c.tts_rate);
        c.tts_pitch = dto->tts_pitch.getValue(c.tts_pitch);
        c.tts_volume = dto->tts_volume.getValue(c.tts_volume);
        c.telemetry_enabled =
            dto->telemetry_enabled.getValue(c.telemetry_enabled);

        configs_[key] = c;
    }

    auto patch_config(const config_key_t& key, oatpp::Object<ConfigDTO> patch)
        -> void {
        auto it = configs_.find(key);
        if (it == configs_.end()) {
            configs_[key] = get_default_config();
            it = configs_.find(key);
        }

        auto& target = it->second;

        if (patch->debug) target.debug = patch->debug.getValue(target.debug);
        if (patch->tts) target.tts = patch->tts.getValue(target.tts);
        if (patch->http_host)
            target.http_host = patch->http_host.getValue(target.http_host);
        if (patch->http_port)
            target.http_port = patch->http_port.getValue(target.http_port);

        if (patch->tts_language)
            target.tts_language =
                patch->tts_language.getValue(target.tts_language);
        if (patch->tts_voice)
            target.tts_voice = patch->tts_voice.getValue(target.tts_voice);
        if (patch->tts_rate)
            target.tts_rate = patch->tts_rate.getValue(target.tts_rate);
        if (patch->tts_pitch)
            target.tts_pitch = patch->tts_pitch.getValue(target.tts_pitch);
        if (patch->tts_volume)
            target.tts_volume = patch->tts_volume.getValue(target.tts_volume);

        if (patch->telemetry_enabled)
            target.telemetry_enabled =
                patch->telemetry_enabled.getValue(target.telemetry_enabled);

        SPDLOG_DEBUG(
            "ConfigManager: Layered patch successfully applied to profile: "
            "'{}'",
            key);
    }

    auto select_config(const config_key_t& key) -> void {
        if (key == active_key_) return;

        if (configs_.find(key) != configs_.end()) {
            active_key_ = key;
            spdlog::info(
                "Config swapped successfully to application profile: '{}'",
                key);
        } else {
            SPDLOG_DEBUG(
                "ConfigManager: Requested profile '{}' missing. Ghosting to "
                "default.",
                key);
            if (active_key_ != "default") {
                active_key_ = "default";
                spdlog::info("Config swapped back to default system profile.");
            }
        }
    }

    auto has_config(const config_key_t& key) const -> bool {
        return configs_.find(key) != configs_.end();
    }

    auto load_configs_from_disk() -> void {
        auto target_dir = get_config_dir();

        try {
            if (!std::filesystem::exists(target_dir)) {
                std::filesystem::create_directories(target_dir);
            }
        } catch (const std::filesystem::filesystem_error& e) {
            SPDLOG_ERROR("ConfigManager: Failed to create directories. {}",
                         e.what());
            return;
        }

        for (const auto& entry :
             std::filesystem::directory_iterator(target_dir)) {
            if (entry.is_regular_file() &&
                entry.path().extension() == ".yaml") {
                config_key_t key = entry.path().stem().string();

                try {
                    YAML::Node node = YAML::LoadFile(entry.path().string());
                    Config c = get_default_config();

                    if (node["debug"]) c.debug = node["debug"].as<bool>();
                    if (node["tts"]) c.tts = node["tts"].as<bool>();
                    if (node["http_host"])
                        c.http_host = node["http_host"].as<std::string>();
                    if (node["http_port"])
                        c.http_port = node["http_port"].as<int>();
                    if (node["tts_language"])
                        c.tts_language = node["tts_language"].as<std::string>();
                    if (node["tts_voice"])
                        c.tts_voice = node["tts_voice"].as<std::string>();
                    if (node["tts_rate"])
                        c.tts_rate = node["tts_rate"].as<int>();
                    if (node["tts_pitch"])
                        c.tts_pitch = node["tts_pitch"].as<int>();
                    if (node["tts_volume"])
                        c.tts_volume = node["tts_volume"].as<int>();
                    if (node["telemetry_enabled"])
                        c.telemetry_enabled =
                            node["telemetry_enabled"].as<bool>();

                    configs_[key] = c;
                } catch (const std::exception& e) {
                    SPDLOG_ERROR(
                        "ConfigManager: Cringed while parsing '{}'. Error: {}",
                        entry.path().filename().string(), e.what());
                }
            }
        }

        // Ensure active key actually exists after disk load
        if (configs_.find(active_key_) == configs_.end()) {
            active_key_ = "default";
        }
    }

    auto save_config_to_disk(const config_key_t& key) -> void {
        auto it = configs_.find(key);
        if (it == configs_.end()) return;

        auto target_dir = get_config_dir();
        if (!std::filesystem::exists(target_dir)) {
            std::filesystem::create_directories(target_dir);
        }

        const auto& config = it->second;
        YAML::Emitter out;

        out << YAML::BeginMap;
        out << YAML::Key << "debug" << YAML::Value << config.debug;
        out << YAML::Key << "tts" << YAML::Value << config.tts;
        out << YAML::Key << "http_host" << YAML::Value << config.http_host;
        out << YAML::Key << "http_port" << YAML::Value << config.http_port;
        out << YAML::Key << "tts_language" << YAML::Value
            << config.tts_language;
        out << YAML::Key << "tts_voice" << YAML::Value << config.tts_voice;
        out << YAML::Key << "tts_rate" << YAML::Value << config.tts_rate;
        out << YAML::Key << "tts_pitch" << YAML::Value << config.tts_pitch;
        out << YAML::Key << "tts_volume" << YAML::Value << config.tts_volume;
        out << YAML::Key << "telemetry_enabled" << YAML::Value
            << config.telemetry_enabled;
        out << YAML::EndMap;

        std::filesystem::path file_path = target_dir / (key + ".yaml");
        std::ofstream fout(file_path);
        if (fout.is_open()) {
            fout << out.c_str();
            fout.close();
        }
    }

    auto save_all_configs_to_disk() -> void {
        for (const auto& [key, config] : configs_) {
            save_config_to_disk(key);
        }
    }

private:
    auto get_config_dir() const -> std::filesystem::path {
        const char* xdg_config = std::getenv("XDG_CONFIG_HOME");
        if (xdg_config && *xdg_config != '\0') {
            return std::filesystem::path(xdg_config) / "unchain" / "configs";
        }
        const char* home = std::getenv("HOME");
        if (!home) throw std::runtime_error("No $HOME environment variable.");
        return std::filesystem::path(home) / ".config" / "unchain" / "configs";
    }

private:
    std::unordered_map<config_key_t, Config> configs_;
    std::unordered_map<config_key_t, std::unordered_map<keycode_t, Command>>
        keymaps_;
    config_key_t active_key_;
};

}  // namespace Unchain
