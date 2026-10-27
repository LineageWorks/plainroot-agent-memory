#pragma once

#include <nlohmann/json.hpp>

#include <optional>
#include <string>
#include <string_view>

namespace plainroot::agent_memory {

std::string compact_records_json(
    const nlohmann::json& response, std::string_view operation,
    std::optional<std::string_view> search_query = std::nullopt);

}  // namespace plainroot::agent_memory
