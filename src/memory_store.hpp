#pragma once

#include "memory_types.hpp"

#include <sqlite3.h>

#include <optional>
#include <string>
#include <vector>

namespace plainroot::agent_memory {

struct MemoryFilters {
  std::optional<std::string> category;
  std::optional<std::string> source_kind;
};

struct MemoryExportPage {
  std::vector<MemoryRecord> records;
  std::string snapshot;
};

class MemoryStore final {
 public:
  explicit MemoryStore(const std::string& database_path);
  ~MemoryStore();

  MemoryStore(const MemoryStore&) = delete;
  MemoryStore& operator=(const MemoryStore&) = delete;

  MemoryRecord put(const std::string& project, const std::string& category,
                   const std::string& content,
                   const std::string& source_kind,
                   const std::optional<std::string>& source_ref,
                   const std::optional<std::string>& expires_at);
  std::optional<MemoryRecord> get(const std::string& project,
                                  std::int64_t id);
  std::vector<MemoryRecord> search(const std::string& project,
                                   const std::string& query,
                                   std::size_t limit,
                                   const MemoryFilters& filters = {});
  std::vector<MemoryRecord> list(const std::string& project,
                                 std::size_t limit, std::size_t offset,
                                 const MemoryFilters& filters = {});
  MemoryExportPage export_page(const std::string& project, std::size_t limit,
                               std::size_t offset,
                               const std::optional<std::string>& snapshot);
  std::vector<MemoryRevision> history(const std::string& project,
                                      std::int64_t id);
  MemoryRecord correct(const std::string& project, std::int64_t id,
                       std::int64_t expected_revision,
                       const std::string& content);
  void erase(const std::string& project, std::int64_t id,
             std::int64_t expected_revision);

 private:
  void initialize();
  void purge_expired();
  std::optional<MemoryRecord> get_unlocked(const std::string& project,
                                           std::int64_t id);
  std::vector<MemoryRecord> list_visible(const std::string& project,
                                         std::size_t limit, std::size_t offset,
                                         const MemoryFilters& filters,
                                         const std::string& now);

  sqlite3* database_ = nullptr;
  std::string export_instance_;
};

}  // namespace plainroot::agent_memory
