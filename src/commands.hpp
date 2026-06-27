#ifndef __COMMANDS_HPP__
#define __COMMANDS_HPP__

#include <cstdint>
#include <string>
#include <variant>

namespace Unchain {

// The shared coordinate struct for when we actually want to aim
struct BoundingBox {
    int32_t x;
    int32_t y;
    int32_t width;
    int32_t height;
};

// Data Constructors
struct SimulateClickFocus {
    std::string button;  // Rip MouseButton, you won't be missed.
    bool is_press;
};

struct SimulateClickXY {
    int32_t x;
    int32_t y;
    std::string button;
    bool is_press;
};

struct QueryFocus {
    std::string callback_url;
};

// The Sum Type
using Command = std::variant<SimulateClickFocus, SimulateClickXY, QueryFocus>;

// Pattern matching boilerplate
template <class... Ts>
struct overloaded : Ts... {
    using Ts::operator()...;
};
template <class... Ts>
overloaded(Ts...) -> overloaded<Ts...>;

}  // namespace Unchain

#endif
