#pragma once

#include <nlohmann/json.hpp>

#include <string>

namespace plainroot::agent_memory {

nlohmann::json send_request(const std::string& socket_path,
                            const nlohmann::json& request);

}  // namespace plainroot::agent_memory
