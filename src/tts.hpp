#pragma once

#include "config.hpp"
#include "events.hpp"
#include "queue.hpp"
#include <libspeechd.h>
#include <spdlog/fmt/fmt.h>
#include <spdlog/spdlog.h>
#include <string>

namespace Unchain {

// Wrapping Speech Dispatcher's cursed magic numbers into a type-safe enum.
// Because we aren't writing C in 1999.
enum class TTSPriority {
    IMPORTANT = SPD_IMPORTANT,
    MESSAGE = SPD_MESSAGE,
    TEXT = SPD_TEXT
};

struct TTS {
public:
    // We pass the global event queue and the config manager as the absolute source of truth
    explicit TTS(Concurrent::Queue<Event>& queue, const ConfigManager& config_manager) 
        : event_queue_(queue), config_manager_(config_manager) {
        init();
    }

    ~TTS() {
        if (spd_conn_) {
            spd_close(spd_conn_);
            SPDLOG_INFO(
                "TTS: Severed connection to speech-dispatcher. The voices have "
                "finally stopped.");
        }
    }

    // --- THE PUBLIC API ---

    // The clean public API: No more annoying tts_enabled boolean flag!
    auto speak(const std::string& text, TTSPriority priority = TTSPriority::TEXT) -> void {
        speak_raw(text, priority);
    }

    template <typename... Args>
    auto speak_fmt(TTSPriority priority, fmt::format_string<Args...> format_str, Args&&... args) -> void {
        std::string payload = fmt::format(format_str, std::forward<Args>(args)...);
        speak_raw(payload, priority);
    }

    // Violently interrupt whatever the daemon is currently saying
    auto stop() -> void {
        if (!spd_conn_) return;
        spd_cancel(spd_conn_);
        SPDLOG_DEBUG("TTS: Shushed the synthesizer.");
    }

private:
    // --- THE GRIMY IMPLEMENTATION DETAILS ---
    auto init() -> void;

    // The actual bridge to the C-library
    auto speak_raw(const std::string& text, TTSPriority priority) -> void;

    // --- THE C-CALLBACK CATCHERS ---
    // These MUST be static so we can pass them as raw function pointers to libspeechd.
    static void on_speech_begin(size_t msg_id, size_t client_id, SPDNotificationType type);
    static void on_speech_end(size_t msg_id, size_t client_id, SPDNotificationType type);
    static void on_speech_cancel(size_t msg_id, size_t client_id, SPDNotificationType type);

    // --- THE STATE ---
    size_t synthetic_msg_counter_{900000};  // Start high to avoid colliding with real libspeechd IDs
    
    Concurrent::Queue<Event>& event_queue_;
    const ConfigManager& config_manager_;
    SPDConnection* spd_conn_{nullptr};
};

}  // namespace Unchain

