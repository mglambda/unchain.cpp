#pragma once

#include "commands.hpp"
#include "config.hpp"
#include "oatpp/core/Types.hpp"
#include "oatpp/core/macro/codegen.hpp"
#include "oatpp/web/protocol/http/outgoing/ResponseFactory.hpp"
#include "oatpp/web/server/api/ApiController.hpp"
#include "queue.hpp"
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

struct Server : public oatpp::web::server::api::ApiController {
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

    // Endpoint to switch the active profile on the fly
    ENDPOINT("POST", "/v1/config/select/{profile_key}", select_config_profile,
             PATH(String, profile_key)) {
        SPDLOG_DEBUG("HTTP API: Request to select profile: '{}'",
                     profile_key->c_str());

        // Cast Oatpp String wrapper down to our freedom-loving config_key_t
        // (std::string)
        Unchain::config_key_t key = profile_key->c_str();

        // Push to your main thread command queue
        command_queue_.push(Unchain::SelectConfigCommand{.profile_key = key});

        return createResponse(Status::CODE_200, "Profile swap queued. No cap.");
    }

    // Endpoint to update or insert a configuration payload
    ENDPOINT("POST", "/v1/config/update/{profile_key}", update_config_profile,
             PATH(String, profile_key),
             BODY_DTO(Object<Unchain::Config>, config_dto)) {
        SPDLOG_DEBUG("HTTP API: Request to update profile payload for: '{}'",
                     profile_key->c_str());

        if (!config_dto) {
            return createResponse(Status::CODE_400,
                                  "Payload is literally empty, bruh.");
        }

        Unchain::config_key_t key = profile_key->c_str();

        // Push the update command containing the data payload
        command_queue_.push(Unchain::UpdateConfigCommand{
            .profile_key = key, .config_data = config_dto});

        return createResponse(Status::CODE_200, "Profile update queued. Real.");
    }

    ENDPOINT("POST", "/v1/config/save", save_configs_to_disk,
             QUERY(String, config)) {
        SPDLOG_DEBUG(
            "HTTP API: Save request received. Begging the OS for write "
            "access.");

        Unchain::SaveConfigCommand cmd;

        // Oatpp String wrappers are cursed, so we check if it actually holds
        // data
        if (config && config->c_str() != nullptr &&
            std::string(config->c_str()) != "") {
            cmd.config_key = config->c_str();
        } else {
            cmd.config_key = std::nullopt;
        }

        command_queue_.push(cmd);

        return createResponse(Status::CODE_200,
                              "Save command shoved into the void. Slay.");
    }

private:
    Concurrent::Queue<Command>& command_queue_;
};

#include OATPP_CODEGEN_END(ApiController)

}  // namespace Unchain
