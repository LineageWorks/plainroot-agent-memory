#include "paths.hpp"

#include <cstdlib>
#include <filesystem>
#include <stdexcept>

namespace plainroot::agent_memory {
namespace {

std::filesystem::path absolute_environment_path(const char* name) {
  const char* value = std::getenv(name);
  if (value == nullptr || *value == '\0') return {};
  std::filesystem::path path(value);
  if (!path.is_absolute())
    throw std::runtime_error(std::string(name) + " must be an absolute path");
  return path;
}

std::filesystem::path home_directory() {
  const auto home = absolute_environment_path("HOME");
  if (home.empty()) throw std::runtime_error("HOME is not set to an absolute path");
  return home;
}

}  // namespace

std::string default_socket_path() {
  const auto runtime = absolute_environment_path("XDG_RUNTIME_DIR");
  if (runtime.empty())
    throw std::runtime_error("XDG_RUNTIME_DIR is required for the memory socket");
  return (runtime / "plainroot" / "agent-memory.sock").string();
}

std::string default_database_path() {
  auto data = absolute_environment_path("XDG_DATA_HOME");
  if (data.empty()) data = home_directory() / ".local" / "share";
  return (data / "plainroot" / "agent-memory" / "memory.sqlite3").string();
}

}  // namespace plainroot::agent_memory
