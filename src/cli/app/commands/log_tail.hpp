#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "app/commands/context.hpp"
#include "model/json_value.hpp"

namespace gda {
namespace cli {
namespace app {

constexpr std::size_t kLogTailDefaultLimit = 200;
constexpr std::size_t kLogTailMaxLimit = 1000;
constexpr std::size_t kLogTailMaxBytes = 2 * 1024 * 1024;
constexpr int kLogRotationMaxFiles = 24;
constexpr std::int64_t kLogRotationMaxBytes = 2LL * 1024LL * 1024LL * 1024LL;
constexpr const char* kLogRedactionMarker = "[redacted]";

struct LogCursor {
  std::string source;
  std::string segment;
  std::uint64_t offset = 0;
};

struct LogQuery {
  std::string source = "all";
  std::map<std::string, LogCursor> cursors;
  std::size_t limit = kLogTailDefaultLimit;
  std::int64_t since_ms = 0;
  std::string type;
  std::string severity;
  std::string request_id;
  std::string session_id;
  std::string run_id;
  bool redact = true;
};

bool encode_log_cursor(const LogCursor& cursor, std::string& out);
bool decode_log_cursor(std::string_view text, LogCursor& out);
bool parse_log_cursor_arg(std::string_view text, LogQuery& query, std::string& error);
bool collect_log_tail(const std::string& logs_root, const LogQuery& query, model::JsonValue& out,
                      std::string& error, bool* cursor_expired = nullptr);
int log_tail_command(const CommandContext& context, const std::vector<std::string>& args);
int log_status_command(const CommandContext& context, const std::vector<std::string>& args);

}  // namespace app
}  // namespace cli
}  // namespace gda
