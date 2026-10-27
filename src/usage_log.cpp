#include "usage_log.hpp"

#include <plainroot/core/log.h>

#include <array>
#include <cstddef>
#include <cstdlib>
#include <string_view>

namespace plainroot::agent_memory {
namespace {

constexpr std::array<std::string_view, 9> kOperations{
    "health", "put", "search", "list", "get", "history", "correct",
    "delete", "export"};

bool allowed_operation(std::string_view operation) {
  for (const auto candidate : kOperations)
    if (operation == candidate) return true;
  return false;
}

bool usage_logging_requested() {
  const char* value = std::getenv("PLAINROOT_AGENT_MEMORY_LOG_USAGE");
  return value != nullptr && std::string_view(value) == "1";
}

bool configure_usage_logger() noexcept {
  plainroot_log_config_v1 configuration{};
  configuration.struct_size = sizeof(configuration);
  configuration.minimum_level = PLAINROOT_LOG_LEVEL_DEBUG;
  configuration.application_name = "plainroot-memory";
  char error[256]{};
  return plainroot_log_configure_v1(&configuration, error, sizeof(error)) ==
         PLAINROOT_LOG_RESULT_OK;
}

plainroot_log_field_v1 string_field(const char* key, const char* value) {
  plainroot_log_field_v1 field{};
  field.struct_size = sizeof(field);
  field.key = key;
  field.type = PLAINROOT_LOG_VALUE_STRING;
  field.value.string_value = value;
  return field;
}

plainroot_log_field_v1 uint_field(const char* key, std::uint64_t value) {
  plainroot_log_field_v1 field{};
  field.struct_size = sizeof(field);
  field.key = key;
  field.type = PLAINROOT_LOG_VALUE_UINT64;
  field.value.uint64_value = value;
  return field;
}

}  // namespace

UsageLog::UsageLog(std::string_view operation)
    : operation_(allowed_operation(operation) ? operation : "unknown"),
      started_(std::chrono::steady_clock::now()) {
  enabled_ = usage_logging_requested() && configure_usage_logger();
}

UsageLog::~UsageLog() { finish("error"); }

void UsageLog::finish(
    std::string_view outcome,
    std::optional<std::uint64_t> result_count) noexcept {
  if (!enabled_ || finished_) return;
  finished_ = true;
  const std::string safe_outcome = outcome == "success" ? "success" : "error";
  const auto elapsed = std::chrono::steady_clock::now() - started_;
  const auto duration_ms = static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count());

  std::array<plainroot_log_field_v1, 4> fields{
      string_field("operation", operation_.c_str()),
      string_field("outcome", safe_outcome.c_str()),
      uint_field("duration_ms", duration_ms)};
  std::size_t field_count = 3;
  if (result_count) {
    fields[field_count++] = uint_field("result_count", *result_count);
  }
  (void)plainroot_log_write_v1(PLAINROOT_LOG_LEVEL_DEBUG, "agent-memory.usage",
                               "memory client operation", fields.data(),
                               field_count);
}

}  // namespace plainroot::agent_memory
