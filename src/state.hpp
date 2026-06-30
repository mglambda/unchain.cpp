#pragma once
#include "commands.hpp"
#include "atspi.hpp"
#include "config.hpp"
#include "events.hpp"
#include "queue.hpp"
#include "tts.hpp"
#include <array>
#include <libei.h>
#include <optional>
#include <poll.h>
#include <stdexcept>
#include <string>
#include <systemd/sd-bus.h>
#include <vector>

namespace Unchain {

struct FocusCacheItem {
    AtSpiPath path;
    std::chrono::steady_clock::time_point timestamp;
};

struct State {
    enum class PollIndex : size_t { Libei = 0, SessionBus = 1, AtSpiBus = 2 };

    explicit State(Concurrent::Queue<Event>& queue);
    State(const State&) = delete;
    State& operator=(const State&) = delete;
    State(State&& other) noexcept;
    State& operator=(State&& other) noexcept;
    ~State();

    auto get_bounding_box(const AtSpiPath& target)
        -> std::optional<BoundingBox>;
    auto wait_for_device() -> void;
    std::array<struct pollfd, 3> get_poll_fds() const;

    // --- The Ring Buffer Implementation ---
    // Reads the element currently at the head of the ring
    [[nodiscard]]
    auto get_current_focus() const -> std::optional<AtSpiPath>;

    // Inserts without shifting. If we haven't hit 10 items, just push.
    // If we have, wrap around and overwrite the oldest item.
    auto update_focus(AtSpiPath new_focus) -> void;
    [[nodiscard]]
    auto is_recently_focused(const std::string& path) const -> bool;

    auto dispatch_command(Command cmd) -> void;

    // --- System Context Handles ---
    struct ei* ei_ctx = nullptr;
    struct ei_device* pointer_device = nullptr;
    uint32_t ei_sequence_number = 1;
    sd_bus* session_bus = nullptr;
    sd_bus* atspi_bus = nullptr;
    sd_bus* atspi_bus_query = nullptr;

    // --- The Core Subsystems (Order of declaration is order of
    // initialization)
    // ---

    // 1. The message bus reference
    Concurrent::Queue<Event>& event_queue_;

    // 2. The configuration engine
    ConfigManager config_manager;

    // 3. The speech engine (Depends on 1 and 2 being fully allocated first)
    TTS tts;

private:
    static constexpr std::chrono::milliseconds DEDUPE_THRESHOLD{50};
    static constexpr size_t MAX_CACHE_SIZE = 10;

    // invariant: focus_cache is always chronologically sorted.
    // focus_cache.front() is the oldest focused item in the cache.
    // focus_cache.back() is the most recent focused item.
    std::vector<FocusCacheItem> focus_cache;
    // this is for e.g. firefox DOM nodes or similar. it shadows the focus_cache
    std::optional<AtSpiPath> virtual_focus;
};

// Global injector helpers
auto inject_pointer_event(Unchain::State& state, int32_t x, int32_t y,
                          const std::string& button, bool is_press) -> void;
auto inject_pointer_click(Unchain::State& state, int32_t x, int32_t y,
                          const std::string& button) -> void;

}  // namespace Unchain
