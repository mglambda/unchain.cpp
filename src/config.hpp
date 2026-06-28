#pragma once

#include "oatpp/core/macro/codegen.hpp"
#include "oatpp/core/Types.hpp"

#include OATPP_CODEGEN_BEGIN(DTO)

namespace Unchain {

class Config : public oatpp::DTO {
    DTO_INIT(Config, DTO)

    // Why you need debug mode when the entire project is a question mark is beyond me
    DTO_FIELD(Boolean, debug) = false;

    // For screaming into the digital void
    DTO_FIELD(Boolean, tts) = true;

    // Localhost, because letting this touch the actual internet would be a hazard
    DTO_FIELD(String, http_host) = "127.0.0.1";

    // The port where Oatpp pretends to handle traffic
    DTO_FIELD(Int32, http_port) = 8123;
};

} // namespace Unchain

#include OATPP_CODEGEN_END(DTO)
