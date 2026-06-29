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

#include OATPP_CODEGEN_BEGIN(DTO)

namespace Unchain {

class Config : public oatpp::DTO {
    DTO_INIT(Config, DTO)

    DTO_FIELD(Boolean, debug) = false;
    DTO_FIELD(Boolean, tts) = true;
    DTO_FIELD(String, http_host) = "127.0.0.1";
    DTO_FIELD(Int32, http_port) = 8123;

    // The newly migrated TTS parameters
    DTO_FIELD(String, tts_language) = "en";
    DTO_FIELD(String, tts_voice) = "male1";
    DTO_FIELD(Int32, tts_rate) = 0;
    DTO_FIELD(Int32, tts_pitch) = 0;
    DTO_FIELD(Int32, tts_volume) = 0;
};

}  // namespace Unchain

#include OATPP_CODEGEN_END(DTO)

namespace Unchain {

using config_key_t = std::string;

struct ConfigManager {
    ConfigManager() {
        SPDLOG_DEBUG(
            "ConfigManager: Initializing system. Spinning up the baseline "
            "default void.");

        // 1. Seed the default state so we don't instantly segfault
        auto default_config = Config::createShared();
        configs_["default"] = default_config;
        active_config_ = default_config;
        active_key_ = "default";

        // 2. The Virgin Init Check
        auto target_dir = get_config_dir();
        if (!std::filesystem::exists(target_dir)) {
            SPDLOG_INFO(
                "ConfigManager: Virgin filesystem detected. We are claiming "
                "this territory.");
            // This will automatically create the directories and dump our
            // default config to disk
            save_all_configs_to_disk();
        } else {
            // 3. The disk is already tainted. Read what's on it.
            load_configs_from_disk();
        }
    }

    // Returns the currently active configuration structure
    auto get_config() const -> oatpp::Object<Config> { return active_config_; }

    // Ingests an app-specific configuration because default settings are mid
    auto add_config(const config_key_t& key, oatpp::Object<Config> config)
        -> void {
        if (!config) {
            SPDLOG_WARN(
                "ConfigManager: Bruh, you tried to insert a nullptr for key "
                "'{}'. Denied.",
                key);
            return;
        }
        SPDLOG_DEBUG("ConfigManager: Mapping config profile for key: '{}'",
                     key);
        configs_[key] = config;
    }

    // The Photoshop-layer update method you're begging for
    auto patch_config(const config_key_t& key, oatpp::Object<Config> patch)
        -> void {
        auto it = configs_.find(key);

        if (it == configs_.end()) {
            SPDLOG_DEBUG(
                "ConfigManager: Profile '{}' missing. Cloning default as base "
                "layer.",
                key);
            auto new_config = Config::createShared();
            
            // Deep copy the default config's values manually so we don't share
            // memory references
            new_config->debug = configs_["default"]->debug;
            new_config->tts = configs_["default"]->tts;
            new_config->http_host = configs_["default"]->http_host;
            new_config->http_port = configs_["default"]->http_port;
            
            new_config->tts_language = configs_["default"]->tts_language;
            new_config->tts_voice = configs_["default"]->tts_voice;
            new_config->tts_rate = configs_["default"]->tts_rate;
            new_config->tts_pitch = configs_["default"]->tts_pitch;
            new_config->tts_volume = configs_["default"]->tts_volume;

            configs_[key] = new_config;
            it = configs_.find(key);
        }

        auto& target = it->second;

        // Oatpp fields are smart wrappers. If they exist in the patch payload,
        // we overwrite.
        if (patch->debug) target->debug = patch->debug;
        if (patch->tts) target->tts = patch->tts;
        if (patch->http_host) target->http_host = patch->http_host;
        if (patch->http_port) target->http_port = patch->http_port;

        if (patch->tts_language) target->tts_language = patch->tts_language;
        if (patch->tts_voice) target->tts_voice = patch->tts_voice;
        if (patch->tts_rate) target->tts_rate = patch->tts_rate;
        if (patch->tts_pitch) target->tts_pitch = patch->tts_pitch;
        if (patch->tts_volume) target->tts_volume = patch->tts_volume;

        SPDLOG_DEBUG(
            "ConfigManager: Layered patch successfully applied to profile: "
            "'{}'",
            key);
    }

    // The logic core that orchestrates hot-swapping configurations on the fly
    auto select_config(const config_key_t& key) -> void {
        if (key == active_key_) {
            // Already active. Prevents flooding your terminal with useless
            // noise.
            return;
        }

        auto it = configs_.find(key);
        if (it != configs_.end()) {
            active_config_ = it->second;
            active_key_ = key;
            spdlog::info(
                "Config swapped successfully to application profile: '{}'",
                key);
        } else {
            SPDLOG_DEBUG(
                "ConfigManager: Requested profile '{}' is missing. Ghosting to "
                "default.",
                key);
            if (active_key_ != "default") {
                active_config_ = configs_["default"];
                active_key_ = "default";
                spdlog::info("Config swapped back to default system profile.");
            }
        }
    }

    // Check if a configuration exists before blindly deploying it
    auto has_config(const config_key_t& key) const -> bool {
        return configs_.find(key) != configs_.end();
    }

    auto load_configs_from_disk() -> void {
        // 1. Resolve directory using our shiny new helper
        auto target_dir = get_config_dir();

        // 2. Create the directory tree if it got wiped or doesn't exist yet
        try {
            if (!std::filesystem::exists(target_dir)) {
                SPDLOG_INFO(
                    "ConfigManager: Target directory '{}' missing. Creating "
                    "it.",
                    target_dir.string());
                std::filesystem::create_directories(target_dir);
            }
        } catch (const std::filesystem::filesystem_error& e) {
            SPDLOG_ERROR(
                "ConfigManager: Failed to create directories: {}. This is an "
                "L.",
                e.what());
            return;
        }

        // 3. Scan the directory for your custom yaml files
        SPDLOG_DEBUG("ConfigManager: Scanning '{}' for application profiles...",
                     target_dir.string());

        for (const auto& entry :
             std::filesystem::directory_iterator(target_dir)) {
            if (entry.is_regular_file() &&
                entry.path().extension() == ".yaml") {
                // Extracts the filename without .yaml
                config_key_t key = entry.path().stem().string();

                try {
                    // 4. Parse the file via yaml-cpp
                    YAML::Node node = YAML::LoadFile(entry.path().string());
                    auto config = Config::createShared();

                    // Map fields manually.
                    // If the node doesn't exist, it harmlessly skips,
                    // preserving the DTO default.
                    if (node["debug"]) config->debug = node["debug"].as<bool>();
                    if (node["tts"]) config->tts = node["tts"].as<bool>();
                    if (node["http_host"])
                        config->http_host =
                            node["http_host"].as<std::string>().c_str();
                    if (node["http_port"])
                        config->http_port = node["http_port"].as<int>();

                    if (node["tts_language"])
                        config->tts_language =
                            node["tts_language"].as<std::string>().c_str();
                    if (node["tts_voice"])
                        config->tts_voice =
                            node["tts_voice"].as<std::string>().c_str();
                    if (node["tts_rate"])
                        config->tts_rate = node["tts_rate"].as<int>();
                    if (node["tts_pitch"])
                        config->tts_pitch = node["tts_pitch"].as<int>();
                    if (node["tts_volume"])
                        config->tts_volume = node["tts_volume"].as<int>();

                    // Overwrite or insert into our internal map
                    add_config(key, config);
                    SPDLOG_DEBUG(
                        "ConfigManager: Successfully ingested disk profile: "
                        "'{}'",
                        key);

                } catch (const std::exception& e) {
                    // Someone definitely messed up a tab or a colon
                    SPDLOG_ERROR(
                        "ConfigManager: Cringed while parsing '{}'. Corrupted "
                        "syntax? Error: {}",
                        entry.path().filename().string(), e.what());
                }
            }
        }

        // 5. Ensure the pointer updates to the newly loaded default profile if
        // it was found on disk
        select_config(active_key_);
    }

    // The targeted strike. Overwrites a single config file with extreme
    // prejudice.
    auto save_config_to_disk(const config_key_t& key) -> void {
        auto it = configs_.find(key);
        if (it == configs_.end()) {
            SPDLOG_ERROR(
                "ConfigManager: Tried to save profile '{}' but it literally "
                "doesn't exist in memory. Delulu.",
                key);
            return;
        }

        auto target_dir = get_config_dir();
        if (!std::filesystem::exists(target_dir)) {
            std::filesystem::create_directories(target_dir);
        }

        auto config = it->second;
        YAML::Emitter out;

        // Emitting YAML manually because C++ reflection is still a myth
        out << YAML::BeginMap;
        out << YAML::Key << "debug" << YAML::Value
            << config->debug.getValue(false);
        out << YAML::Key << "tts" << YAML::Value << config->tts.getValue(true);
        out << YAML::Key << "http_host" << YAML::Value
            << config->http_host.getValue("");
        out << YAML::Key << "http_port" << YAML::Value
            << config->http_port.getValue(0);

        out << YAML::Key << "tts_language" << YAML::Value
            << config->tts_language.getValue("");
        out << YAML::Key << "tts_voice" << YAML::Value
            << config->tts_voice.getValue("");
        out << YAML::Key << "tts_rate" << YAML::Value
            << config->tts_rate.getValue(0);
        out << YAML::Key << "tts_pitch" << YAML::Value
            << config->tts_pitch.getValue(0);
        out << YAML::Key << "tts_volume" << YAML::Value
            << config->tts_volume.getValue(0);
        out << YAML::EndMap;

        std::filesystem::path file_path = target_dir / (key + ".yaml");

        // std::ofstream defaults to truncating (brutal overwrite). It shows
        // absolutely no mercy.
        std::ofstream fout(file_path);
        if (!fout.is_open()) {
            SPDLOG_ERROR(
                "ConfigManager: OS denied write permission for '{}'. Typical.",
                file_path.string());
            return;
        }

        fout << out.c_str();
        fout.close();

        SPDLOG_DEBUG(
            "ConfigManager: Successfully obliterated and rewrote '{}'.",
            file_path.filename().string());
    }

    // The carpet bomb. Saves everything currently in RAM.
    auto save_all_configs_to_disk() -> void {
        SPDLOG_INFO(
            "ConfigManager: Dumping all active configurations to disk...");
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
        if (!home) {
            throw std::runtime_error(
                "No $HOME environment variable. We are literally in the void.");
        }
        return std::filesystem::path(home) / ".config" / "unchain" / "configs";
    }

private:
    // Kept at the bottom because organization somehow matters in this
    // simulation
    std::unordered_map<config_key_t, oatpp::Object<Config>> configs_;
    oatpp::Object<Config> active_config_;
    config_key_t active_key_;
};

}  // namespace Unchain
