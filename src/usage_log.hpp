#ifndef PLAINROOT_AGENT_MEMORY_USAGE_LOG_HPP
#define PLAINROOT_AGENT_MEMORY_USAGE_LOG_HPP

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace plainroot::agent_memory {

class UsageLog final {
 public:
  explicit UsageLog(std::string_view operation);
  ~UsageLog();

  UsageLog(const UsageLog&) = delete;
  UsageLog& operator=(const UsageLog&) = delete;

  void finish(std::string_view outcome,
              std::optional<std::uint64_t> result_count = std::nullopt) noexcept;

 private:
  std::string operation_;
  std::chrono::steady_clock::time_point started_;
  bool enabled_ = false;
  bool finished_ = false;
};

}  // namespace plainroot::agent_memory

#endif
