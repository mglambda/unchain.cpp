#pragma once

#include <array>
#include <string>
#include <vector>
#include <optional>
#include <libei.h>
#include <poll.h>
#include <stdexcept>
#include <systemd/sd-bus.h>

namespace Unchain {

struct AtSpiPath {
    std::string bus_name;
    std::string object_path;
};

class State {
public:
    enum class PollIndex : size_t {
        Libei = 0,
        SessionBus = 1,
        AtSpiBus = 2  
    };

    State();
    State(const State&) = delete;
    State& operator=(const State&) = delete;
    State(State&& other) noexcept;
    State& operator=(State&& other) noexcept;
    ~State();

    auto wait_for_device() -> void;
    
    std::array<struct pollfd, 3> get_poll_fds() const;

    // Inline helper because calling focus_cache.front() manually was apparently too much labor fr fr
    [[nodiscard]] auto get_current_focus() const -> std::optional<AtSpiPath> {
        if (focus_cache.empty()) {
            return std::nullopt;
        }
        return focus_cache.front();
    }

    struct ei* ei_ctx = nullptr;
    struct ei_device* pointer_device = nullptr;
    uint32_t ei_sequence_number = 1;
    sd_bus* session_bus = nullptr;
    sd_bus* atspi_bus = nullptr;  

    std::vector<AtSpiPath> focus_cache;
};

}  // namespace Unchain

