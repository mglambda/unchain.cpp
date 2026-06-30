#pragma once
#include "commands.hpp"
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

// The filthy web/disk boundary object
class Config : public oatpp::DTO {
    DTO_INIT(Config, DTO)

    DTO_FIELD(Boolean, debug) = false;
    DTO_FIELD(Boolean, tts) = true;
    DTO_FIELD(String, http_host) = "127.0.0.1";
    DTO_FIELD(Int32, http_port) = 8123;
    
    DTO_FIELD(String, tts_language) = "en";
    DTO_FIELD(String, tts_voice) = "male1";
    DTO_FIELD(Int32, tts_rate) = 0;
    DTO_FIELD(Int32, tts_pitch) = 0;
    DTO_FIELD(Int32, tts_volume) = 0;

    DTO_FIELD(Boolean, telemetry_enabled) = false;
};

// The pure, untainted domain object for the rest of your app
struct RuntimeConfig {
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

using config_key_t = std::string;

struct ConfigManager {
    ConfigManager() {
        SPDLOG_DEBUG(
            "ConfigManager: Initializing system. Spinning up the baseline "
            "default void.");

        auto default_config = Config::createShared();
        configs_["default"] = default_config;
        active_config_ = default_config;
        active_key_ = "default";

        auto target_dir = get_config_dir();
        if (!std::filesystem::exists(target_dir)) {
            SPDLOG_INFO(
                "ConfigManager: Virgin filesystem detected. We are claiming "
                "this territory.");
            save_all_configs_to_disk();
        } else {
            load_configs_from_disk();
        }
    }

    // THE GLOW UP: Returns a pure struct. The ONLY place getValue() exists.
    auto get_config() const -> RuntimeConfig {
        RuntimeConfig rc;
        if (!active_config_) return rc; // Paranoia check so we don't crash

        rc.debug = active_config_->debug.getValue(false);
        rc.tts = active_config_->tts.getValue(true);
        rc.http_host = active_config_->http_host.getValue("127.0.0.1");
        rc.http_port = active_config_->http_port.getValue(8123);
        
        rc.tts_language = active_config_->tts_language.getValue("en");
        rc.tts_voice = active_config_->tts_voice.getValue("male1");
        rc.tts_rate = active_config_->tts_rate.getValue(0);
        rc.tts_pitch = active_config_->tts_pitch.getValue(0);
        rc.tts_volume = active_config_->tts_volume.getValue(0);
        
        rc.telemetry_enabled = active_config_->telemetry_enabled.getValue(false);

        return rc;
    }

    // If your HTTP API needs the raw Oat++ object to serialize back to JSON
    // you can use this, but DO NOT use it in your screenreader logic.
    auto get_raw_dto() const -> oatpp::Object<Config> { return active_config_; }

    auto add_config(const config_key_t& key, oatpp::Object<Config> config)
        -> void {
        if (!config) {
            SPDLOG_WARN(
                "ConfigManager: Bruh, you tried to insert a nullptr for key "
                "'{}'. Denied.",
                key);
            return;
        }
        SPDLOG_DEBUG("ConfigManager: Mapping config profile for key: '{}'", key);
        configs_[key] = config;
    }

    auto patch_config(const config_key_t& key, oatpp::Object<Config> patch)
        -> void {
        auto it = configs_.find(key);
        if (it == configs_.end()) {
            SPDLOG_DEBUG(
                "ConfigManager: Profile '{}' missing. Cloning default as base "
                "layer.",
                key);
            auto new_config = Config::createShared();
            
            new_config->debug = configs_["default"]->debug;
            new_config->tts = configs_["default"]->tts;
            new_config->http_host = configs_["default"]->http_host;
            new_config->http_port = configs_["default"]->http_port;
            
            new_config->tts_language = configs_["default"]->tts_language;
            new_config->tts_voice = configs_["default"]->tts_voice;
            new_config->tts_rate = configs_["default"]->tts_rate;
            new_config->tts_pitch = configs_["default"]->tts_pitch;
            new_config->tts_volume = configs_["default"]->tts_volume;
            
            new_config->telemetry_enabled = configs_["default"]->telemetry_enabled;

            configs_[key] = new_config;
            it = configs_.find(key);
        }

        auto& target = it->second;

        if (patch->debug) target->debug = patch->debug;
        if (patch->tts) target->tts = patch->tts;
        if (patch->http_host) target->http_host = patch->http_host;
        if (patch->http_port) target->http_port = patch->http_port;
        
        if (patch->tts_language) target->tts_language = patch->tts_language;
        if (patch->tts_voice) target->tts_voice = patch->tts_voice;
        if (patch->tts_rate) target->tts_rate = patch->tts_rate;
        if (patch->tts_pitch) target->tts_pitch = patch->tts_pitch;
        if (patch->tts_volume) target->tts_volume = patch->tts_volume;
        
        if (patch->telemetry_enabled) target->telemetry_enabled = patch->telemetry_enabled;

        SPDLOG_DEBUG(
            "ConfigManager: Layered patch successfully applied to profile: "
            "'{}'",
            key);
    }

    auto select_config(const config_key_t& key) -> void {
        if (key == active_key_) return;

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

    auto has_config(const config_key_t& key) const -> bool {
        return configs_.find(key) != configs_.end();
    }

    auto load_configs_from_disk() -> void {
        auto target_dir = get_config_dir();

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

        SPDLOG_DEBUG("ConfigManager: Scanning '{}' for application profiles...",
                     target_dir.string());

        for (const auto& entry :
             std::filesystem::directory_iterator(target_dir)) {
            if (entry.is_regular_file() &&
                entry.path().extension() == ".yaml") {
                config_key_t key = entry.path().stem().string();

                try {
                    YAML::Node node = YAML::LoadFile(entry.path().string());
                    auto config = Config::createShared();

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

                    if (node["telemetry_enabled"])
                        config->telemetry_enabled = node["telemetry_enabled"].as<bool>();

                    add_config(key, config);
                    SPDLOG_DEBUG(
                        "ConfigManager: Successfully ingested disk profile: "
                        "'{}'",
                        key);
                } catch (const std::exception& e) {
                    SPDLOG_ERROR(
                        "ConfigManager: Cringed while parsing '{}'. Corrupted "
                        "syntax? Error: {}",
                        entry.path().filename().string(), e.what());
                }
            }
        }
        select_config(active_key_);
    }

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
            
        out << YAML::Key << "telemetry_enabled" << YAML::Value
            << config->telemetry_enabled.getValue(false);
        out << YAML::EndMap;

        std::filesystem::path file_path = target_dir / (key + ".yaml");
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
    std::unordered_map<config_key_t, oatpp::Object<Config>> configs_;
    oatpp::Object<Config> active_config_;
    config_key_t active_key_;
};

}  // namespace Unchain

