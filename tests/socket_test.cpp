#include "test_support.hpp"
#include "unix_client.hpp"

#include <nlohmann/json.hpp>

#include <cerrno>
#include <chrono>
#include <csignal>
#include <iostream>
#include <string>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

namespace {

class ChildService final {
 public:
  ChildService(const char* daemon, const std::string& socket_path,
               const std::string& database_path) {
    pid_ = fork();
    if (pid_ < 0) throw std::runtime_error("fork failed");
    if (pid_ == 0) {
      execl(daemon, daemon, "--socket", socket_path.c_str(), "--database",
            database_path.c_str(), static_cast<char*>(nullptr));
      _exit(127);
    }
  }

  ~ChildService() {
    if (pid_ > 0 && !reaped_) {
      kill(pid_, SIGTERM);
      int status = 0;
      while (waitpid(pid_, &status, 0) < 0 && errno == EINTR) {}
    }
  }

  pid_t pid() const { return pid_; }

  bool exited() {
    int status = 0;
    const pid_t result = waitpid(pid_, &status, WNOHANG);
    if (result == 0) return false;
    if (result < 0) {
      if (errno == EINTR) return false;
      throw std::runtime_error("waitpid failed while checking service startup");
    }
    reaped_ = true;
    return true;
  }

  int wait() {
    int status = 0;
    while (waitpid(pid_, &status, 0) < 0) {
      if (errno == EINTR) continue;
      throw std::runtime_error("waitpid failed");
    }
    reaped_ = true;
    return status;
  }

 private:
  pid_t pid_ = -1;
  bool reaped_ = false;
};

nlohmann::json rpc(const std::string& socket_path, nlohmann::json request) {
  request["protocol_version"] = 1;
  auto response = plainroot::agent_memory::send_request(socket_path, request);
  require(response.value("ok", false), "service rejected a valid socket request");
  return response.at("result");
}

}  // namespace

int main(int argc, char** argv) {
  try {
    require(argc == 2, "socket test requires the daemon executable path");
    TemporaryDirectory temporary;
    const auto runtime = temporary.path() / "runtime";
    const auto data = temporary.path() / "data";
    std::filesystem::create_directory(runtime);
    std::filesystem::create_directory(data);
    const auto socket_path = (runtime / "memory.sock").string();
    const auto database_path = (data / "memory.sqlite3").string();

    ChildService service(argv[1], socket_path, database_path);
    bool ready = false;
    for (int attempt = 0; attempt < 100 && !ready; ++attempt) {
      if (service.exited())
        throw std::runtime_error("memory daemon exited before becoming ready");
      try {
        const auto health = rpc(socket_path, {{"op", "health"}});
        ready = health.value("status", std::string()) == "ready";
      } catch (const std::exception&) {
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
      }
    }
    require(ready, "memory daemon did not become ready");

    const auto created = rpc(
        socket_path,
        {{"op", "put"},
         {"project", "capitalism-game-root"},
         {"category", "handoff"},
         {"content", "Resume after checking timber production."}});
    const auto memory = created.at("memory");
    require(memory.at("revision") == 1, "socket create should return revision 1");

    const auto search = rpc(socket_path,
                            {{"op", "search"},
                             {"project", "capitalism-game-root"},
                             {"query", "timber"}});
    require(search.at("memories").size() == 1,
            "socket search should retrieve the saved project memory");

    const auto corrected = rpc(
        socket_path,
        {{"op", "correct"},
         {"project", "capitalism-game-root"},
         {"id", memory.at("id")},
         {"expected_revision", 1},
         {"content", "Resume after reviewing timber production."}});
    require(corrected.at("memory").at("revision") == 2,
            "socket correction should increment the revision");

    const auto deleted = rpc(
        socket_path,
        {{"op", "delete"},
         {"project", "capitalism-game-root"},
         {"id", memory.at("id")},
         {"expected_revision", 2}});
    require(deleted.at("deleted") == true,
            "socket deletion should acknowledge the removed record");

    require(kill(service.pid(), SIGTERM) == 0,
            "test should stop the memory daemon");
    const int child_status = service.wait();
    require(WIFEXITED(child_status) && WEXITSTATUS(child_status) == 0,
            "memory daemon should exit cleanly on SIGTERM");
    std::cout << "Unix socket service lifecycle: ok\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "socket test failed: " << error.what() << '\n';
    return 1;
  }
}
