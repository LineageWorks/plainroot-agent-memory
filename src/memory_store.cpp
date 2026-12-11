#include "memory_store.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <set>
#include <string_view>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>

namespace plainroot::agent_memory {
namespace {

constexpr std::size_t kMaxContentBytes = 16 * 1024;
constexpr std::size_t kMaxSourceRefBytes = 2048;

[[noreturn]] void database_error(sqlite3* database,
                                 std::string_view operation) {
  throw StoreError("storage_error",
                   std::string(operation) + ": " + sqlite3_errmsg(database));
}

class Statement final {
 public:
  Statement(sqlite3* database, const char* sql) : database_(database) {
    if (sqlite3_prepare_v2(database_, sql, -1, &statement_, nullptr) != SQLITE_OK)
      database_error(database_, "Preparing database statement");
  }
  ~Statement() { sqlite3_finalize(statement_); }

  Statement(const Statement&) = delete;
  Statement& operator=(const Statement&) = delete;

  void bind_text(int index, std::string_view value) {
    if (sqlite3_bind_text(statement_, index, value.data(),
                          static_cast<int>(value.size()), SQLITE_TRANSIENT) !=
        SQLITE_OK)
      database_error(database_, "Binding database text");
  }

  void bind_optional_text(int index,
                          const std::optional<std::string>& value) {
    const int status = value
                           ? sqlite3_bind_text(statement_, index, value->data(),
                                               static_cast<int>(value->size()),
                                               SQLITE_TRANSIENT)
                           : sqlite3_bind_null(statement_, index);
    if (status != SQLITE_OK) database_error(database_, "Binding optional text");
  }

  void bind_int64(int index, std::int64_t value) {
    if (sqlite3_bind_int64(statement_, index, value) != SQLITE_OK)
      database_error(database_, "Binding database integer");
  }

  bool row() {
    const int status = sqlite3_step(statement_);
    if (status == SQLITE_ROW) return true;
    if (status == SQLITE_DONE) return false;
    database_error(database_, "Reading database row");
  }

  void done() {
    if (sqlite3_step(statement_) != SQLITE_DONE)
      database_error(database_, "Writing database row");
  }

  sqlite3_stmt* get() const { return statement_; }

 private:
  sqlite3* database_ = nullptr;
  sqlite3_stmt* statement_ = nullptr;
};

class Transaction final {
 public:
  enum class Mode { Write, Read };

  explicit Transaction(sqlite3* database, Mode mode = Mode::Write)
      : database_(database) {
    const char* begin = mode == Mode::Read ? "BEGIN" : "BEGIN IMMEDIATE";
    if (sqlite3_exec(database_, begin, nullptr, nullptr, nullptr) !=
        SQLITE_OK)
      database_error(database_, "Starting database transaction");
  }
  ~Transaction() {
    if (!committed_)
      sqlite3_exec(database_, "ROLLBACK", nullptr, nullptr, nullptr);
  }
  void commit() {
    if (sqlite3_exec(database_, "COMMIT", nullptr, nullptr, nullptr) != SQLITE_OK)
      database_error(database_, "Committing database transaction");
    committed_ = true;
  }

 private:
  sqlite3* database_ = nullptr;
  bool committed_ = false;
};

std::string column_text(sqlite3_stmt* statement, int column) {
  const auto* text = sqlite3_column_text(statement, column);
  const int bytes = sqlite3_column_bytes(statement, column);
  if (text == nullptr || bytes <= 0) return {};
  return {reinterpret_cast<const char*>(text), static_cast<std::size_t>(bytes)};
}

std::optional<std::string> column_optional_text(sqlite3_stmt* statement,
                                                int column) {
  if (sqlite3_column_type(statement, column) == SQLITE_NULL) return std::nullopt;
  return column_text(statement, column);
}

std::string utc_now() {
  const std::time_t now = std::time(nullptr);
  std::tm broken_down{};
  if (gmtime_r(&now, &broken_down) == nullptr)
    throw StoreError("storage_error", "Could not read system time");
  std::array<char, 32> buffer{};
  if (std::strftime(buffer.data(), buffer.size(), "%Y-%m-%dT%H:%M:%SZ",
                    &broken_down) == 0)
    throw StoreError("storage_error", "Could not format system time");
  return buffer.data();
}

bool valid_slug(std::string_view value, std::size_t maximum) {
  if (value.empty() || value.size() > maximum ||
      !std::isalnum(static_cast<unsigned char>(value.front())))
    return false;
  return std::all_of(value.begin(), value.end(), [](char character) {
    const auto byte = static_cast<unsigned char>(character);
    return (byte >= 'a' && byte <= 'z') || (byte >= '0' && byte <= '9') ||
           character == '-' || character == '_' || character == '.';
  });
}

bool valid_source_kind(std::string_view value) {
  static const std::set<std::string_view> allowed_sources{
      "user-confirmed", "agent-proposed", "agent-inferred", "project-file",
      "prior-memory"};
  return allowed_sources.contains(value);
}

void validate_filters(const MemoryFilters& filters) {
  if (filters.category && !valid_slug(*filters.category, 64))
    throw StoreError("invalid_argument", "category filter must be a lowercase slug");
  if (filters.source_kind && !valid_source_kind(*filters.source_kind))
    throw StoreError("invalid_argument", "unsupported source_kind filter");
}

bool valid_utc_timestamp(std::string_view value) {
  if (value.size() != 20 || value[4] != '-' || value[7] != '-' ||
      value[10] != 'T' || value[13] != ':' || value[16] != ':' ||
      value[19] != 'Z')
    return false;
  const auto number = [value](std::size_t offset, std::size_t count) {
    int result = 0;
    for (std::size_t index = offset; index < offset + count; ++index) {
      const char digit = value[index];
      if (digit < '0' || digit > '9') return -1;
      result = result * 10 + (digit - '0');
    }
    return result;
  };
  const int year = number(0, 4);
  const int month = number(5, 2);
  const int day = number(8, 2);
  const int hour = number(11, 2);
  const int minute = number(14, 2);
  const int second = number(17, 2);
  if (year < 1 || month < 1 || month > 12 || hour < 0 || hour > 23 ||
      minute < 0 || minute > 59 || second < 0 || second > 59)
    return false;
  static constexpr int month_days[] = {31, 28, 31, 30, 31, 30,
                                        31, 31, 30, 31, 30, 31};
  int maximum_day = month_days[month - 1];
  const bool leap_year = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
  if (month == 2 && leap_year) maximum_day = 29;
  return day >= 1 && day <= maximum_day;
}

void validate_record_fields(const std::string& project,
                            const std::string& category,
                            const std::string& content,
                            const std::string& source_kind,
                            const std::optional<std::string>& source_ref,
                            const std::optional<std::string>& expires_at) {
  if (!valid_slug(project, 80))
    throw StoreError("invalid_argument", "project must be a lowercase slug");
  if (!valid_slug(category, 64))
    throw StoreError("invalid_argument", "category must be a lowercase slug");
  if (content.empty() || content.size() > kMaxContentBytes)
    throw StoreError("invalid_argument", "content must be 1 to 16384 bytes");
  if (!valid_source_kind(source_kind))
    throw StoreError("invalid_argument", "unsupported source_kind");
  if (source_ref && source_ref->size() > kMaxSourceRefBytes)
    throw StoreError("invalid_argument", "source_ref exceeds 2048 bytes");
  if (expires_at && !valid_utc_timestamp(*expires_at))
    throw StoreError("invalid_argument",
                     "expires_at must be UTC YYYY-MM-DDTHH:MM:SSZ");
}

MemoryRecord read_memory(sqlite3_stmt* statement) {
  MemoryRecord record;
  record.id = sqlite3_column_int64(statement, 0);
  record.project = column_text(statement, 1);
  record.category = column_text(statement, 2);
  record.content = column_text(statement, 3);
  record.source_kind = column_text(statement, 4);
  record.source_ref = column_optional_text(statement, 5);
  record.created_at = column_text(statement, 6);
  record.updated_at = column_text(statement, 7);
  record.expires_at = column_optional_text(statement, 8);
  record.revision = sqlite3_column_int64(statement, 9);
  return record;
}

constexpr const char* kMemoryColumns =
    "id, project, category, content, source_kind, source_ref, created_at, "
    "updated_at, expires_at, revision";

}  // namespace

MemoryStore::MemoryStore(const std::string& database_path) {
  if (database_path.empty())
    throw StoreError("invalid_argument", "database path is empty");
  std::error_code filesystem_error;
  const std::filesystem::path path(database_path);
  if (!path.parent_path().empty())
    std::filesystem::create_directories(path.parent_path(), filesystem_error);
  if (filesystem_error)
    throw StoreError("storage_error", "Could not create database directory: " +
                                          filesystem_error.message());

  struct stat existing {};
  if (lstat(database_path.c_str(), &existing) == 0) {
    if (!S_ISREG(existing.st_mode) || existing.st_uid != geteuid())
      throw StoreError("storage_error",
                       "Database path must be a regular file owned by this user");
  } else if (errno != ENOENT) {
    throw StoreError("storage_error",
                     "Could not inspect database path: " +
                         std::string(std::strerror(errno)));
  }

  const int status = sqlite3_open_v2(
      database_path.c_str(), &database_,
      SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX,
      nullptr);
  if (status != SQLITE_OK) {
    const std::string message = database_ ? sqlite3_errmsg(database_)
                                          : "could not allocate SQLite handle";
    if (database_ != nullptr) sqlite3_close(database_);
    database_ = nullptr;
    throw StoreError("storage_error", "Opening database: " + message);
  }
  try {
    sqlite3_busy_timeout(database_, 3000);
    if (chmod(database_path.c_str(), 0600) != 0)
      database_error(database_, "Setting private database permissions");
    initialize();
    purge_expired();
    Statement instance(database_, "SELECT hex(randomblob(16))");
    if (!instance.row())
      throw StoreError("storage_error", "Could not initialize export snapshots");
    export_instance_ = column_text(instance.get(), 0);
  } catch (...) {
    sqlite3_close(database_);
    throw;
  }
}

MemoryStore::~MemoryStore() {
  if (database_ != nullptr) sqlite3_close(database_);
}

void MemoryStore::initialize() {
  char* error = nullptr;
  const int journal_status = sqlite3_exec(
      database_, "PRAGMA journal_mode=WAL; PRAGMA foreign_keys=ON;",
      nullptr, nullptr, &error);
  if (journal_status != SQLITE_OK) {
    const std::string message = error ? error : sqlite3_errmsg(database_);
    sqlite3_free(error);
    throw StoreError("storage_error", "Configuring database: " + message);
  }

  int version = 0;
  {
    Statement version_query(database_, "PRAGMA user_version");
    if (!version_query.row())
      throw StoreError("storage_error", "Could not read database schema version");
    version = sqlite3_column_int(version_query.get(), 0);
  }
  if (version > 1)
    throw StoreError("unsupported_schema", "Database schema is newer than this service");

  Transaction transaction(database_);
  const char* schema =
      "CREATE TABLE IF NOT EXISTS memories ("
      "id INTEGER PRIMARY KEY AUTOINCREMENT,"
      "project TEXT NOT NULL,"
      "category TEXT NOT NULL,"
      "content TEXT NOT NULL,"
      "source_kind TEXT NOT NULL,"
      "source_ref TEXT,"
      "created_at TEXT NOT NULL,"
      "updated_at TEXT NOT NULL,"
      "expires_at TEXT,"
      "revision INTEGER NOT NULL CHECK(revision > 0)"
      ");"
      "CREATE INDEX IF NOT EXISTS memories_project_updated "
      "ON memories(project, updated_at DESC, id DESC);"
      "CREATE INDEX IF NOT EXISTS memories_expiry "
      "ON memories(expires_at);"
      "CREATE TABLE IF NOT EXISTS memory_revisions ("
      "memory_id INTEGER NOT NULL REFERENCES memories(id) ON DELETE CASCADE,"
      "revision INTEGER NOT NULL CHECK(revision > 0),"
      "category TEXT NOT NULL,"
      "content TEXT NOT NULL,"
      "source_kind TEXT NOT NULL,"
      "source_ref TEXT,"
      "recorded_at TEXT NOT NULL,"
      "PRIMARY KEY(memory_id, revision)"
      ");";
  if (sqlite3_exec(database_, schema, nullptr, nullptr, &error) != SQLITE_OK) {
    const std::string message = error ? error : sqlite3_errmsg(database_);
    sqlite3_free(error);
    throw StoreError("storage_error", "Creating database schema: " + message);
  }
  if (version == 0 &&
      sqlite3_exec(database_, "PRAGMA user_version=1", nullptr, nullptr,
                    &error) != SQLITE_OK) {
    const std::string message = error ? error : sqlite3_errmsg(database_);
    sqlite3_free(error);
    throw StoreError("storage_error", "Setting database schema version: " + message);
  }
  transaction.commit();
}

void MemoryStore::purge_expired() {
  Statement statement(database_,
                      "DELETE FROM memories WHERE expires_at IS NOT NULL "
                      "AND expires_at <= ?1");
  statement.bind_text(1, utc_now());
  statement.done();
}

MemoryRecord MemoryStore::put(
    const std::string& project, const std::string& category,
    const std::string& content, const std::string& source_kind,
    const std::optional<std::string>& source_ref,
    const std::optional<std::string>& expires_at) {
  validate_record_fields(project, category, content, source_kind, source_ref,
                         expires_at);
  const std::string now = utc_now();
  if (expires_at && *expires_at <= now)
    throw StoreError("invalid_argument", "expires_at must be in the future");

  Transaction transaction(database_);
  Statement insert(database_,
                   "INSERT INTO memories(project,category,content,source_kind,"
                   "source_ref,created_at,updated_at,expires_at,revision) "
                   "VALUES(?1,?2,?3,?4,?5,?6,?6,?7,1)");
  insert.bind_text(1, project);
  insert.bind_text(2, category);
  insert.bind_text(3, content);
  insert.bind_text(4, source_kind);
  insert.bind_optional_text(5, source_ref);
  insert.bind_text(6, now);
  insert.bind_optional_text(7, expires_at);
  insert.done();
  const auto id = sqlite3_last_insert_rowid(database_);

  Statement revision(database_,
                     "INSERT INTO memory_revisions(memory_id,revision,category,"
                     "content,source_kind,source_ref,recorded_at) "
                     "VALUES(?1,1,?2,?3,?4,?5,?6)");
  revision.bind_int64(1, id);
  revision.bind_text(2, category);
  revision.bind_text(3, content);
  revision.bind_text(4, source_kind);
  revision.bind_optional_text(5, source_ref);
  revision.bind_text(6, now);
  revision.done();
  transaction.commit();
  return *get_unlocked(project, id);
}

std::optional<MemoryRecord> MemoryStore::get_unlocked(
    const std::string& project, std::int64_t id) {
  const std::string sql = std::string("SELECT ") + kMemoryColumns +
                          " FROM memories WHERE project=?1 AND id=?2";
  Statement statement(database_, sql.c_str());
  statement.bind_text(1, project);
  statement.bind_int64(2, id);
  if (!statement.row()) return std::nullopt;
  return read_memory(statement.get());
}

std::optional<MemoryRecord> MemoryStore::get(const std::string& project,
                                             std::int64_t id) {
  purge_expired();
  if (!valid_slug(project, 80) || id <= 0)
    throw StoreError("invalid_argument", "project and id are invalid");
  return get_unlocked(project, id);
}

std::vector<MemoryRecord> MemoryStore::search(const std::string& project,
                                              const std::string& query,
                                              std::size_t limit,
                                              const MemoryFilters& filters) {
  purge_expired();
  if (!valid_slug(project, 80))
    throw StoreError("invalid_argument", "project must be a lowercase slug");
  if (query.empty() || query.size() > 256)
    throw StoreError("invalid_argument", "query must be 1 to 256 bytes");
  if (limit == 0 || limit > 100)
    throw StoreError("invalid_argument", "search limit must be from 1 to 100");
  validate_filters(filters);

  const std::string sql = std::string("SELECT ") + kMemoryColumns +
      " FROM memories WHERE project=?1 AND ("
      "instr(lower(content),lower(?2))>0 OR "
      "instr(lower(category),lower(?2))>0 OR "
      "instr(lower(source_ref),lower(?2))>0) "
      "AND (?3 IS NULL OR category=?3) "
      "AND (?4 IS NULL OR source_kind=?4) "
      "AND (expires_at IS NULL OR expires_at>?5) "
      "ORDER BY updated_at DESC,id DESC LIMIT ?6";
  Statement statement(database_, sql.c_str());
  statement.bind_text(1, project);
  statement.bind_text(2, query);
  statement.bind_optional_text(3, filters.category);
  statement.bind_optional_text(4, filters.source_kind);
  statement.bind_text(5, utc_now());
  statement.bind_int64(6, static_cast<std::int64_t>(limit));
  std::vector<MemoryRecord> records;
  while (statement.row()) records.push_back(read_memory(statement.get()));
  return records;
}

std::vector<MemoryRecord> MemoryStore::list(const std::string& project,
                                            std::size_t limit,
                                            std::size_t offset,
                                            const MemoryFilters& filters) {
  purge_expired();
  if (!valid_slug(project, 80))
    throw StoreError("invalid_argument", "project must be a lowercase slug");
  if (limit == 0 || limit > 200 || offset > 1'000'000)
    throw StoreError("invalid_argument", "list page limit or offset is out of range");
  validate_filters(filters);
  return list_visible(project, limit, offset, filters, utc_now());
}

std::vector<MemoryRecord> MemoryStore::list_visible(
    const std::string& project, std::size_t limit, std::size_t offset,
    const MemoryFilters& filters, const std::string& now) {
  const std::string sql = std::string("SELECT ") + kMemoryColumns +
      " FROM memories WHERE project=?1 AND "
      "(?2 IS NULL OR category=?2) "
      "AND (?3 IS NULL OR source_kind=?3) "
      "AND (expires_at IS NULL OR expires_at>?4) "
      "ORDER BY id ASC LIMIT ?5 OFFSET ?6";
  Statement statement(database_, sql.c_str());
  statement.bind_text(1, project);
  statement.bind_optional_text(2, filters.category);
  statement.bind_optional_text(3, filters.source_kind);
  statement.bind_text(4, now);
  statement.bind_int64(5, static_cast<std::int64_t>(limit));
  statement.bind_int64(6, static_cast<std::int64_t>(offset));
  std::vector<MemoryRecord> records;
  while (statement.row()) records.push_back(read_memory(statement.get()));
  return records;
}

MemoryExportPage MemoryStore::export_page(
    const std::string& project, std::size_t limit, std::size_t offset,
    const std::optional<std::string>& snapshot) {
  if (!valid_slug(project, 80))
    throw StoreError("invalid_argument", "project must be a lowercase slug");
  if (limit == 0 || limit > kExportPageSize || offset > 1'000'000 ||
      (offset != 0 && !snapshot))
    throw StoreError("invalid_argument", "export page requires a valid limit, offset, and snapshot");
  purge_expired();
  const auto now = utc_now();
  Transaction transaction(database_, Transaction::Mode::Read);
  MemoryExportPage page;
  {
    // IDs are never reused. A surviving insertion raises the maximum ID.
    // Deletions alone reduce the count, and corrections only raise revisions.
    Statement fingerprint(database_,
        "SELECT count(*), coalesce(max(id),0), coalesce(sum(revision),0) "
        "FROM memories WHERE project=?1 AND (expires_at IS NULL OR expires_at>?2)");
    fingerprint.bind_text(1, project);
    fingerprint.bind_text(2, now);
    if (!fingerprint.row())
      throw StoreError("storage_error", "Could not read the export snapshot");
    page.snapshot = export_instance_;
    for (int index = 0; index < 3; ++index)
      page.snapshot += ":" + std::to_string(sqlite3_column_int64(fingerprint.get(), index));
  }
  if (snapshot && *snapshot != page.snapshot)
    throw StoreError("conflict", "Memory export changed while reading pages. Retry the export.");
  page.records = list_visible(project, limit, offset, {}, now);
  transaction.commit();
  return page;
}

std::vector<MemoryRevision> MemoryStore::history(const std::string& project,
                                                std::int64_t id) {
  purge_expired();
  if (!valid_slug(project, 80) || id <= 0)
    throw StoreError("invalid_argument", "project and id are invalid");
  if (!get_unlocked(project, id))
    throw StoreError("not_found", "memory was not found in this project");
  Statement statement(database_,
                      "SELECT revision,category,content,source_kind,source_ref,"
                      "recorded_at FROM memory_revisions WHERE memory_id=?1 "
                      "ORDER BY revision DESC LIMIT 1000");
  statement.bind_int64(1, id);
  std::vector<MemoryRevision> revisions;
  while (statement.row()) {
    MemoryRevision revision;
    revision.revision = sqlite3_column_int64(statement.get(), 0);
    revision.category = column_text(statement.get(), 1);
    revision.content = column_text(statement.get(), 2);
    revision.source_kind = column_text(statement.get(), 3);
    revision.source_ref = column_optional_text(statement.get(), 4);
    revision.recorded_at = column_text(statement.get(), 5);
    revisions.push_back(std::move(revision));
  }
  std::reverse(revisions.begin(), revisions.end());
  return revisions;
}

MemoryRecord MemoryStore::correct(const std::string& project,
                                 std::int64_t id,
                                 std::int64_t expected_revision,
                                 const std::string& content) {
  if (!valid_slug(project, 80) || id <= 0 || expected_revision <= 0)
    throw StoreError("invalid_argument", "project, id, or revision is invalid");
  if (content.empty() || content.size() > kMaxContentBytes)
    throw StoreError("invalid_argument", "content must be 1 to 16384 bytes");
  purge_expired();

  Transaction transaction(database_);
  auto current = get_unlocked(project, id);
  if (!current) throw StoreError("not_found", "memory was not found in this project");
  if (current->revision != expected_revision)
    throw StoreError("conflict", "memory revision changed; read it before retrying");
  const std::int64_t next_revision = current->revision + 1;
  const std::string now = utc_now();

  Statement insert_revision(database_,
                            "INSERT INTO memory_revisions(memory_id,revision,"
                            "category,content,source_kind,source_ref,recorded_at) "
                            "VALUES(?1,?2,?3,?4,?5,?6,?7)");
  insert_revision.bind_int64(1, id);
  insert_revision.bind_int64(2, next_revision);
  insert_revision.bind_text(3, current->category);
  insert_revision.bind_text(4, content);
  insert_revision.bind_text(5, current->source_kind);
  insert_revision.bind_optional_text(6, current->source_ref);
  insert_revision.bind_text(7, now);
  insert_revision.done();

  Statement update(database_,
                   "UPDATE memories SET content=?1,updated_at=?2,revision=?3 "
                   "WHERE project=?4 AND id=?5 AND revision=?6");
  update.bind_text(1, content);
  update.bind_text(2, now);
  update.bind_int64(3, next_revision);
  update.bind_text(4, project);
  update.bind_int64(5, id);
  update.bind_int64(6, expected_revision);
  update.done();
  if (sqlite3_changes(database_) != 1)
    throw StoreError("conflict", "memory revision changed; read it before retrying");
  transaction.commit();
  return *get_unlocked(project, id);
}

void MemoryStore::erase(const std::string& project, std::int64_t id,
                        std::int64_t expected_revision) {
  if (!valid_slug(project, 80) || id <= 0 || expected_revision <= 0)
    throw StoreError("invalid_argument", "project, id, or revision is invalid");
  purge_expired();
  Statement statement(database_,
                      "DELETE FROM memories WHERE project=?1 AND id=?2 "
                      "AND revision=?3");
  statement.bind_text(1, project);
  statement.bind_int64(2, id);
  statement.bind_int64(3, expected_revision);
  statement.done();
  if (sqlite3_changes(database_) == 0) {
    if (get_unlocked(project, id))
      throw StoreError("conflict", "memory revision changed; read it before retrying");
    throw StoreError("not_found", "memory was not found in this project");
  }
}

}  // namespace plainroot::agent_memory
