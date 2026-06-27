#ifndef __SERVER_HPP__
#define __SERVER_HPP__

#include <spdlog/spdlog.h>
#include "oatpp/core/macro/codegen.hpp"
#include "oatpp/web/server/api/ApiController.hpp"
#include "oatpp/core/Types.hpp"
#include "oatpp/web/protocol/http/outgoing/ResponseFactory.hpp"
#include "commands.hpp"
#include "queue.hpp" 

namespace Unchain {

// --- DTO Definition ---
#include OATPP_CODEGEN_BEGIN(DTO)
class SimulateClickFocusDTO : public oatpp::DTO {
    DTO_INIT(SimulateClickFocusDTO, DTO)
    DTO_FIELD(Enum<MouseButton>, button);
    DTO_FIELD(Boolean, is_press);
};
#include OATPP_CODEGEN_END(DTO)

// --- Controller Definition ---
// THE FIX: We have to wrap the entire controller in these macros
// so the preprocessor actually translates the ENDPOINT keyword.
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

        // The absolute state of Oat++ Enum wrappers. 
        // We have to manually dereference it if it's not null.
        SimulateClickFocus click_cmd{
            .button = body->button ? *body->button : MouseButton::Left,
            .is_press = body->is_press.getValue(true)
        };

        command_queue_.push(click_cmd);

        return createResponse(Status::CODE_200, "Command queued successfully.");
    }
};

#include OATPP_CODEGEN_END(ApiController)

} // namespace Unchain

#endif

