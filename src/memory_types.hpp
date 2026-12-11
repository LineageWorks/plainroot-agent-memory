#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace plainroot::agent_memory {

// Even a fully JSON-escaped maximum-size record fits in a bounded export page.
inline constexpr std::size_t kExportPageSize = 32;

struct MemoryRecord {
  std::int64_t id = 0;
  std::string project;
  std::string category;
  std::string content;
  std::string source_kind;
  std::optional<std::string> source_ref;
  std::string created_at;
  std::string updated_at;
  std::optional<std::string> expires_at;
  std::int64_t revision = 0;
};

struct MemoryRevision {
  std::int64_t revision = 0;
  std::string category;
  std::string content;
  std::string source_kind;
  std::optional<std::string> source_ref;
  std::string recorded_at;
};

class StoreError final : public std::runtime_error {
 public:
  StoreError(std::string code, std::string message)
      : std::runtime_error(std::move(message)), code_(std::move(code)) {}

  const std::string& code() const noexcept { return code_; }

 private:
  std::string code_;
};

}  // namespace plainroot::agent_memory
