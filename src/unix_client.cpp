#include "unix_client.hpp"

#include <array>
#include <cerrno>
#include <cstring>
#include <stdexcept>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace plainroot::agent_memory {
namespace {

constexpr std::size_t kMaximumResponseBytes = 4 * 1024 * 1024;

class FileDescriptor final {
 public:
  explicit FileDescriptor(int descriptor = -1) : descriptor_(descriptor) {}
  ~FileDescriptor() {
    if (descriptor_ >= 0) close(descriptor_);
  }
  int get() const { return descriptor_; }

 private:
  int descriptor_ = -1;
};

void send_all(int descriptor, const std::string& data) {
  std::size_t sent = 0;
  while (sent < data.size()) {
    const auto count = send(descriptor, data.data() + sent, data.size() - sent,
                            MSG_NOSIGNAL);
    if (count < 0) {
      if (errno == EINTR) continue;
      throw std::runtime_error("Could not send request to memory service");
    }
    if (count == 0) throw std::runtime_error("Memory service closed the socket");
    sent += static_cast<std::size_t>(count);
  }
}

}  // namespace

nlohmann::json send_request(const std::string& socket_path,
                            const nlohmann::json& request) {
  sockaddr_un address{};
  if (socket_path.empty() || socket_path.size() >= sizeof(address.sun_path))
    throw std::runtime_error("Unix socket path is empty or too long");
  address.sun_family = AF_UNIX;
  std::memcpy(address.sun_path, socket_path.c_str(), socket_path.size() + 1);

  FileDescriptor socket_fd(socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0));
  if (socket_fd.get() < 0)
    throw std::runtime_error("Could not create Unix socket: " +
                             std::string(std::strerror(errno)));
  if (connect(socket_fd.get(), reinterpret_cast<const sockaddr*>(&address),
              sizeof(address)) != 0)
    throw std::runtime_error("Could not connect to memory service at " +
                             socket_path + ": " + std::strerror(errno));

  std::string encoded = request.dump();
  if (encoded.size() > 64 * 1024)
    throw std::runtime_error("Request exceeds the 64 KiB protocol limit");
  encoded.push_back('\n');
  send_all(socket_fd.get(), encoded);
  shutdown(socket_fd.get(), SHUT_WR);

  std::string response;
  std::array<char, 8192> buffer{};
  while (response.size() <= kMaximumResponseBytes) {
    const auto count = recv(socket_fd.get(), buffer.data(), buffer.size(), 0);
    if (count < 0) {
      if (errno == EINTR) continue;
      throw std::runtime_error("Could not read memory service response");
    }
    if (count == 0) break;
    const std::string_view chunk(buffer.data(), static_cast<std::size_t>(count));
    const auto newline = chunk.find('\n');
    const auto available = newline == std::string_view::npos ? chunk.size() : newline;
    if (response.size() + available > kMaximumResponseBytes)
      throw std::runtime_error("Memory service response exceeds 4 MiB");
    response.append(chunk.data(), available);
    if (newline != std::string_view::npos) break;
  }
  if (response.empty()) throw std::runtime_error("Memory service returned no response");
  return nlohmann::json::parse(response);
}

}  // namespace plainroot::agent_memory
