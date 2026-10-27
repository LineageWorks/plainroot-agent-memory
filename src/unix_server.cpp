#include "unix_server.hpp"

#include "paths.hpp"
#include "protocol.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <sys/time.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
#include <vector>

namespace plainroot::agent_memory {
namespace {

constexpr std::size_t kMaximumRequestBytes = 64 * 1024;
constexpr std::size_t kMaximumResponseBytes = 4 * 1024 * 1024;
constexpr int kClientTimeoutSeconds = 5;
volatile sig_atomic_t stop_requested = 0;

void request_stop(int) { stop_requested = 1; }

class FileDescriptor final {
 public:
  explicit FileDescriptor(int descriptor = -1) : descriptor_(descriptor) {}
  ~FileDescriptor() {
    if (descriptor_ >= 0) close(descriptor_);
  }
  FileDescriptor(const FileDescriptor&) = delete;
  FileDescriptor& operator=(const FileDescriptor&) = delete;
  FileDescriptor(FileDescriptor&& other) noexcept
      : descriptor_(std::exchange(other.descriptor_, -1)) {}
  FileDescriptor& operator=(FileDescriptor&& other) noexcept {
    if (this == &other) return *this;
    if (descriptor_ >= 0) close(descriptor_);
    descriptor_ = std::exchange(other.descriptor_, -1);
    return *this;
  }
  int get() const { return descriptor_; }

 private:
  int descriptor_ = -1;
};

class OwnedSocketPath final {
 public:
  explicit OwnedSocketPath(std::string path) : path_(std::move(path)) {
    struct stat info {};
    if (lstat(path_.c_str(), &info) == 0) {
      device_ = info.st_dev;
      inode_ = info.st_ino;
      owned_ = S_ISSOCK(info.st_mode) && info.st_uid == geteuid();
    }
  }
  ~OwnedSocketPath() {
    if (!owned_) return;
    struct stat info {};
    if (lstat(path_.c_str(), &info) == 0 && S_ISSOCK(info.st_mode) &&
        info.st_uid == geteuid() && info.st_dev == device_ &&
        info.st_ino == inode_)
      unlink(path_.c_str());
  }
  void mark_owned() {
    struct stat info {};
    if (lstat(path_.c_str(), &info) != 0 || !S_ISSOCK(info.st_mode) ||
        info.st_uid != geteuid())
      throw std::runtime_error("Could not verify bound socket path");
    device_ = info.st_dev;
    inode_ = info.st_ino;
    owned_ = true;
  }

 private:
  std::string path_;
  dev_t device_ = 0;
  ino_t inode_ = 0;
  bool owned_ = false;
};

sockaddr_un socket_address(const std::string& path) {
  if (path.empty() || path.size() >= sizeof(sockaddr_un::sun_path))
    throw std::runtime_error("Unix socket path is empty or too long");
  sockaddr_un address{};
  address.sun_family = AF_UNIX;
  std::memcpy(address.sun_path, path.c_str(), path.size() + 1);
  return address;
}

void verify_socket_parent(const std::string& socket_path) {
  const std::filesystem::path path(socket_path);
  const auto parent = path.parent_path();
  if (parent.empty())
    throw std::runtime_error("Unix socket path must include a parent directory");
  std::error_code error;
  std::filesystem::create_directories(parent, error);
  if (error)
    throw std::runtime_error("Could not create socket directory: " + error.message());
  struct stat info {};
  if (lstat(parent.c_str(), &info) != 0 || !S_ISDIR(info.st_mode) ||
      info.st_uid != geteuid())
    throw std::runtime_error("Socket directory must be owned by this user");

  bool is_default_path = false;
  try {
    is_default_path = socket_path == default_socket_path();
  } catch (const std::exception&) {
  }
  if (is_default_path && chmod(parent.c_str(), 0700) != 0)
    throw std::runtime_error("Could not make runtime socket directory private");
}

void remove_stale_socket(const std::string& path) {
  struct stat info {};
  if (lstat(path.c_str(), &info) != 0) {
    if (errno == ENOENT) return;
    throw std::runtime_error("Could not inspect existing socket path: " +
                             std::string(std::strerror(errno)));
  }
  if (!S_ISSOCK(info.st_mode) || info.st_uid != geteuid())
    throw std::runtime_error("Refusing to replace a non-socket or foreign socket path");

  FileDescriptor probe(socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0));
  if (probe.get() < 0)
    throw std::runtime_error("Could not create Unix socket probe");
  const auto address = socket_address(path);
  if (connect(probe.get(), reinterpret_cast<const sockaddr*>(&address),
              sizeof(address)) == 0)
    throw std::runtime_error("memory service is already listening on " + path);
  if (errno != ECONNREFUSED && errno != ENOENT)
    throw std::runtime_error("Could not check existing socket: " +
                             std::string(std::strerror(errno)));
  if (unlink(path.c_str()) != 0 && errno != ENOENT)
    throw std::runtime_error("Could not remove stale socket: " +
                             std::string(std::strerror(errno)));
}

void send_all(int descriptor, std::string_view data) {
  std::size_t sent = 0;
  while (sent < data.size()) {
    const auto count = send(descriptor, data.data() + sent,
                            data.size() - sent, MSG_NOSIGNAL);
    if (count < 0) {
      if (errno == EINTR) continue;
      throw std::runtime_error("Could not write socket response");
    }
    if (count == 0) throw std::runtime_error("Socket closed while writing response");
    sent += static_cast<std::size_t>(count);
  }
}

std::string read_request_line(int descriptor) {
  std::string line;
  std::array<char, 4096> buffer{};
  while (line.size() <= kMaximumRequestBytes) {
    const auto count = recv(descriptor, buffer.data(), buffer.size(), 0);
    if (count < 0) {
      if (errno == EINTR) continue;
      throw std::runtime_error("Could not read socket request");
    }
    if (count == 0) break;
    const std::string_view chunk(buffer.data(), static_cast<std::size_t>(count));
    const auto newline = chunk.find('\n');
    const auto available = newline == std::string_view::npos ? chunk.size() : newline;
    if (line.size() + available > kMaximumRequestBytes)
      throw std::runtime_error("Request exceeds the 64 KiB protocol limit");
    line.append(chunk.data(), available);
    if (newline != std::string_view::npos) return line;
  }
  if (line.empty()) throw std::runtime_error("Empty request");
  if (line.size() > kMaximumRequestBytes)
    throw std::runtime_error("Request exceeds the 64 KiB protocol limit");
  return line;
}

void set_client_timeouts(int descriptor) {
  const timeval timeout{kClientTimeoutSeconds, 0};
  if (setsockopt(descriptor, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) != 0 ||
      setsockopt(descriptor, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) != 0)
    throw std::runtime_error("Could not set client socket timeout");
}

bool same_user(int descriptor) {
  ucred credentials{};
  socklen_t size = sizeof(credentials);
  return getsockopt(descriptor, SOL_SOCKET, SO_PEERCRED, &credentials, &size) == 0 &&
         size == sizeof(credentials) && credentials.uid == geteuid();
}

void serve_one(int descriptor, MemoryStore& store) {
  set_client_timeouts(descriptor);
  if (!same_user(descriptor)) return;
  nlohmann::json response;
  try {
    const std::string line = read_request_line(descriptor);
    const auto request = nlohmann::json::parse(line);
    response = handle_request(request, store);
  } catch (const nlohmann::json::exception& error) {
    response = protocol_invalid_json(error.what());
  } catch (const std::exception& error) {
    response = protocol_error("invalid_request", error.what());
  }
  std::string encoded;
  try {
    encoded = response.dump(-1, ' ', false,
                            nlohmann::json::error_handler_t::replace);
  } catch (const std::exception&) {
    encoded = R"({"protocol_version":1,"ok":false,"error":{"code":"internal_error","message":"response encoding failed"}})";
  }
  if (encoded.size() > kMaximumResponseBytes)
    encoded = R"({"protocol_version":1,"ok":false,"error":{"code":"response_too_large","message":"response exceeds 4 MiB"}})";
  encoded.push_back('\n');
  send_all(descriptor, encoded);
}

}  // namespace

int run_unix_server(const std::string& socket_path, MemoryStore& store) {
  const auto address = socket_address(socket_path);
  verify_socket_parent(socket_path);
  remove_stale_socket(socket_path);
  OwnedSocketPath owned_path(socket_path);

  FileDescriptor listener(socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0));
  if (listener.get() < 0)
    throw std::runtime_error("Could not create Unix socket: " +
                             std::string(std::strerror(errno)));
  if (bind(listener.get(), reinterpret_cast<const sockaddr*>(&address),
           sizeof(address)) != 0)
    throw std::runtime_error("Could not bind memory socket: " +
                             std::string(std::strerror(errno)));
  owned_path.mark_owned();
  if (chmod(socket_path.c_str(), 0600) != 0)
    throw std::runtime_error("Could not set private socket permissions");
  if (listen(listener.get(), 16) != 0)
    throw std::runtime_error("Could not listen on memory socket: " +
                             std::string(std::strerror(errno)));

  struct sigaction action {};
  action.sa_handler = request_stop;
  sigemptyset(&action.sa_mask);
  action.sa_flags = 0;
  sigaction(SIGINT, &action, nullptr);
  sigaction(SIGTERM, &action, nullptr);

  while (!stop_requested) {
    FileDescriptor client(accept4(listener.get(), nullptr, nullptr, SOCK_CLOEXEC));
    if (client.get() < 0) {
      if (errno == EINTR && stop_requested) break;
      if (errno == EINTR) continue;
      throw std::runtime_error("Accepting memory client failed: " +
                               std::string(std::strerror(errno)));
    }
    try {
      serve_one(client.get(), store);
    } catch (const std::exception& error) {
      std::cerr << "plainroot-agent-memoryd: client request failed: "
                << error.what() << '\n';
    }
  }
  return 0;
}

}  // namespace plainroot::agent_memory
