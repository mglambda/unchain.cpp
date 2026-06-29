#pragma once

#include "events.hpp"
#include "queue.hpp"
#include <spdlog/spdlog.h>
#include <spdlog/fmt/fmt.h>
#include <libspeechd.h>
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
    // We pass the global event queue in so the background C-thread has a place to dump its callbacks
    explicit TTS(Concurrent::Queue<event_t>& queue) : event_queue_(queue) {
        init();
    }

    ~TTS() {
        if (spd_conn_) {
            spd_close(spd_conn_);
            SPDLOG_INFO("TTS: Severed connection to speech-dispatcher. The voices have finally stopped.");
        }
    }

    // --- THE PUBLIC API ---

    // 1. The basic raw string blast. Defaults to standard TEXT priority.
    auto speak(const std::string& text, TTSPriority priority = TTSPriority::TEXT) -> void {
        speak_raw(text, priority);
    }

    // 2. The std::print / fmt variadic flex. 
    // Example: tts.speak_fmt(TTSPriority::IMPORTANT, "Error: {} crashed again.", app_name);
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
    
    Concurrent::Queue<event_t>& event_queue_;
    SPDConnection* spd_conn_{nullptr};

    // Speech parameters. libspeechd expects values from -100 to +100.
    std::string language_{"en"};
    std::string voice_{"male1"};
    int rate_{0};   
    int pitch_{0};  
    int volume_{0}; 
};

} // namespace Unchain
