#include "core/control/log_stream.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/observability/sanitize_policy.hpp"
#include "util/json_value.hpp"

namespace gda {
namespace control {
namespace log_stream_detail {

namespace sp = game_develop_autopilot::sanitize_policy;
using game_develop_autopilot::util::DuplicateKeyPolicy;
using game_develop_autopilot::util::JsonValue;

struct SourceSpec {
  std::string_view name;
  std::string_view directory;
  std::string_view filename;
};

constexpr std::array<SourceSpec, 4> kSources = {{
    {"editor", "editor-output/segments", "output.log"},
    {"debugger", "debugger/runs", "events.jsonl"},
    {"plugin", "operations/sessions", "events.jsonl"},
    {"cli", "cli/operations/runs", "events.jsonl"},
}};

constexpr std::string_view kLegacyMarker = "<REDACTED>";
constexpr std::string_view kReadoutMarker = "[redacted]";

bool valid_segment_name(std::string_view name) {
  if (name.empty() || name.size() > 128 || name == "." || name == "..") {
    return false;
  }
  for (std::size_t i = 0; i < name.size(); ++i) {
    const char c = name[i];
    const bool alnum = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                       (c >= '0' && c <= '9');
    if (!alnum && c != '_' && c != '-' && c != '.') return false;
    if (c == '.' && i + 1 < name.size() && name[i + 1] == '.') return false;
  }
  return true;
}

const SourceSpec* find_source(std::string_view name) {
  for (const SourceSpec& spec : kSources) {
    if (spec.name == name) return &spec;
  }
  return nullptr;
}

std::vector<std::string> list_segments(const std::string& root,
                                       const SourceSpec& spec) {
  std::vector<std::string> out;
  const std::filesystem::path dir =
      std::filesystem::path(root) / std::string(spec.directory);
  std::error_code ec;
  if (!std::filesystem::is_directory(dir, ec)) return out;
  for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
    const std::string name = entry.path().filename().string();
    if (!valid_segment_name(name)) continue;
    const auto file = entry.path() / std::string(spec.filename);
    if (!std::filesystem::is_regular_file(file, ec)) continue;
    out.push_back(name);
  }
  std::sort(out.begin(), out.end());
  return out;
}

std::uint64_t segment_size(const std::string& root, const SourceSpec& spec,
                           const std::string& segment) {
  const auto file = std::filesystem::path(root) / std::string(spec.directory) /
                    segment / std::string(spec.filename);
  std::error_code ec;
  const auto size = std::filesystem::file_size(file, ec);
  return ec ? 0 : static_cast<std::uint64_t>(size);
}

std::string replace_marker(std::string text) {
  if (text.find(kLegacyMarker) == std::string::npos) return text;
  std::string out;
  out.reserve(text.size());
  for (std::size_t i = 0; i < text.size();) {
    if (text.compare(i, kLegacyMarker.size(), kLegacyMarker) == 0) {
      out.append(kReadoutMarker);
      i += kLegacyMarker.size();
    } else {
      out.push_back(text[i]);
      ++i;
    }
  }
  return out;
}

bool sensitive_key(std::string_view raw) {
  return sp::is_sensitive_key(raw);
}

std::string redact_plain_text(std::string_view text, bool& changed) {
  std::string out;
  out.reserve(text.size() + 32);
  std::size_t i = 0;
  while (i < text.size()) {
    if (text.substr(i, kLegacyMarker.size()) == kLegacyMarker) {
      out.append(kReadoutMarker);
      changed = true;
      i += kLegacyMarker.size();
      continue;
    }
    const bool quoted_key = text[i] == '"';
    std::string key;
    std::size_t cursor = i + (quoted_key ? 1 : 0);
    if (quoted_key) {
      while (cursor < text.size() && text[cursor] != '"' &&
             text[cursor] != '\n' && text[cursor] != '\r') {
        if (text[cursor] == '\\' && cursor + 1 < text.size()) {
          cursor += 2;
          continue;
        }
        key.push_back(text[cursor]);
        ++cursor;
      }
      if (cursor >= text.size() || text[cursor] != '"') {
        out.push_back(text[i]);
        ++i;
        continue;
      }
      ++cursor;
      while (cursor < text.size() && (text[cursor] == ' ' || text[cursor] == '\t')) {
        ++cursor;
      }
      if (cursor >= text.size() || text[cursor] != ':') {
        out.push_back(text[i]);
        ++i;
        continue;
      }
      ++cursor;
    } else {
      const unsigned char lead = static_cast<unsigned char>(text[i]);
      if (!std::isalpha(lead) && text[i] != '_') {
        out.push_back(text[i]);
        ++i;
        continue;
      }
      while (cursor < text.size()) {
        const unsigned char c = static_cast<unsigned char>(text[cursor]);
        if (!std::isalnum(c) && c != '_' && c != '-' && c != '.') break;
        key.push_back(text[cursor]);
        ++cursor;
      }
      if (cursor >= text.size() || (text[cursor] != '=' && text[cursor] != ':')) {
        out.push_back(text[i]);
        ++i;
        continue;
      }
      ++cursor;
    }
    while (cursor < text.size() && (text[cursor] == ' ' || text[cursor] == '\t')) {
      ++cursor;
    }
    if (key.empty() || !sensitive_key(key) || cursor >= text.size()) {
      out.push_back(text[i]);
      ++i;
      continue;
    }
    const bool quoted_value = text[cursor] == '"' || text[cursor] == '\'';
    const char quote_char = quoted_value ? text[cursor] : '\0';
    if (quoted_value) ++cursor;
    const std::size_t value_start = cursor;
    while (cursor < text.size() && text[cursor] != '\n' && text[cursor] != '\r') {
      if (quoted_value && text[cursor] == '\\' && cursor + 1 < text.size()) {
        cursor += 2;
        continue;
      }
      if (quoted_value && text[cursor] == quote_char) break;
      if (!quoted_value && (text[cursor] == ' ' || text[cursor] == ',' ||
                            text[cursor] == ';' || text[cursor] == '}')) {
        break;
      }
      ++cursor;
    }
    if (cursor == value_start) {
      out.push_back(text[i]);
      ++i;
      continue;
    }
    out.append(text.substr(i, value_start - i));
    out.append(kReadoutMarker);
    changed = true;
    i = cursor;
  }
  return out;
}

std::string string_member(const JsonValue& object, std::string_view key) {
  const JsonValue* value = object.Find(key);
  if (value == nullptr || !value->IsString()) return std::string();
  return value->GetString();
}

bool severity_matches(const std::string& severity, const std::string& filter) {
  if (filter == "all") return true;
  if (filter == "error") return severity == "error";
  if (filter == "warning") return severity == "error" || severity == "warning";
  return true;
}

JsonValue redact_node(const JsonValue& value, bool top_level, bool& changed) {
  if (value.IsObject()) {
    JsonValue out(JsonValue::object_tag);
    for (const auto& entry : value.GetObject()) {
      if (sp::is_sensitive_key(entry.first) &&
          !(top_level && entry.first == "data")) {
        out[entry.first] = JsonValue(std::string(kReadoutMarker));
        changed = true;
        continue;
      }
      out[entry.first] = redact_node(entry.second, false, changed);
    }
    return out;
  }
  if (value.IsArray()) {
    JsonValue out(JsonValue::array_tag);
    for (const JsonValue& item : value.GetArray()) {
      out.PushBack(redact_node(item, false, changed));
    }
    return out;
  }
  if (value.IsString()) {
    bool inner_changed = false;
    const std::string cleaned = redact_plain_text(value.GetString(), inner_changed);
    if (inner_changed) {
      changed = true;
      return JsonValue(cleaned);
    }
    return value;
  }
  return value;
}

void decode_line(std::string_view raw, bool redact, LogStreamItem& item) {
  bool changed = false;
  std::string text(raw);
  if (!text.empty() && text.back() == '\r') text.pop_back();
  JsonValue doc;
  bool parsed = false;
  try {
    doc = JsonValue::Parse(text, DuplicateKeyPolicy::compat);
    parsed = doc.IsObject();
  } catch (const game_develop_autopilot::util::JsonError&) {
    parsed = false;
  }
  if (parsed) {
    if (redact) {
      doc = redact_node(doc, true, changed);
    }
    item.severity = string_member(doc, "severity");
    item.type = string_member(doc, "type");
    item.ts = string_member(doc, "ts");
    item.request_id = string_member(doc, "request_id");
    item.message = string_member(doc, "message");
    if (item.severity.empty()) item.severity = "info";
    if (redact && !item.message.empty()) {
      const std::string cleaned = redact_plain_text(item.message, changed);
      if (cleaned != item.message) {
        item.message = cleaned;
        doc["message"] = JsonValue(cleaned);
      }
    }
    item.line = doc.Dump();
    if (redact) item.line = replace_marker(item.line);
    if (item.message.empty()) item.message = item.line;
  } else {
    item.severity = "info";
    if (text.find("SCRIPT ERROR") != std::string::npos ||
        text.find("ERROR") != std::string::npos ||
        text.find("error:") != std::string::npos) {
      item.severity = "error";
    }
    item.message = redact ? redact_plain_text(text, changed) : text;
    item.line = item.message;
  }
  item.redacted = redact && (changed || item.line.find(kReadoutMarker) != std::string::npos ||
                             text.find(kLegacyMarker) != std::string::npos);
}

} // namespace log_stream_detail

namespace ls = log_stream_detail;

LogStream::LogStream(std::string logs_root) : logs_root_(std::move(logs_root)) {}

void LogStream::set_logs_root(std::string logs_root) {
  logs_root_ = std::move(logs_root);
}

bool LogStream::subscribe(std::uint64_t connection_id, const std::string& source,
                          const std::string& severity, bool redact,
                          std::string& error) {
  error.clear();
  if (connection_id == 0) {
    error = "connection id is required";
    return false;
  }
  if (source != "all" && ls::find_source(source) == nullptr) {
    error = "unsupported log stream source";
    return false;
  }
  if (severity != "all" && severity != "error" && severity != "warning") {
    error = "unsupported log stream severity";
    return false;
  }
  if (subscriptions_.find(connection_id) == subscriptions_.end() &&
      subscriptions_.size() >= kMaxSubscriptions) {
    error = "log stream subscription limit reached";
    return false;
  }
  const auto existing = subscriptions_.find(connection_id);
  if (existing != subscriptions_.end()) {
    Subscription& subscription = existing->second;
    subscription.source = source;
    subscription.severity = severity;
    subscription.redact = redact;
    subscription.primed = false;
    prime_cursors(subscription);
    return true;
  }
  Subscription subscription;
  subscription.connection_id = connection_id;
  subscription.source = source;
  subscription.severity = severity;
  subscription.redact = redact;
  prime_cursors(subscription);
  subscriptions_[connection_id] = std::move(subscription);
  return true;
}

bool LogStream::unsubscribe(std::uint64_t connection_id) {
  return subscriptions_.erase(connection_id) > 0;
}

void LogStream::close_connection(std::uint64_t connection_id) {
  subscriptions_.erase(connection_id);
}

std::size_t LogStream::subscription_count() const { return subscriptions_.size(); }

void LogStream::prime_cursors(Subscription& subscription) {
  for (const ls::SourceSpec& spec : ls::kSources) {
    if (subscription.source != "all" && subscription.source != spec.name) continue;
    if (subscription.cursors.find(std::string(spec.name)) !=
        subscription.cursors.end()) continue;
    const std::vector<std::string> segments = ls::list_segments(logs_root_, spec);
    Cursor cursor;
    cursor.initialized = true;
    if (!segments.empty()) {
      cursor.segment = segments.back();
      cursor.offset = ls::segment_size(logs_root_, spec, cursor.segment);
    }
    subscription.cursors[std::string(spec.name)] = std::move(cursor);
  }
}

bool LogStream::collect_source(Subscription& subscription,
                               const std::string& source_name,
                               std::vector<LogStreamItem>& out,
                               std::size_t budget) {
  const ls::SourceSpec* spec = ls::find_source(source_name);
  if (spec == nullptr) return true;
  const std::vector<std::string> segments = ls::list_segments(logs_root_, *spec);
  const std::size_t limit = out.size() + budget;
  Cursor& cursor = subscription.cursors[source_name];
  std::size_t start = 0;
  if (cursor.initialized && !cursor.segment.empty()) {
    const auto found = std::find(segments.begin(), segments.end(), cursor.segment);
    if (found != segments.end()) {
      start = static_cast<std::size_t>(found - segments.begin());
    } else {
      ++subscription.dropped;
      cursor.segment.clear();
      cursor.offset = 0;
      cursor.initialized = !segments.empty();
    }
  }
  for (std::size_t index = start; index < segments.size(); ++index) {
    if (out.size() >= limit) return false;
    const std::string& segment = segments[index];
    const auto path = std::filesystem::path(logs_root_) /
                      std::string(spec->directory) / segment /
                      std::string(spec->filename);
    std::ifstream input(path, std::ios::binary);
    if (!input) {
      cursor.segment = segment;
      cursor.offset = 0;
      cursor.initialized = true;
      continue;
    }
    std::uint64_t offset =
        (cursor.initialized && segment == cursor.segment) ? cursor.offset : 0;
    const std::uint64_t current_size = ls::segment_size(logs_root_, *spec, segment);
    if (offset > current_size) {
      ++subscription.dropped;
      offset = 0;
      cursor.offset = 0;
      cursor.segment = segment;
      cursor.initialized = true;
    }
    input.seekg(static_cast<std::streamoff>(offset));
    if (!input) {
      cursor.segment = segment;
      cursor.offset = 0;
      cursor.initialized = true;
      continue;
    }
    std::string raw;
    while (out.size() < limit) {
      const std::uint64_t line_start = offset;
      raw.clear();
      bool terminated = false;
      bool oversized = false;
      for (;;) {
        const int ch = input.get();
        if (ch == std::char_traits<char>::eof()) break;
        ++offset;
        if (ch == '\n') {
          terminated = true;
          break;
        }
        if (raw.size() < kMaxLineBytes) {
          raw.push_back(static_cast<char>(ch));
        } else {
          oversized = true;
        }
      }
      if (!terminated) {
        offset = line_start;
        break;
      }
      if (oversized) {
        ++subscription.dropped;
      } else {
        LogStreamItem item;
        item.connection_id = subscription.connection_id;
        item.source = source_name;
        item.segment = segment;
        item.offset = line_start;
        ls::decode_line(raw, subscription.redact, item);
        item.dropped = subscription.dropped;
        if (ls::severity_matches(item.severity, subscription.severity)) {
          item.seq = ++subscription.seq;
          out.push_back(std::move(item));
        }
      }
      cursor.segment = segment;
      cursor.offset = offset;
      cursor.initialized = true;
    }
    if (out.size() >= limit) {
      cursor.segment = segment;
      cursor.offset = offset;
      cursor.initialized = true;
      return false;
    }
  }
  return true;
}

std::vector<LogStreamItem> LogStream::poll(std::int64_t now_ms) {
  std::vector<LogStreamItem> out;
  if (subscriptions_.empty()) return out;
  for (auto& entry : subscriptions_) {
    Subscription& subscription = entry.second;
    if (subscription.primed &&
        now_ms - subscription.last_poll_ms < kPollIntervalMs) {
      continue;
    }
    subscription.primed = true;
    subscription.last_poll_ms = now_ms;
    const std::size_t source_budget =
        subscription.source == "all"
            ? std::max<std::size_t>(1, kMaxItemsPerTick / ls::kSources.size())
            : kMaxItemsPerTick;
    for (const ls::SourceSpec& spec : ls::kSources) {
      if (subscription.source != "all" && subscription.source != spec.name) {
        continue;
      }
      collect_source(subscription, std::string(spec.name), out, source_budget);
    }
  }
  return out;
}

} // namespace control
} // namespace gda
