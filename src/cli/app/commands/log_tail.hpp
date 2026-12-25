#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "app/commands/context.hpp"
#include "model/json_value.hpp"

namespace gda {
namespace cli {
namespace app {

constexpr std::size_t kLogTailDefaultLimit = 200;
constexpr std::size_t kLogTailMaxLimit = 1000;
constexpr std::size_t kLogTailMaxBytes = 2 * 1024 * 1024;

struct LogCursor {
  std::string source;
  std::string segment;
  std::uint64_t offset = 0;
};

struct LogQuery {
  std::string source = "all";
  std::map<std::string, LogCursor> cursors;
  std::size_t limit = kLogTailDefaultLimit;
};

bool encode_log_cursor(const LogCursor& cursor, std::string& out);
bool decode_log_cursor(std::string_view text, LogCursor& out);
bool parse_log_cursor_arg(std::string_view text, LogQuery& query, std::string& error);
bool collect_log_tail(const std::string& logs_root, const LogQuery& query, model::JsonValue& out,
                      std::string& error);
int log_tail_command(const CommandContext& context, const std::vector<std::string>& args);

}  // namespace app
}  // namespace cli
}  // namespace gda
