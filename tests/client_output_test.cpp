#include "client_output.hpp"

#include <iostream>
#include <stdexcept>

using nlohmann::json;
using plainroot::agent_memory::compact_records_json;

namespace {

void require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

}  // namespace

int main() {
  try {
    const json response = {
        {"result",
         {{"memories",
           json::array({json{{"id", 8},
                             {"category", "finding"},
                             {"content", "The editor uses a bounded file reader."},
                             {"source_kind", "project-file"},
                             {"source_ref", "plainroot-editor/README.md"},
                             {"revision", 3}}})}}}};

    const auto output = compact_records_json(response, "search", "README");
    const auto records = json::parse(output);
    const auto& record = records.at(0);
    require(record.at("id") == 8 && record.at("category") == "finding" &&
                record.at("revision") == 3 &&
                record.at("source_kind") == "project-file",
            "compact output should include retrieval metadata");
    require(record.at("matched_in") == json::array({"source_ref"}),
            "compact search should identify the matching field");
    require(record.at("preview") == "The editor uses a bounded file reader.",
            "compact output should include a normalized content preview");

    const json long_response = {
        {"result",
         {{"memories",
           json::array({json{{"id", 9},
                             {"category", "handoff"},
                             {"content", std::string(119, 'a') + "שלום xyz"},
                             {"source_kind", "agent-proposed"},
                             {"source_ref", nullptr},
                             {"revision", 1}}})}}}};
    const auto long_record = json::parse(
        compact_records_json(long_response, "list")).at(0);
    require(long_record.at("preview").get<std::string>().ends_with("…"),
            "preview should truncate with an ellipsis");

    const json empty_response = {{"result", {{"memories", json::array()}}}};
    require(compact_records_json(empty_response, "list") == "[]\n",
            "empty compact results should emit an empty JSON array");

    std::cout << "compact client output: ok\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "client output test failed: " << error.what() << '\n';
    return 1;
  }
}
