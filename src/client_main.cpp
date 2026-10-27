#include "paths.hpp"
#include "unix_client.hpp"

#include <nlohmann/json.hpp>

#include <cerrno>
#include <charconv>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>

namespace {

using Json = nlohmann::json;
using Options = std::map<std::string, std::string>;

void usage(const char* executable) {
  std::cout << "Usage: " << executable << " [--socket PATH] OPERATION [OPTIONS]\n"
            << "Operations:\n"
            << "  health\n"
            << "  put --project KEY --content TEXT [--category SLUG] [--source-kind KIND] [--source-ref REF] [--expires-at UTC]\n"
            << "  search --project KEY --query TEXT [--limit N]\n"
            << "  list --project KEY [--limit N] [--offset N]\n"
            << "  get --project KEY --id ID\n"
            << "  history --project KEY --id ID\n"
            << "  correct --project KEY --id ID --expected-revision N --content TEXT\n"
            << "  delete --project KEY --id ID --expected-revision N\n"
            << "  export --project KEY [--output FILE]\n"
            << "\nExport writes one JSON memory record per line; --output - writes stdout.\n";
}

std::int64_t parse_integer(const std::string& value, const char* option) {
  std::int64_t parsed = 0;
  const auto result = std::from_chars(value.data(), value.data() + value.size(), parsed);
  if (result.ec != std::errc{} || result.ptr != value.data() + value.size() ||
      parsed <= 0)
    throw std::runtime_error(std::string(option) + " must be a positive integer");
  return parsed;
}

Options parse_options(int argc, char** argv, int first) {
  Options options;
  for (int index = first; index < argc; ++index) {
    const std::string name = argv[index];
    if (name.size() < 3 || name.rfind("--", 0) != 0)
      throw std::runtime_error("Expected an --option, got: " + name);
    if (index + 1 >= argc)
      throw std::runtime_error(name + " requires a value");
    if (!options.emplace(name.substr(2), argv[++index]).second)
      throw std::runtime_error("Duplicate option: " + name);
  }
  return options;
}

std::string required(const Options& options, const char* name) {
  const auto found = options.find(name);
  if (found == options.end())
    throw std::runtime_error(std::string("Missing required option --") + name);
  return found->second;
}

std::string optional(const Options& options, const char* name,
                     std::string fallback) {
  const auto found = options.find(name);
  return found == options.end() ? std::move(fallback) : found->second;
}

void reject_unknown(const Options& options,
                    std::initializer_list<std::string_view> allowed) {
  for (const auto& [name, unused] : options) {
    (void)unused;
    bool known = false;
    for (const auto candidate : allowed)
      if (name == candidate) known = true;
    if (!known) throw std::runtime_error("Unknown option: --" + name);
  }
}

Json base_request(std::string operation) {
  return Json{{"protocol_version", 1}, {"op", std::move(operation)}};
}

Json response(const std::string& socket_path, const Json& request) {
  auto result = plainroot::agent_memory::send_request(socket_path, request);
  if (!result.is_object() || !result.value("ok", false)) {
    std::cerr << result.dump(2) << '\n';
    throw std::runtime_error("memory service rejected the request");
  }
  return result;
}

void write_all(int descriptor, std::string_view data) {
  std::size_t offset = 0;
  while (offset < data.size()) {
    const auto count = write(descriptor, data.data() + offset,
                             data.size() - offset);
    if (count < 0) {
      if (errno == EINTR) continue;
      throw std::runtime_error("Could not write export file: " +
                               std::string(std::strerror(errno)));
    }
    if (count == 0) throw std::runtime_error("Export file write made no progress");
    offset += static_cast<std::size_t>(count);
  }
}

class ExportOutput final {
 public:
  explicit ExportOutput(const std::string& path) : destination_(path) {
    if (path == "-") {
      descriptor_ = STDOUT_FILENO;
      standard_output_ = true;
      return;
    }
    temporary_ = path + ".tmp." + std::to_string(getpid());
    descriptor_ = open(temporary_.c_str(),
                       O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW,
                       0600);
    if (descriptor_ < 0)
      throw std::runtime_error("Could not create private export file: " +
                               std::string(std::strerror(errno)));
  }

  ~ExportOutput() {
    if (descriptor_ >= 0 && !standard_output_) close(descriptor_);
    if (!committed_ && !temporary_.empty()) unlink(temporary_.c_str());
  }

  void append(const std::string& line) { write_all(descriptor_, line); }

  void commit() {
    if (standard_output_) {
      committed_ = true;
      return;
    }
    if (fsync(descriptor_) != 0)
      throw std::runtime_error("Could not synchronize export file");
    if (close(descriptor_) != 0) {
      descriptor_ = -1;
      throw std::runtime_error("Could not close export file");
    }
    descriptor_ = -1;
    if (rename(temporary_.c_str(), destination_.c_str()) != 0)
      throw std::runtime_error("Could not publish export file: " +
                               std::string(std::strerror(errno)));
    committed_ = true;
  }

 private:
  std::string destination_;
  std::string temporary_;
  int descriptor_ = -1;
  bool standard_output_ = false;
  bool committed_ = false;
};

int export_project(const std::string& socket_path, const Options& options) {
  reject_unknown(options, {"project", "output"});
  const auto project = required(options, "project");
  ExportOutput output(optional(options, "output", "-"));
  constexpr std::size_t page_size = 100;
  constexpr std::size_t maximum_export = 50'000;
  std::size_t offset = 0;
  while (offset <= maximum_export) {
    auto request = base_request("list");
    request["project"] = project;
    request["limit"] = page_size;
    request["offset"] = offset;
    const auto result = response(socket_path, request).at("result").at("memories");
    if (!result.is_array()) throw std::runtime_error("Invalid list response from service");
    for (const auto& memory : result) {
      output.append(memory.dump() + "\n");
      ++offset;
      if (offset > maximum_export)
        throw std::runtime_error("Export exceeded the 50000 record safety limit");
    }
    if (result.size() < page_size) {
      output.commit();
      return 0;
    }
  }
  throw std::runtime_error("Export exceeded the 50000 record safety limit");
}

Json make_request(const std::string& operation, const Options& options) {
  if (operation == "health") {
    reject_unknown(options, {});
    return base_request(operation);
  }
  Json request = base_request(operation);
  request["project"] = required(options, "project");

  if (operation == "put") {
    reject_unknown(options, {"project", "content", "category", "source-kind",
                             "source-ref", "expires-at"});
    request["content"] = required(options, "content");
    request["category"] = optional(options, "category", "note");
    request["source_kind"] = optional(options, "source-kind", "user-confirmed");
    const auto source_ref = options.find("source-ref");
    if (source_ref != options.end()) request["source_ref"] = source_ref->second;
    const auto expiry = options.find("expires-at");
    if (expiry != options.end()) request["expires_at"] = expiry->second;
    return request;
  }
  if (operation == "search") {
    reject_unknown(options, {"project", "query", "limit"});
    request["query"] = required(options, "query");
    const auto limit = options.find("limit");
    if (limit != options.end()) request["limit"] = parse_integer(limit->second, "--limit");
    return request;
  }
  if (operation == "list") {
    reject_unknown(options, {"project", "limit", "offset"});
    const auto limit = options.find("limit");
    if (limit != options.end()) request["limit"] = parse_integer(limit->second, "--limit");
    const auto offset = options.find("offset");
    if (offset != options.end()) {
      const auto value = offset->second;
      std::int64_t parsed = 0;
      const auto result = std::from_chars(value.data(), value.data() + value.size(), parsed);
      if (result.ec != std::errc{} || result.ptr != value.data() + value.size() || parsed < 0)
        throw std::runtime_error("--offset must be a non-negative integer");
      request["offset"] = parsed;
    }
    return request;
  }
  if (operation == "get" || operation == "history") {
    reject_unknown(options, {"project", "id"});
    request["id"] = parse_integer(required(options, "id"), "--id");
    return request;
  }
  if (operation == "correct" || operation == "delete") {
    reject_unknown(options, {"project", "id", "expected-revision", "content"});
    request["id"] = parse_integer(required(options, "id"), "--id");
    request["expected_revision"] = parse_integer(
        required(options, "expected-revision"), "--expected-revision");
    if (operation == "correct") request["content"] = required(options, "content");
    else if (options.contains("content"))
      throw std::runtime_error("--content is only valid for correct");
    return request;
  }
  throw std::runtime_error("Unknown operation: " + operation);
}

}  // namespace

int main(int argc, char** argv) {
  try {
    std::string socket_path;
    int index = 1;
    if (index < argc && (std::string(argv[index]) == "--help" ||
                         std::string(argv[index]) == "-h")) {
      usage(argv[0]);
      return 0;
    }
    if (index < argc && std::string(argv[index]) == "--socket") {
      if (index + 1 >= argc) throw std::runtime_error("--socket requires a path");
      socket_path = argv[index + 1];
      index += 2;
    }
    if (socket_path.empty())
      socket_path = plainroot::agent_memory::default_socket_path();
    if (index >= argc) {
      usage(argv[0]);
      return 2;
    }
    const std::string operation = argv[index++];
    const auto options = parse_options(argc, argv, index);
    if (operation == "export") return export_project(socket_path, options);
    const auto result = response(socket_path, make_request(operation, options));
    std::cout << result.dump(2) << '\n';
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "plainroot-memory: " << error.what() << '\n';
    return 1;
  }
}
