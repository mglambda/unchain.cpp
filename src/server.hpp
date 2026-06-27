#ifndef __SERVER_HPP__
#define __SERVER_HPP__

#include "commands.hpp"
#include "oatpp/core/Types.hpp"
#include "oatpp/core/macro/codegen.hpp"
#include "oatpp/web/protocol/http/outgoing/ResponseFactory.hpp"
#include "oatpp/web/server/api/ApiController.hpp"
#include "queue.hpp"
#include <spdlog/spdlog.h>

namespace Unchain {

// --- DTO Definition ---
#include OATPP_CODEGEN_BEGIN(DTO)
class SimulateClickFocusDTO : public oatpp::DTO {
    DTO_INIT(SimulateClickFocusDTO, DTO)
    DTO_FIELD(String, button);
    DTO_FIELD(Boolean, is_press);
};
#include OATPP_CODEGEN_END(DTO)

// --- Controller Definition ---
#include OATPP_CODEGEN_BEGIN(ApiController)

class Server : public oatpp::web::server::api::ApiController {
private:
    Concurrent::Queue<Command>& command_queue_;

public:
    Server(const std::shared_ptr<ObjectMapper>& objectMapper,
           Concurrent::Queue<Command>& queue)
        : oatpp::web::server::api::ApiController(objectMapper),
          command_queue_(queue) {}

    ENDPOINT("POST", "/v1/simulate_click_focus", simulate_click_focus,
             BODY_DTO(Object<SimulateClickFocusDTO>, body)) {
        SPDLOG_DEBUG("HTTP API: Received request to simulate click focus.");

        // If they provide a button, grab it. If not, left click it is. No cap.
        std::string btn_val = body->button ? body->button->c_str() : "left";

        SimulateClickFocus click_cmd{.button = btn_val,
                                     .is_press = body->is_press.getValue(true)};

        command_queue_.push(click_cmd);

        return createResponse(
            Status::CODE_200,
            "Queued. Not that it matters in the grand scheme of the universe.");
    }
};

#include OATPP_CODEGEN_END(ApiController)
} // end namespace
#endif
