#include "memory_store.hpp"
#include "paths.hpp"
#include "unix_server.hpp"

#include <plainroot/core/log.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

namespace {

void usage(const char* executable) {
  std::cout << "Usage: " << executable
            << " [--socket PATH] [--database PATH]\n"
            << "Runs the per-user Plainroot Agent Memory service in the foreground.\n";
}

void log_message(plainroot_log_level_v1 level, const char* message) {
  plainroot_log_write_v1(level, "agent-memory", message, nullptr, 0);
}

void configure_logger() {
  plainroot_log_config_v1 configuration{};
  configuration.struct_size = sizeof(configuration);
  configuration.minimum_level = PLAINROOT_LOG_LEVEL_INFO;
  configuration.application_name = "plainroot-agent-memoryd";
  char error[256]{};
  const auto result = plainroot_log_configure_v1(
      &configuration, error, sizeof(error));
  if (result != PLAINROOT_LOG_RESULT_OK)
    throw std::runtime_error(std::string("Could not configure logging: ") + error);
}

void prepare_default_database_directory(const std::string& database_path) {
  const auto parent = std::filesystem::path(database_path).parent_path();
  std::error_code error;
  std::filesystem::create_directories(parent, error);
  if (error)
    throw std::runtime_error("Could not create private data directory: " +
                             error.message());
  struct stat info {};
  if (lstat(parent.c_str(), &info) != 0 || !S_ISDIR(info.st_mode) ||
      info.st_uid != geteuid())
    throw std::runtime_error("Memory data directory must be owned by this user");
  if (chmod(parent.c_str(), 0700) != 0)
    throw std::runtime_error("Could not make memory data directory private");
}

}  // namespace

int main(int argc, char** argv) {
  try {
    umask(0077);
    std::string socket_path;
    std::string database_path;
    bool custom_database = false;
    for (int index = 1; index < argc; ++index) {
      const std::string argument = argv[index];
      if (argument == "--help" || argument == "-h") {
        usage(argv[0]);
        return 0;
      }
      if ((argument == "--socket" || argument == "--database") &&
          index + 1 >= argc)
        throw std::runtime_error(argument + " requires a path");
      if (argument == "--socket") {
        socket_path = argv[++index];
      } else if (argument == "--database") {
        database_path = argv[++index];
        custom_database = true;
      } else {
        throw std::runtime_error("Unknown argument: " + argument);
      }
    }

    if (socket_path.empty()) socket_path = plainroot::agent_memory::default_socket_path();
    if (!custom_database) {
      database_path = plainroot::agent_memory::default_database_path();
      prepare_default_database_directory(database_path);
    }
    configure_logger();
    log_message(PLAINROOT_LOG_LEVEL_INFO, "starting local memory service");
    plainroot::agent_memory::MemoryStore store(database_path);
    const int result = plainroot::agent_memory::run_unix_server(socket_path, store);
    log_message(PLAINROOT_LOG_LEVEL_INFO, "memory service stopped");
    plainroot_log_flush_v1();
    plainroot_log_shutdown_v1();
    return result;
  } catch (const std::exception& error) {
    std::cerr << "plainroot-agent-memoryd: " << error.what() << '\n';
    plainroot_log_shutdown_v1();
    return 1;
  }
}
