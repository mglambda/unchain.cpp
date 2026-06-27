#pragma once

#include <array>
#include <libei.h>
#include <poll.h>
#include <stdexcept>
#include <systemd/sd-bus.h>

namespace Unchain {
	
class State {
public:
    enum class PollIndex : size_t {
        Libei = 0,
        SessionBus = 1,
        AtSpiBus = 2  // The new wiretap
    };

    State();
    State(const State&) = delete;
    State& operator=(const State&) = delete;
    State(State&& other) noexcept;
    State& operator=(State&& other) noexcept;
    ~State();

    auto wait_for_device() -> void;

    // Upped to 3 because our footprint is growing like a tumor
    std::array<struct pollfd, 3> get_poll_fds() const;

    struct ei* ei_ctx = nullptr;
    struct ei_device* pointer_device = nullptr;
    uint32_t ei_sequence_number = 1;

    sd_bus* session_bus =
        nullptr;  // Renamed so you don't completely lose the plot
    sd_bus* atspi_bus = nullptr;  // The dedicated AT-SPI connection
};

} // end namespace
