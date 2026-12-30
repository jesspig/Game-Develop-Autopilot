#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace gda {
namespace control {

struct LogStreamItem {
  std::uint64_t connection_id = 0;
  std::uint64_t seq = 0;
  std::string source;
  std::string segment;
  std::uint64_t offset = 0;
  std::string severity;
  std::string type;
  std::string ts;
  std::string message;
  std::string request_id;
  std::string line;
  bool redacted = true;
  std::uint64_t dropped = 0;
};

class LogStream {
public:
  static constexpr std::size_t kMaxSubscriptions = 8;
  static constexpr std::size_t kMaxItemsPerTick = 32;
  static constexpr std::size_t kMaxLineBytes = 4096;
  static constexpr std::int64_t kPollIntervalMs = 200;

  explicit LogStream(std::string logs_root);

  void set_logs_root(std::string logs_root);
  const std::string& logs_root() const { return logs_root_; }
  bool subscribe(std::uint64_t connection_id, const std::string& source,
                 const std::string& severity, bool redact, std::string& error);
  bool unsubscribe(std::uint64_t connection_id);
  void close_connection(std::uint64_t connection_id);
  std::size_t subscription_count() const;
  std::vector<LogStreamItem> poll(std::int64_t now_ms);

private:
  struct Cursor {
    std::string segment;
    std::uint64_t offset = 0;
    bool initialized = false;
  };
  struct Subscription {
    std::uint64_t connection_id = 0;
    std::string source;
    std::string severity;
    bool redact = true;
    bool primed = false;
    std::int64_t last_poll_ms = 0;
    std::uint64_t seq = 0;
    std::uint64_t dropped = 0;
    std::map<std::string, Cursor> cursors;
  };

  void prime_cursors(Subscription& subscription);
  bool collect_source(Subscription& subscription, const std::string& source_name,
                      std::vector<LogStreamItem>& out, std::size_t budget);

  std::string logs_root_;
  std::map<std::uint64_t, Subscription> subscriptions_;
};

} // namespace control
} // namespace gda
