#pragma once

#include "commands.hpp"
#include "oatpp/core/Types.hpp"
#include "oatpp/core/macro/codegen.hpp"
#include "oatpp/web/protocol/http/outgoing/ResponseFactory.hpp"
#include "oatpp/web/server/api/ApiController.hpp"
#include "queue.hpp"
#include "config.hpp"
#include <future>
#include <optional>
#include <spdlog/spdlog.h>

namespace Unchain {

// --- DTO Definitions ---
#include OATPP_CODEGEN_BEGIN(DTO)

class SimulateClickFocusDTO : public oatpp::DTO {
    DTO_INIT(SimulateClickFocusDTO, DTO)
    DTO_FIELD(String, button);
    DTO_FIELD(Int32, x_offset);
    DTO_FIELD(Int32, y_offset);
};

// DTO for the optional input
class AtSpiPathDTO : public oatpp::DTO {
    DTO_INIT(AtSpiPathDTO, DTO)
    DTO_FIELD(String, bus_name);
    DTO_FIELD(String, object_path);
};

// DTO for the output
class BoundingBoxDTO : public oatpp::DTO {
    DTO_INIT(BoundingBoxDTO, DTO)
    DTO_FIELD(Int32, x);
    DTO_FIELD(Int32, y);
    DTO_FIELD(Int32, width);
    DTO_FIELD(Int32, height);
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
        std::string btn_val = body->button ? body->button->c_str() : "left";
        int32_t x_off = body->x_offset.getValue(0);
        int32_t y_off = body->y_offset.getValue(0);

        command_queue_.push(SimulateClickFocus{
            .button = btn_val, .x_offset = x_off, .y_offset = y_off});

        return createResponse(Status::CODE_200, "Queued.");
    }

    ENDPOINT("POST", "/v1/bounding_box", get_bounding_box_endpoint,
             BODY_DTO(Object<AtSpiPathDTO>, body)) {
        // 1. Setup the promise/future pipe
        std::promise<std::optional<BoundingBox>> promise;
        auto future = promise.get_future();

        // 2. Wrap it in a command and push to the queue
        // Note: We are moving the promise into the command
        command_queue_.push(GetBoundingBox{std::move(promise)});

        // 3. BLOCK the HTTP thread until the main thread fulfills the promise
        auto bbox = future.get();

        // 4. If failure, return empty dict / null response
        if (!bbox) {
            return createResponse(Status::CODE_204, "No results.");
        }

        // 5. Serialize and return
        auto dto = BoundingBoxDTO::createShared();
        dto->x = bbox->x;
        dto->y = bbox->y;
        dto->width = bbox->width;
        dto->height = bbox->height;

        return createDtoResponse(Status::CODE_200, dto);
    }
};

#include OATPP_CODEGEN_END(ApiController)

}  // namespace Unchain
