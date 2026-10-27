#include "client_output.hpp"

#include <array>
#include <stdexcept>
#include <utility>

namespace plainroot::agent_memory {
namespace {

using Json = nlohmann::json;

constexpr std::size_t kPreviewCodepoints = 120;

char ascii_lower(char character) {
  if (character >= 'A' && character <= 'Z')
    return static_cast<char>(character - 'A' + 'a');
  return character;
}

bool contains_ascii_case_insensitive(std::string_view value,
                                     std::string_view query) {
  if (query.empty() || query.size() > value.size()) return false;
  for (std::size_t offset = 0; offset <= value.size() - query.size(); ++offset) {
    bool matches = true;
    for (std::size_t index = 0; index < query.size(); ++index) {
      if (ascii_lower(value[offset + index]) != ascii_lower(query[index])) {
        matches = false;
        break;
      }
    }
    if (matches) return true;
  }
  return false;
}

std::string normalize_whitespace(std::string_view value) {
  std::string normalized;
  normalized.reserve(value.size());
  bool pending_space = false;
  for (const unsigned char byte : value) {
    if (byte == ' ' || byte == '\t' || byte == '\n' || byte == '\r' ||
        byte == '\f' || byte == '\v') {
      pending_space = !normalized.empty();
      continue;
    }
    if (pending_space) normalized.push_back(' ');
    pending_space = false;
    normalized.push_back(static_cast<char>(byte));
  }
  return normalized;
}

std::size_t utf8_sequence_length(unsigned char lead) {
  if ((lead & 0x80u) == 0) return 1;
  if ((lead & 0xe0u) == 0xc0u) return 2;
  if ((lead & 0xf0u) == 0xe0u) return 3;
  if ((lead & 0xf8u) == 0xf0u) return 4;
  throw std::runtime_error("Invalid UTF-8 in memory preview");
}

std::string preview(std::string_view content) {
  const auto normalized = normalize_whitespace(content);
  std::size_t offset = 0;
  std::size_t codepoints = 0;
  while (offset < normalized.size() && codepoints < kPreviewCodepoints) {
    const auto width = utf8_sequence_length(
        static_cast<unsigned char>(normalized[offset]));
    if (offset + width > normalized.size())
      throw std::runtime_error("Invalid UTF-8 in memory preview");
    offset += width;
    ++codepoints;
  }
  if (offset == normalized.size()) return normalized;
  return normalized.substr(0, offset) + "…";
}

Json compact_record(const Json& memory,
                    std::optional<std::string_view> search_query) {
  Json compact = {
      {"id", memory.at("id")},
      {"category", memory.at("category")},
      {"revision", memory.at("revision")},
      {"source_kind", memory.at("source_kind")},
      {"preview", preview(memory.at("content").get_ref<const std::string&>())},
  };

  if (search_query) {
    std::array<std::string_view, 3> fields{"content", "category", "source_ref"};
    Json matches = Json::array();
    for (const auto field : fields) {
      const auto found = memory.find(field);
      if (found == memory.end() || found->is_null() || !found->is_string())
        continue;
      if (contains_ascii_case_insensitive(found->get_ref<const std::string&>(),
                                          *search_query))
        matches.push_back(field);
    }
    compact["matched_in"] = std::move(matches);
  }
  return compact;
}

}  // namespace

std::string compact_records_json(const Json& response,
                                 std::string_view operation,
                                 std::optional<std::string_view> search_query) {
  if (operation != "list" && operation != "search")
    throw std::runtime_error("compact output is only available for list and search");
  if ((operation == "search") != search_query.has_value())
    throw std::runtime_error("search query is required for compact search output");

  const auto memories = response.at("result").at("memories");
  if (!memories.is_array())
    throw std::runtime_error("Invalid memory list in service response");

  Json compact_records = Json::array();
  for (const auto& memory : memories) {
    compact_records.push_back(compact_record(memory, search_query));
  }
  return compact_records.dump() + "\n";
}

}  // namespace plainroot::agent_memory
