#pragma once

#include "memory_store.hpp"

#include <nlohmann/json.hpp>

namespace plainroot::agent_memory {

nlohmann::json handle_request(const nlohmann::json& request,
                             MemoryStore& store);
nlohmann::json protocol_error(std::string code, std::string message);
nlohmann::json protocol_invalid_json(std::string message);

}  // namespace plainroot::agent_memory
