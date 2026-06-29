#include "tts.hpp"
#include <spdlog/spdlog.h>

namespace Unchain {

// The cursed global state because libspeechd hates modern software
// architecture. This exists solely so the C-callbacks have a place to dump
// their events.
static Concurrent::Queue<Event>* g_tts_queue = nullptr;

auto TTS::init() -> void {
    SPDLOG_DEBUG("TTS: Attempting to wake the speech dispatcher daemon...");

    // Point the global trap to our instance's queue
    g_tts_queue = &event_queue_;

    // Open the socket. SPD_MODE_THREADED tells it to spawn its own unhinged
    // pthread.
    spd_conn_ = spd_open("unchain", "main", nullptr, SPD_MODE_THREADED);
    if (!spd_conn_) {
        SPDLOG_ERROR(
            "TTS: Failed to connect to speech-dispatcher. The silence is "
            "deafening.");
        return;
    }

    // Hook up the static C callbacks
    spd_conn_->callback_begin = on_speech_begin;
    spd_conn_->callback_end = on_speech_end;
    spd_conn_->callback_cancel = on_speech_cancel;

    // Beg the daemon to actually trigger the events we just registered
    spd_set_notification_on(spd_conn_, SPD_BEGIN);
    spd_set_notification_on(spd_conn_, SPD_END);
    spd_set_notification_on(spd_conn_, SPD_CANCEL);

    SPDLOG_INFO("TTS: Connected to speech-dispatcher. Big W.");
}

auto TTS::speak_raw(const std::string& text, TTSPriority priority) -> void {
    // Look up the live config state at this exact millisecond
    auto config = config_manager_.get_config();
    bool tts_enabled = config->tts.getValue(true);

    if (!tts_enabled) {
        // The Headless AI Bypass.
        // We ghost libspeechd and instantly fulfill the state machine's
        // emotional needs.
        size_t dummy_id = ++synthetic_msg_counter_;
        SPDLOG_DEBUG(
            "TTS: Muted by live config. Firing synthetic instant-completion events "
            "for Msg ID: {}",
            dummy_id);

        event_queue_.push(TTSStartEvent{dummy_id});
        event_queue_.push(TTSFinishedEvent{dummy_id});
        return;
    }

    if (!spd_conn_) {
        SPDLOG_WARN(
            "TTS: Tried to speak, but the connection is dead. Relatable.");
        return;
    }

    // Apply our stateful parameters before blasting the text to the daemon.
    // We do this every time because other clients might have messed with the
    // daemon's fragile state.
    spd_set_language(spd_conn_, config->tts_language.getValue("en").c_str());
    spd_set_synthesis_voice(spd_conn_, config->tts_voice.getValue("male1").c_str());
    spd_set_voice_rate(spd_conn_, config->tts_rate.getValue(0));
    spd_set_voice_pitch(spd_conn_, config->tts_pitch.getValue(0));
    spd_set_volume(spd_conn_, config->tts_volume.getValue(0));

    // Cast our type-safe enum back to their boomer macro integer
    SPDPriority spd_prio = static_cast<SPDPriority>(priority);

    // Fire and forget
    int msg_id = spd_say(spd_conn_, spd_prio, text.c_str());

    if (msg_id == -1) {
        SPDLOG_ERROR("TTS: Daemon rejected our speech payload. Tragic.");
    } else {
        SPDLOG_DEBUG("TTS: Shoved '{}' into the daemon queue. Msg ID: {}", text,
                     msg_id);
    }
}

// --- THE STATIC CALLBACK CATCHERS ---
// These run on the detached libspeechd background thread. Do NOT do heavy
// lifting here.

void TTS::on_speech_begin(size_t msg_id, size_t client_id,
                          SPDNotificationType type) {
    if (g_tts_queue) {
        g_tts_queue->push(TTSStartEvent{msg_id});
    }
}

void TTS::on_speech_end(size_t msg_id, size_t client_id,
                        SPDNotificationType type) {
    if (g_tts_queue) {
        g_tts_queue->push(TTSFinishedEvent{msg_id});
    }
}

void TTS::on_speech_cancel(size_t msg_id, size_t client_id,
                           SPDNotificationType type) {
    if (g_tts_queue) {
        g_tts_queue->push(TTSCancelEvent{msg_id});
    }
}

}  // namespace Unchain

