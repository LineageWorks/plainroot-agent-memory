#include "protocol.hpp"

#include <limits>
#include <optional>
#include <string>
#include <utility>

namespace plainroot::agent_memory {
namespace {

using Json = nlohmann::json;

std::string required_string(const Json& request, const char* key) {
  const auto found = request.find(key);
  if (found == request.end() || !found->is_string())
    throw StoreError("invalid_argument", std::string("missing string field: ") + key);
  return found->get<std::string>();
}

std::optional<std::string> optional_string(const Json& request,
                                           const char* key) {
  const auto found = request.find(key);
  if (found == request.end() || found->is_null()) return std::nullopt;
  if (!found->is_string())
    throw StoreError("invalid_argument", std::string("field must be a string: ") + key);
  return found->get<std::string>();
}

std::int64_t required_integer(const Json& request, const char* key) {
  const auto found = request.find(key);
  if (found == request.end() || !found->is_number_integer())
    throw StoreError("invalid_argument", std::string("missing integer field: ") + key);
  return found->get<std::int64_t>();
}

std::size_t optional_size(const Json& request, const char* key,
                          std::size_t default_value,
                          std::size_t maximum_value) {
  const auto found = request.find(key);
  if (found == request.end()) return default_value;
  if (!found->is_number_unsigned() && !found->is_number_integer())
    throw StoreError("invalid_argument", std::string("field must be an integer: ") + key);
  const auto value = found->get<std::int64_t>();
  if (value < 0 || static_cast<std::uint64_t>(value) > maximum_value)
    throw StoreError("invalid_argument", std::string("field is out of range: ") + key);
  return static_cast<std::size_t>(value);
}

Json record_json(const MemoryRecord& record) {
  return Json{
      {"id", record.id},
      {"project", record.project},
      {"category", record.category},
      {"content", record.content},
      {"source_kind", record.source_kind},
      {"source_ref", record.source_ref ? Json(*record.source_ref) : Json(nullptr)},
      {"created_at", record.created_at},
      {"updated_at", record.updated_at},
      {"expires_at", record.expires_at ? Json(*record.expires_at) : Json(nullptr)},
      {"revision", record.revision},
  };
}

Json revision_json(const MemoryRevision& revision) {
  return Json{
      {"revision", revision.revision},
      {"category", revision.category},
      {"content", revision.content},
      {"source_kind", revision.source_kind},
      {"source_ref", revision.source_ref ? Json(*revision.source_ref) : Json(nullptr)},
      {"recorded_at", revision.recorded_at},
  };
}

Json success(Json result) {
  return Json{{"protocol_version", 1}, {"ok", true}, {"result", std::move(result)}};
}

}  // namespace

Json protocol_error(std::string code, std::string message) {
  return Json{
      {"protocol_version", 1},
      {"ok", false},
      {"error", {{"code", std::move(code)}, {"message", std::move(message)}}},
  };
}

Json protocol_invalid_json(std::string message) {
  return protocol_error("invalid_json", std::move(message));
}

Json handle_request(const Json& request, MemoryStore& store) {
  try {
    if (!request.is_object())
      throw StoreError("invalid_argument", "request must be a JSON object");
    const auto version = request.find("protocol_version");
    if (version == request.end() || !version->is_number_integer() ||
        version->get<int>() != 1)
      throw StoreError("unsupported_protocol", "protocol_version must be 1");
    const std::string operation = required_string(request, "op");

    if (operation == "health")
      return success({{"service", "plainroot-agent-memoryd"},
                      {"status", "ready"}});

    const std::string project = required_string(request, "project");
    if (operation == "put") {
      const auto category = request.contains("category")
                                ? required_string(request, "category")
                                : std::string("note");
      const auto source_kind = request.contains("source_kind")
                                   ? required_string(request, "source_kind")
                                   : std::string("user-confirmed");
      const auto record = store.put(
          project, category, required_string(request, "content"), source_kind,
          optional_string(request, "source_ref"),
          optional_string(request, "expires_at"));
      return success({{"memory", record_json(record)}});
    }
    if (operation == "search") {
      const MemoryFilters filters{
          optional_string(request, "category"),
          optional_string(request, "source_kind")};
      const auto records = store.search(
          project, required_string(request, "query"),
          optional_size(request, "limit", 10, 100), filters);
      Json result = Json::array();
      for (const auto& record : records) result.push_back(record_json(record));
      return success({{"memories", std::move(result)}});
    }
    if (operation == "list") {
      const MemoryFilters filters{
          optional_string(request, "category"),
          optional_string(request, "source_kind")};
      const auto offset = optional_size(request, "offset", 0, 1'000'000);
      Json result = {{"memories", Json::array()}};
      std::vector<MemoryRecord> records;
      if (request.contains("export_snapshot")) {
        if (filters.category || filters.source_kind)
          throw StoreError("invalid_argument", "export snapshots require an unfiltered list");
        auto page = store.export_page(
            project, optional_size(request, "limit", kExportPageSize, kExportPageSize),
            offset, optional_string(request, "export_snapshot"));
        result["export_snapshot"] = std::move(page.snapshot);
        records = std::move(page.records);
      } else {
        records = store.list(project, optional_size(request, "limit", 100, 200),
                             offset, filters);
      }
      for (const auto& record : records) result["memories"].push_back(record_json(record));
      return success(std::move(result));
    }
    if (operation == "get") {
      const auto record = store.get(project, required_integer(request, "id"));
      if (!record) throw StoreError("not_found", "memory was not found in this project");
      return success({{"memory", record_json(*record)}});
    }
    if (operation == "history") {
      const auto revisions = store.history(project, required_integer(request, "id"));
      Json result = Json::array();
      for (const auto& revision : revisions) result.push_back(revision_json(revision));
      return success({{"revisions", std::move(result)}});
    }
    if (operation == "correct") {
      const auto record = store.correct(
          project, required_integer(request, "id"),
          required_integer(request, "expected_revision"),
          required_string(request, "content"));
      return success({{"memory", record_json(record)}});
    }
    if (operation == "delete") {
      store.erase(project, required_integer(request, "id"),
                  required_integer(request, "expected_revision"));
      return success({{"deleted", true}});
    }
    throw StoreError("invalid_argument", "unsupported operation: " + operation);
  } catch (const StoreError& error) {
    return protocol_error(error.code(), error.what());
  } catch (const Json::exception& error) {
    return protocol_error("invalid_argument", error.what());
  } catch (const std::exception&) {
    return protocol_error("internal_error", "request failed unexpectedly");
  }
}

}  // namespace plainroot::agent_memory
