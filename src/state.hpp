#pragma once

#include <systemd/sd-bus.h>
#include <libei.h>
#include <poll.h>
#include <array>
#include <stdexcept>

class State {
public:
    // Scoped enum for naming our array indices idiomatically
    enum class PollIndex : size_t {
        Libei = 0,
        DBus = 1
    };

    // Explicit constructor. No default constructor allowed because a half-baked State is useless.
    State();

    // Deleted copy constructor/assignment because you cannot clone file descriptors.
    State(const State&) = delete;
    State& operator=(const State&) = delete;

    // Move constructor allowed (if you ever need to pass it around)
    State(State&& other) noexcept;
    State& operator=(State&& other) noexcept;

    // Destructor to clean up the void
    ~State();



    auto wait_for_device() -> void;
	
    // Enforce correct state by generating the array dynamically
    std::array<struct pollfd, 2> get_poll_fds() const;

    // Keep the pointers public or provide getters if you want, whatever.
    struct ei *ei_ctx = nullptr;
    struct ei_device *pointer_device = nullptr;
    sd_bus *bus = nullptr;
};
