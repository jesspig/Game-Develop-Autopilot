#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include "core/observability/operation_log.hpp"

namespace game_develop_autopilot {

enum class LogSourceKind { Plugin, Cli, Editor, Debugger };

struct LogRecord {
  std::uint64_t seq = 0;
  std::int64_t ts_ms = 0;
  LogSeverity severity = LogSeverity::Info;
  LogSourceKind source = LogSourceKind::Plugin;
  std::string category;
  std::string type;
  std::string message;
  std::string raw;
};

struct LogTailCursor {
  std::string path;
  std::string segment_key;
  std::size_t lines_read = 0;
  std::size_t bytes_read = 0;
  std::uint64_t last_seq = 0;
};

inline LogRecord log_record_from_operation(const OperationEvent &event) {
  LogRecord record;
  record.seq = event.seq;
  record.ts_ms = event.ts_ms;
  record.severity = event.severity;
  record.source = LogSourceKind::Plugin;
  record.category = operation_category_name(event.category);
  record.type = event.type;
  record.message = event.message;
  return record;
}

inline std::vector<LogRecord> read_jsonl_new(LogTailCursor &cursor, const std::string &path,
                                             const std::string &segment_key, LogSourceKind source) {
  std::vector<LogRecord> out;
  if (path.empty()) return out;
  if (cursor.path != path || cursor.segment_key != segment_key) {
    cursor = LogTailCursor{};
    cursor.path = path;
    cursor.segment_key = segment_key;
  }
  std::ifstream in(std::filesystem::u8path(path), std::ios::binary);
  if (!in) return out;
  std::string line;
  std::size_t index = 0;
  while (std::getline(in, line)) {
    const std::size_t current = index++;
    if (current < cursor.lines_read) continue;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty()) {
      cursor.lines_read = index;
      continue;
    }
    util::JsonValue doc;
    try {
      doc = util::JsonValue::Parse(line);
    } catch (...) {
      cursor.lines_read = index;
      continue;
    }
    if (!doc.IsObject()) {
      cursor.lines_read = index;
      continue;
    }
    const util::JsonValue *seq_node = doc.Find("seq");
    const std::uint64_t record_seq =
        seq_node && seq_node->IsInt() ? static_cast<std::uint64_t>(seq_node->GetInt()) : 0;
    if (record_seq != 0 && record_seq <= cursor.last_seq) {
      cursor.lines_read = index;
      continue;
    }
    LogRecord record;
    record.seq = record_seq;
    record.raw = line;
    record.source = source;
    record.category = source == LogSourceKind::Cli ? "cli" : "debugger";
    const util::JsonValue *ts_node = doc.Find("ts_ms");
    if (ts_node && ts_node->IsInt()) {
      record.ts_ms = static_cast<std::int64_t>(ts_node->GetInt());
    }
    const util::JsonValue *severity_node = doc.Find("severity");
    if (severity_node && severity_node->IsString()) {
      LogSeverity parsed = LogSeverity::Info;
      if (operation_parse_severity(severity_node->GetString(), &parsed)) record.severity = parsed;
    }
    const util::JsonValue *type_node = doc.Find("type");
    if (type_node && type_node->IsString()) record.type = type_node->GetString();
    const util::JsonValue *message_node = doc.Find("message");
    record.message = message_node && message_node->IsString() ? message_node->GetString() : line;
    if (record_seq > cursor.last_seq) cursor.last_seq = record_seq;
    cursor.lines_read = index;
    out.push_back(std::move(record));
  }
  return out;
}

inline std::vector<LogRecord> read_text_new(LogTailCursor &cursor, const std::string &path,
                                            const std::string &segment_key, const std::string &text) {
  std::vector<LogRecord> out;
  if (cursor.segment_key != segment_key || cursor.path != path || text.size() < cursor.bytes_read) {
    cursor = LogTailCursor{};
    cursor.path = path;
    cursor.segment_key = segment_key;
  }
  if (text.size() <= cursor.bytes_read) return out;
  const std::string added = text.substr(cursor.bytes_read);
  cursor.bytes_read = text.size();
  std::size_t start = 0;
  while (start < added.size()) {
    const std::size_t end = added.find('\n', start);
    std::string line = added.substr(start, end == std::string::npos ? std::string::npos : end - start);
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (!line.empty()) {
      LogRecord record;
      record.source = LogSourceKind::Editor;
      record.severity = LogSeverity::Info;
      record.category = "editor";
      record.type = "editor.output";
      record.message = line;
      record.raw = line;
      out.push_back(std::move(record));
    }
    if (end == std::string::npos) break;
    start = end + 1;
  }
  return out;
}

} // namespace game_develop_autopilot
