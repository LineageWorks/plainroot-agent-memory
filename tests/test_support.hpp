#pragma once

#include <filesystem>
#include <stdexcept>
#include <string>
#include <unistd.h>
#include <vector>
#include <cstdlib>

class TemporaryDirectory final {
 public:
  TemporaryDirectory() {
    std::string pattern = "/tmp/plainroot-agent-memory-test.XXXXXX";
    std::vector<char> writable(pattern.begin(), pattern.end());
    writable.push_back('\0');
    char* result = mkdtemp(writable.data());
    if (result == nullptr) throw std::runtime_error("mkdtemp failed");
    path_ = result;
  }
  ~TemporaryDirectory() {
    std::error_code ignored;
    std::filesystem::remove_all(path_, ignored);
  }
  const std::filesystem::path& path() const { return path_; }

 private:
  std::filesystem::path path_;
};

inline void require(bool condition, const std::string& message) {
  if (!condition) throw std::runtime_error(message);
}
