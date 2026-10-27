#include "protocol.hpp"
#include "test_support.hpp"

#include <iostream>

using nlohmann::json;
using plainroot::agent_memory::MemoryStore;
using plainroot::agent_memory::handle_request;

int main() {
  try {
    TemporaryDirectory temporary;
    MemoryStore store((temporary.path() / "memory.sqlite3").string());

    const auto health = handle_request(
        json{{"protocol_version", 1}, {"op", "health"}}, store);
    require(health.value("ok", false), "health request should succeed");

    const auto put = handle_request(
        json{{"protocol_version", 1},
             {"op", "put"},
             {"project", "capitalism-game-root"},
             {"category", "goal"},
             {"content", "Resume the scripted agent experiment."}},
        store);
    require(put.value("ok", false), "valid create request should succeed");
    const auto memory = put.at("result").at("memory");
    require(memory.at("revision") == 1, "protocol should return memory revision");

    const auto search = handle_request(
        json{{"protocol_version", 1},
             {"op", "search"},
             {"project", "capitalism-game-root"},
             {"query", "scripted"},
             {"category", "goal"},
             {"source_kind", "user-confirmed"}},
        store);
    require(search.value("ok", false) &&
                search.at("result").at("memories").size() == 1,
            "search request should return the matching project memory");

    const auto list = handle_request(
        json{{"protocol_version", 1},
             {"op", "list"},
             {"project", "capitalism-game-root"},
             {"category", "goal"},
             {"source_kind", "user-confirmed"}},
        store);
    require(list.value("ok", false) &&
                list.at("result").at("memories").size() == 1,
            "list request should forward category and source-kind filters");

    const auto invalid_filter = handle_request(
        json{{"protocol_version", 1},
             {"op", "search"},
             {"project", "capitalism-game-root"},
             {"query", "scripted"},
             {"source_kind", "unknown"}},
        store);
    require(!invalid_filter.value("ok", true) &&
                invalid_filter.at("error").at("code") == "invalid_argument",
            "protocol should reject invalid source-kind filters");

    auto stale = handle_request(
        json{{"protocol_version", 1},
             {"op", "correct"},
             {"project", "capitalism-game-root"},
             {"id", memory.at("id")},
             {"expected_revision", 2},
             {"content", "stale"}},
        store);
    require(!stale.value("ok", true) &&
                stale.at("error").at("code") == "conflict",
            "protocol should expose optimistic revision conflicts");

    const auto unsupported = handle_request(
        json{{"protocol_version", 2}, {"op", "health"}}, store);
    require(!unsupported.value("ok", true) &&
                unsupported.at("error").at("code") == "unsupported_protocol",
            "unknown protocol versions should be rejected");

    std::cout << "memory protocol: ok\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "protocol test failed: " << error.what() << '\n';
    return 1;
  }
}
