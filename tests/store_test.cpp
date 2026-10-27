#include "memory_store.hpp"
#include "test_support.hpp"

#include <iostream>
#include <sqlite3.h>
#include <sys/stat.h>

using plainroot::agent_memory::MemoryStore;
using plainroot::agent_memory::StoreError;

int main() {
  try {
    TemporaryDirectory temporary;
    {
      const auto database_path = (temporary.path() / "memory.sqlite3").string();
      MemoryStore store(database_path);
      struct stat database_info {};
      require(stat((temporary.path() / "memory.sqlite3").c_str(),
                   &database_info) == 0,
              "database should be created");
      require((database_info.st_mode & 0777) == 0600,
              "database should be private to the current user");
      const auto first = store.put(
          "capitalism-game-root", "decision",
          "Keep cash available before expanding the timber line.",
          "user-confirmed", std::string("NEXT_MILESTONE.md"), std::nullopt);
      require(first.revision == 1, "new memory must start at revision 1");
      require(first.source_ref == "NEXT_MILESTONE.md",
              "provenance reference must be preserved");

      bool invalid_expiry = false;
      try {
        store.put("capitalism-game-root", "note", "invalid date",
                  "user-confirmed", std::nullopt,
                  std::string("2026-02-30T00:00:00Z"));
      } catch (const StoreError& error) {
        invalid_expiry = error.code() == "invalid_argument";
      }
      require(invalid_expiry, "calendar-invalid expiry dates must be rejected");

      const auto expiring = store.put(
          "capitalism-game-root", "handoff", "Temporary test memory.",
          "agent-proposed", std::nullopt,
          std::string("2999-01-01T00:00:00Z"));
      sqlite3* raw_database = nullptr;
      require(sqlite3_open(database_path.c_str(), &raw_database) == SQLITE_OK,
              "test should open database to move expiry into the past");
      sqlite3_stmt* expire_statement = nullptr;
      const int prepare_status = sqlite3_prepare_v2(
          raw_database,
          "UPDATE memories SET expires_at='2000-01-01T00:00:00Z' WHERE id=?1",
          -1, &expire_statement, nullptr);
      require(prepare_status == SQLITE_OK,
              "test should prepare expiry update");
      sqlite3_bind_int64(expire_statement, 1, expiring.id);
      const int step_status = sqlite3_step(expire_statement);
      sqlite3_finalize(expire_statement);
      sqlite3_close(raw_database);
      require(step_status == SQLITE_DONE, "test should update expiry");
      require(!store.get("capitalism-game-root", expiring.id),
              "expired memories should be purged on read");

      const auto other_project = store.put(
          "plainroot-desktop", "handoff", "Keep UI changes in the toolkit.",
          "agent-proposed", std::nullopt, std::nullopt);
      require(!store.get("plainroot-desktop", first.id),
              "project namespaces must not leak records");

      const auto matches = store.search("capitalism-game-root", "TIMBER", 10);
      require(matches.size() == 1 && matches.front().id == first.id,
              "search should match case-insensitively within one project");
      const auto filtered_record = store.put(
          "capitalism-game-root", "finding", "Verify timber supply first.",
          "project-file", std::string("timber-plan.md"), std::nullopt);
      const auto filtered_matches = store.search(
          "capitalism-game-root", "TIMBER", 10,
          {.category = "finding", .source_kind = "project-file"});
      require(filtered_matches.size() == 1 &&
                  filtered_matches.front().id == filtered_record.id,
              "search filters should combine category and source kind");
      const auto filtered_page = store.list(
          "capitalism-game-root", 1, 0,
          {.category = "finding", .source_kind = "project-file"});
      require(filtered_page.size() == 1 &&
                  filtered_page.front().id == filtered_record.id,
              "list filters should apply before pagination");
      bool invalid_filter = false;
      try {
        (void)store.list("capitalism-game-root", 10, 0,
                         {.category = std::nullopt,
                          .source_kind = "untrusted-source"});
      } catch (const StoreError& error) {
        invalid_filter = error.code() == "invalid_argument";
      }
      require(invalid_filter, "unsupported source-kind filters must be rejected");
      const auto page = store.list("plainroot-desktop", 1, 0);
      require(page.size() == 1 && page.front().id == other_project.id,
              "list should be project-scoped and paginated");

      bool conflict = false;
      try {
        store.correct("capitalism-game-root", first.id, 9,
                      "Stale correction must not commit.");
      } catch (const StoreError& error) {
        conflict = error.code() == "conflict";
      }
      require(conflict, "stale correction should report a conflict");
      require(store.get("capitalism-game-root", first.id)->revision == 1,
              "stale correction must leave the record unchanged");

      const auto corrected = store.correct(
          "capitalism-game-root", first.id, 1,
          "Preserve enough cash before expanding the timber line.");
      require(corrected.revision == 2, "correction should increment revision");
      const auto history = store.history("capitalism-game-root", first.id);
      require(history.size() == 2 && history[0].revision == 1 &&
                  history[1].content == corrected.content,
              "history should preserve original and corrected snapshots");

      conflict = false;
      try {
        store.erase("capitalism-game-root", first.id, 1);
      } catch (const StoreError& error) {
        conflict = error.code() == "conflict";
      }
      require(conflict, "stale deletion should report a conflict");
      store.erase("capitalism-game-root", first.id, 2);
      require(!store.get("capitalism-game-root", first.id),
              "deleted memory should no longer be readable");
      bool deleted_history = false;
      try {
        store.history("capitalism-game-root", first.id);
      } catch (const StoreError& error) {
        deleted_history = error.code() == "not_found";
      }
      require(deleted_history, "deletion should remove access to revision history");
    }
    std::cout << "memory store lifecycle: ok\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "store test failed: " << error.what() << '\n';
    return 1;
  }
}
