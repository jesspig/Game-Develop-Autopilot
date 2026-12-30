#include "app/commands/log_tail.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "app/output.hpp"
#include "core/observability/sanitize_policy.hpp"
#include "model/json_parse.hpp"
#include "platform/platform.hpp"
#include "services/target/installation.hpp"

namespace gda {
namespace cli {
namespace app {
namespace {

using model::JsonValue;

struct LogSourceSpec {
  std::string_view name;
  std::string_view directory;
  std::string_view filename;
};

constexpr std::array<LogSourceSpec, 4> kLogSources = {{
    {"editor", "editor-output/segments", "output.log"},
    {"debugger", "debugger/runs", "events.jsonl"},
    {"plugin", "operations/sessions", "events.jsonl"},
    {"cli", "cli/operations/runs", "events.jsonl"},
}};

constexpr std::string_view kCursorPrefix = "v1/";
constexpr std::string_view kLegacyRedacted = "<REDACTED>";

bool list_segments(const std::string& root, const LogSourceSpec& spec,
                   std::vector<std::string>& out, std::string& error);

const LogSourceSpec* find_source(std::string_view name) {
  for (const auto& spec : kLogSources) {
    if (spec.name == name) return &spec;
  }
  return nullptr;
}

std::size_t source_order(std::string_view name) {
  for (std::size_t i = 0; i < kLogSources.size(); ++i) {
    if (kLogSources[i].name == name) return i;
  }
  return kLogSources.size();
}

bool valid_segment_name(std::string_view name) {
  if (name.empty() || name.size() > 128) return false;
  if (name == "." || name == "..") return false;
  for (std::size_t i = 0; i < name.size(); ++i) {
    const char c = name[i];
    const bool alnum = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
    if (!alnum && c != '_' && c != '-' && c != '.') return false;
    if (c == '.' && i + 1 < name.size() && name[i + 1] == '.') return false;
  }
  return true;
}

bool parse_offset(std::string_view text, std::uint64_t& out) {
  if (text.empty()) return false;
  const auto result = std::from_chars(text.data(), text.data() + text.size(), out);
  return result.ec == std::errc{} && result.ptr == text.data() + text.size();
}

std::string encoded_segment(std::string_view directory, std::string_view segment) {
  return std::string(directory) + "/" + std::string(segment);
}

bool parse_limit(std::string_view text, std::size_t& limit, std::string& error) {
  std::uint64_t value = 0;
  if (!parse_offset(text, value) || value < 1 || value > kLogTailMaxLimit) {
    error = "--limit must be an integer from 1 to " + std::to_string(kLogTailMaxLimit);
    return false;
  }
  limit = static_cast<std::size_t>(value);
  return true;
}

bool parse_number_field(const JsonValue& object, std::string_view key, std::int64_t& out) {
  const JsonValue* value = object.find(key);
  if (value == nullptr || !value->is_number()) return false;
  const double number = value->as_number();
  if (!(number >= -9.0e18 && number <= 9.0e18)) return false;
  out = static_cast<std::int64_t>(number);
  return true;
}

bool parse_string_field(const JsonValue& object, std::string_view key, std::string& out) {
  const JsonValue* value = object.find(key);
  if (value == nullptr || !value->is_string()) return false;
  out = value->as_string();
  return true;
}

bool parse_bool_field(const JsonValue& object, std::string_view key, bool& out) {
  const JsonValue* value = object.find(key);
  if (value == nullptr || !value->is_boolean()) return false;
  out = value->as_boolean();
  return true;
}

std::string lower_ascii(std::string_view raw) {
  std::string out;
  out.reserve(raw.size());
  for (char ch : raw) out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
  return out;
}

bool sensitive_key(std::string_view raw) {
  const std::string key = lower_ascii(raw);
  if (key == "data") return false;
  return game_develop_autopilot::sanitize_policy::is_sensitive_key(raw);
}

std::string redact_plain_text(std::string_view text, bool& changed);

bool redact_json_tree(JsonValue& value, bool top_level) {
  (void)top_level;
  bool changed = false;
  if (value.is_object()) {
    for (auto& member : value.members()) {
      if (member.second.is_string() && member.second.as_string() == kLegacyRedacted) {
        member.second = JsonValue::string(kLogRedactionMarker);
        changed = true;
        continue;
      }
      if (sensitive_key(member.first)) {
        member.second = JsonValue::string(kLogRedactionMarker);
        changed = true;
        continue;
      }
      changed = redact_json_tree(member.second, false) || changed;
    }
    return changed;
  }
  if (value.is_array()) {
    for (auto& item : value.items()) changed = redact_json_tree(item, false) || changed;
    return changed;
  }
  if (value.is_string()) {
    bool inner_changed = false;
    const std::string cleaned = redact_plain_text(value.as_string(), inner_changed);
    if (inner_changed) {
      value = JsonValue::string(cleaned);
      changed = true;
    }
  }
  return changed;
}

std::string redact_plain_text(std::string_view text, bool& changed) {
  std::string out;
  out.reserve(text.size() + 32);
  std::size_t i = 0;
  while (i < text.size()) {
    if (text.substr(i, kLegacyRedacted.size()) == kLegacyRedacted) {
      out.append(kLogRedactionMarker);
      changed = true;
      i += kLegacyRedacted.size();
      continue;
    }
    const bool quoted_key = text[i] == '"';
    std::string key;
    std::size_t cursor = i + (quoted_key ? 1 : 0);
    if (quoted_key) {
      while (cursor < text.size() && text[cursor] != '"' && text[cursor] != '\n') {
        key.push_back(text[cursor]);
        ++cursor;
      }
      if (cursor >= text.size() || text[cursor] != '"') {
        out.push_back(text[i]);
        ++i;
        continue;
      }
      ++cursor;
      while (cursor < text.size() && (text[cursor] == ' ' || text[cursor] == '\t')) ++cursor;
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
    while (cursor < text.size() && (text[cursor] == ' ' || text[cursor] == '\t')) ++cursor;
    if (key.empty() || cursor >= text.size()) {
      out.push_back(text[i]);
      ++i;
      continue;
    }
    const bool quoted_value = text[cursor] == '"' || text[cursor] == '\'';
    const char quote_char = quoted_value ? text[cursor] : '\0';
    if (quoted_value) ++cursor;
    const std::size_t value_start = cursor;
    if (!sensitive_key(key)) {
      const std::size_t prefix_end = value_start + (quoted_value ? 1 : 0);
      out.append(text.substr(i, prefix_end - i));
      i = prefix_end;
      continue;
    }
    while (cursor < text.size() && text[cursor] != '\n' && text[cursor] != '\r') {
      if (quoted_value && text[cursor] == quote_char) break;
      if (!quoted_value && (text[cursor] == ' ' || text[cursor] == ',' ||
                            text[cursor] == ';' || text[cursor] == '}')) break;
      ++cursor;
    }
    if (cursor == value_start) {
      out.push_back(text[i]);
      ++i;
      continue;
    }
    out.append(text.substr(i, value_start - i));
    out.append(kLogRedactionMarker);
    changed = true;
    i = cursor;
  }
  return out;
}

bool is_leap_year(int year) {
  return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

std::int64_t days_from_civil(int year, unsigned month, unsigned day) {
  year -= month <= 2 ? 1 : 0;
  const int era = (year >= 0 ? year : year - 399) / 400;
  const unsigned year_of_era = static_cast<unsigned>(year - era * 400);
  const unsigned day_of_year = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
  const unsigned day_of_era = year_of_era * 365 + year_of_era / 4 - year_of_era / 100 + day_of_year;
  return static_cast<std::int64_t>(era) * 146097 + static_cast<std::int64_t>(day_of_era) - 719468;
}

bool parse_digits(std::string_view text, std::size_t start, std::size_t count, int& out) {
  if (start + count > text.size()) return false;
  int value = 0;
  for (std::size_t i = start; i < start + count; ++i) {
    if (text[i] < '0' || text[i] > '9') return false;
    value = value * 10 + (text[i] - '0');
  }
  out = value;
  return true;
}

bool parse_iso_ms(std::string_view text, std::int64_t& out) {
  if (text.size() < 20 || text[4] != '-' || text[7] != '-' ||
      (text[10] != 'T' && text[10] != 't' && text[10] != ' ')) return false;
  int year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0;
  if (!parse_digits(text, 0, 4, year) || !parse_digits(text, 5, 2, month) ||
      !parse_digits(text, 8, 2, day) || !parse_digits(text, 11, 2, hour) ||
      !parse_digits(text, 14, 2, minute) || !parse_digits(text, 17, 2, second)) return false;
  if (month < 1 || month > 12 || day < 1 || day > 31 || hour > 23 || minute > 59 || second > 59) return false;
  const int max_day = month == 2 ? (is_leap_year(year) ? 29 : 28)
                                 : ((month == 4 || month == 6 || month == 9 || month == 11) ? 30 : 31);
  if (day > max_day || text[13] != ':') return false;
  std::size_t pos = 19;
  int millis = 0;
  if (pos < text.size() && text[pos] == '.') {
    ++pos;
    std::size_t digits = 0;
    while (pos < text.size() && text[pos] >= '0' && text[pos] <= '9' && digits < 3) {
      millis = millis * 10 + (text[pos] - '0');
      ++pos;
      ++digits;
    }
    if (digits == 0) return false;
    while (pos < text.size() && text[pos] >= '0' && text[pos] <= '9') ++pos;
    while (digits < 3) {
      millis *= 10;
      ++digits;
    }
  }
  int offset_minutes = 0;
  if (pos < text.size() && (text[pos] == 'Z' || text[pos] == 'z')) {
    ++pos;
  } else if (pos + 6 <= text.size() && (text[pos] == '+' || text[pos] == '-')) {
    int offset_hour = 0, offset_min = 0;
    if (!parse_digits(text, pos + 1, 2, offset_hour) || text[pos + 3] != ':' ||
        !parse_digits(text, pos + 4, 2, offset_min) || offset_hour > 23 || offset_min > 59) return false;
    offset_minutes = offset_hour * 60 + offset_min;
    if (text[pos] == '-') offset_minutes = -offset_minutes;
    pos += 6;
  } else {
    return false;
  }
  if (pos != text.size()) return false;
  const std::int64_t days = days_from_civil(year, static_cast<unsigned>(month), static_cast<unsigned>(day));
  out = (((days * 24 + hour) * 60 + minute - offset_minutes) * 60 + second) * 1000 + millis;
  return true;
}

bool parse_since(std::string_view text, std::int64_t& out) {
  if (text.empty()) return false;
  bool digits = true;
  for (char ch : text) {
    if (ch < '0' || ch > '9') {
      digits = false;
      break;
    }
  }
  if (digits) {
    std::uint64_t value = 0;
    if (!parse_offset(text, value) || value > 9000000000000000ULL) return false;
    out = static_cast<std::int64_t>(value);
    return true;
  }
  return parse_iso_ms(text, out);
}

bool resolve_desensitize_enabled() {
  std::string value;
  if (!platform::env_get("GDA_DESENSITIZE", value) || value.empty()) return true;
  const std::string normalized = lower_ascii(value);
  return normalized != "0" && normalized != "false" && normalized != "off" &&
         normalized != "no" && normalized != "null";
}

struct SegmentMeta {
  std::string segment_id;
  std::string segment_path;
  std::string source;
  std::int64_t started_ms = 0;
  std::int64_t ended_ms = 0;
  std::int64_t bytes = 0;
  std::int64_t pid = 0;
  bool complete = false;
  std::string end_reason;
  std::string session_id;
  std::string run_id;
  std::string game_run_id;
};

JsonValue read_json_file(const std::string& path) {
  std::string text;
  std::string error;
  if (!platform::fs_read_file(path, text, error)) return JsonValue::object();
  JsonValue doc;
  std::string parse_error;
  if (!model::parse_json(text, doc, parse_error) || !doc.is_object()) return JsonValue::object();
  return doc;
}

SegmentMeta load_segment_meta(const std::string& root, const LogSourceSpec& spec,
                              const std::string& segment_path, const std::string& segment_name) {
  SegmentMeta meta;
  meta.segment_id = segment_name;
  meta.segment_path = segment_path;
  meta.source = std::string(spec.name);
  const std::string dir = platform::path_join(root, segment_path);
  const JsonValue doc = read_json_file(platform::path_join(dir, "meta.json"));
  parse_string_field(doc, "segment_id", meta.segment_id);
  parse_string_field(doc, "run_id", meta.run_id);
  parse_string_field(doc, "game_run_id", meta.game_run_id);
  parse_string_field(doc, "session_id", meta.session_id);
  parse_string_field(doc, "end_reason", meta.end_reason);
  parse_number_field(doc, "started_at_ms", meta.started_ms);
  parse_number_field(doc, "ended_at_ms", meta.ended_ms);
  parse_number_field(doc, "pid", meta.pid);
  parse_bool_field(doc, "complete", meta.complete);
  std::string content;
  std::string error;
  if (platform::fs_read_file(platform::path_join(dir, std::string(spec.filename)), content, error)) {
    meta.bytes = static_cast<std::int64_t>(content.size());
  }
  return meta;
}

JsonValue segment_meta_json(const SegmentMeta& meta) {
  JsonValue out = JsonValue::object();
  out.set("source", JsonValue::string(meta.source));
  out.set("segment", JsonValue::string(meta.segment_path));
  out.set("segment_id", JsonValue::string(meta.segment_id));
  out.set("started_at_ms", JsonValue::integer(meta.started_ms));
  out.set("ended_at_ms", JsonValue::integer(meta.ended_ms));
  out.set("bytes", JsonValue::integer(meta.bytes));
  out.set("pid", JsonValue::integer(meta.pid));
  out.set("complete", JsonValue::boolean(meta.complete));
  if (!meta.end_reason.empty()) out.set("end_reason", JsonValue::string(meta.end_reason));
  if (!meta.session_id.empty()) out.set("session_id", JsonValue::string(meta.session_id));
  if (!meta.run_id.empty()) out.set("run_id", JsonValue::string(meta.run_id));
  if (!meta.game_run_id.empty()) out.set("game_run_id", JsonValue::string(meta.game_run_id));
  return out;
}

JsonValue collect_links(const std::string& root) {
  JsonValue links = JsonValue::array();
  const std::string sessions = platform::path_join(platform::path_join(root, "debugger"), "sessions");
  if (!platform::fs_is_directory(sessions)) return links;
  std::vector<std::string> names;
  std::string error;
  if (!platform::fs_list_directory(sessions, names, error)) return links;
  std::sort(names.begin(), names.end());
  std::vector<SegmentMeta> editor_segments;
  {
    std::vector<std::string> segment_names;
    if (platform::fs_list_directory(platform::path_join(platform::path_join(root, "editor-output"), "segments"),
                                    segment_names, error)) {
      std::sort(segment_names.begin(), segment_names.end());
      for (const auto& name : segment_names) {
        const std::string path = encoded_segment("editor-output/segments", name);
        const std::string file = platform::path_join(platform::path_join(root, path), "output.log");
        if (!platform::fs_exists(file) || platform::fs_is_directory(file)) continue;
        editor_segments.push_back(load_segment_meta(root, kLogSources[0], path, name));
      }
    }
  }
  for (const auto& name : names) {
    if (name.size() < 6 || name.substr(name.size() - 5) != ".json") continue;
    const JsonValue doc = read_json_file(platform::path_join(sessions, name));
    std::int64_t session_id = 0;
    std::int64_t started_ms = 0;
    std::int64_t pid = 0;
    parse_number_field(doc, "debugger_session_id", session_id);
    parse_number_field(doc, "started_at_ms", started_ms);
    parse_number_field(doc, "editor_pid", pid);
    std::string game_run_id;
    std::string status;
    bool scene_ready = false;
    if (!parse_string_field(doc, "game_run_id", game_run_id)) continue;
    parse_string_field(doc, "status", status);
    parse_bool_field(doc, "scene_ready", scene_ready);
    std::string editor_segment_id;
    std::int64_t best_delta = 60001;
    for (const auto& segment : editor_segments) {
      if (segment.started_ms <= 0 || started_ms <= 0) continue;
      const std::int64_t delta = segment.started_ms > started_ms ? segment.started_ms - started_ms
                                                                : started_ms - segment.started_ms;
      if (delta < best_delta || (delta == best_delta && pid != 0 && segment.pid == pid)) {
        best_delta = delta;
        editor_segment_id = segment.segment_id;
      }
    }
    JsonValue link = JsonValue::object();
    link.set("debugger_session_id", JsonValue::integer(session_id));
    link.set("game_run_id", JsonValue::string(game_run_id));
    link.set("status", JsonValue::string(status));
    link.set("scene_ready", JsonValue::boolean(scene_ready));
    if (!editor_segment_id.empty()) link.set("editor_segment_id", JsonValue::string(editor_segment_id));
    links.push(std::move(link));
  }
  return links;
}

JsonValue collect_segment_index(const std::string& root, const std::vector<LogSourceSpec>& selected) {
  JsonValue out = JsonValue::array();
  for (const auto& spec : selected) {
    std::vector<std::string> segments;
    std::string error;
    if (!list_segments(root, spec, segments, error)) continue;
    for (const auto& name : segments) {
      const std::string path = encoded_segment(spec.directory, name);
      out.push(segment_meta_json(load_segment_meta(root, spec, path, name)));
    }
  }
  return out;
}

JsonValue rotation_info() {
  JsonValue out = JsonValue::object();
  out.set("max_files", JsonValue::integer(static_cast<std::int64_t>(kLogRotationMaxFiles)));
  out.set("max_bytes", JsonValue::integer(kLogRotationMaxBytes));
  return out;
}

JsonValue make_line(const LogSourceSpec& spec, const SegmentMeta& meta, std::uint64_t offset,
                    const std::string& text, const LogQuery& query, bool& changed) {
  JsonValue entry = JsonValue::object();
  JsonValue doc;
  std::string parse_error;
  const bool structured = model::parse_json(text, doc, parse_error) && doc.is_object();
  std::string rendered = text;
  changed = false;
  if (query.redact) {
    if (structured) {
      changed = redact_json_tree(doc, true);
      rendered = doc.dump_compact();
    } else {
      rendered = redact_plain_text(text, changed);
    }
  }
  entry.set("source", JsonValue::string(std::string(spec.name)));
  entry.set("segment", JsonValue::string(meta.segment_path));
  entry.set("offset", JsonValue::number(static_cast<double>(offset)));
  entry.set("line", JsonValue::string(rendered));
  entry.set("segment_id", JsonValue::string(meta.segment_id));
  entry.set("started_at_ms", JsonValue::integer(meta.started_ms));
  entry.set("complete", JsonValue::boolean(meta.complete));
  entry.set("redacted", JsonValue::boolean(query.redact));
  std::int64_t line_ts = meta.started_ms;
  if (structured) {
    static constexpr const char* kNumberFields[] = {"seq", "ts_ms"};
    for (const char* key : kNumberFields) {
      std::int64_t number = 0;
      if (parse_number_field(doc, key, number)) entry.set(key, JsonValue::integer(number));
    }
    if (parse_number_field(doc, "ts_ms", line_ts)) {
      entry.set("ts_ms", JsonValue::integer(line_ts));
    }
    static constexpr const char* kStringFields[] = {
        "type", "severity", "request_id", "ts", "session_id", "run_id",
        "game_run_id", "cli_run_id", "task_id", "side", "category"};
    for (const char* key : kStringFields) {
      std::string value;
      if (parse_string_field(doc, key, value)) entry.set(key, JsonValue::string(value));
    }
  } else {
    entry.set("ts_ms", JsonValue::integer(line_ts));
  }
  return entry;
}

bool matches_query(const JsonValue& entry, const LogQuery& query) {
  if (query.since_ms > 0) {
    std::int64_t ts = 0;
    if (!parse_number_field(entry, "ts_ms", ts) || ts < query.since_ms) return false;
  }
  const std::pair<std::string_view, const std::string*> filters[] = {
      {"type", &query.type},
      {"severity", &query.severity},
      {"request_id", &query.request_id},
      {"session_id", &query.session_id},
      {"run_id", &query.run_id},
  };
  for (const auto& filter : filters) {
    if (filter.second->empty()) continue;
    std::string value;
    if (!parse_string_field(entry, filter.first, value) || value != *filter.second) return false;
  }
  return true;
}

bool list_segments(const std::string& root, const LogSourceSpec& spec, std::vector<std::string>& out,
                   std::string& error) {
  out.clear();
  const std::string directory = platform::path_join(root, std::string(spec.directory));
  if (!platform::fs_is_directory(directory)) return true;
  std::vector<std::string> entries;
  if (!platform::fs_list_directory(directory, entries, error)) return false;
  for (const auto& name : entries) {
    if (!valid_segment_name(name)) continue;
    const std::string segment_dir = platform::path_join(directory, name);
    if (!platform::fs_is_directory(segment_dir)) continue;
    const std::string file = platform::path_join(segment_dir, std::string(spec.filename));
    if (!platform::fs_exists(file) || platform::fs_is_directory(file)) continue;
    out.push_back(name);
  }
  std::sort(out.begin(), out.end());
  return true;
}

struct SourcePage {
  JsonValue lines = JsonValue::array();
  std::string next_cursor;
  bool truncated = false;
  bool budget_exhausted = false;
};

bool collect_source(const std::string& root, const LogSourceSpec& spec, const LogCursor* cursor,
                    const LogQuery& query, std::size_t& remaining_bytes, SourcePage& page,
                    std::string& error, bool* cursor_expired) {
  std::vector<std::string> segments;
  if (!list_segments(root, spec, segments, error)) return false;
  if (segments.empty()) {
    page.next_cursor.clear();
    return true;
  }
  std::size_t start_index = segments.size() - 1;
  std::uint64_t start_offset = 0;
  if (cursor != nullptr) {
    bool found = false;
    for (std::size_t i = 0; i < segments.size(); ++i) {
      if (encoded_segment(spec.directory, segments[i]) == cursor->segment) {
        start_index = i;
        found = true;
        break;
      }
    }
    if (!found) {
      if (cursor_expired != nullptr) *cursor_expired = true;
      error = "cursor segment expired for source " + std::string(spec.name) + ": " + cursor->segment;
      return false;
    }
    start_offset = cursor->offset;
  }
  std::size_t count = 0;
  bool truncated = false;
  for (std::size_t index = start_index; index < segments.size(); ++index) {
    const std::string segment_name = segments[index];
    const std::string segment_path = encoded_segment(spec.directory, segment_name);
    const SegmentMeta meta = load_segment_meta(root, spec, segment_path, segment_name);
    std::string text;
    const std::string file_path =
        platform::path_join(platform::path_join(root, segment_path), std::string(spec.filename));
    if (!platform::fs_read_file(file_path, text, error)) return false;
    const std::uint64_t file_size = static_cast<std::uint64_t>(text.size());
    const std::uint64_t from = index == start_index ? start_offset : 0;
    std::size_t pos = 0;
    while (pos < text.size()) {
      const std::size_t nl = text.find('\n', pos);
      if (nl == std::string::npos) break;
      const std::size_t end = nl;
      const std::size_t next_pos = end + 1;
      if (static_cast<std::uint64_t>(pos) >= from) {
        std::size_t line_end = end;
        if (line_end > pos && text[line_end - 1] == '\r') --line_end;
        const std::string line = text.substr(pos, line_end - pos);
        bool changed = false;
        JsonValue entry = make_line(spec, meta, pos, line, query, changed);
        (void)changed;
        if (matches_query(entry, query)) {
          if (count >= query.limit || line.size() + 160 > remaining_bytes) {
            truncated = true;
            page.budget_exhausted = line.size() + 160 > remaining_bytes;
            break;
          }
          page.lines.push(std::move(entry));
          remaining_bytes -= line.size() + 160;
          ++count;
        }
      }
      pos = next_pos;
    }
    if (truncated) {
      LogCursor next{std::string(spec.name), segment_path, static_cast<std::uint64_t>(pos)};
      encode_log_cursor(next, page.next_cursor);
      break;
    }
    if (index + 1 == segments.size()) {
      LogCursor next{std::string(spec.name), segment_path,
                     std::min(static_cast<std::uint64_t>(pos), file_size)};
      encode_log_cursor(next, page.next_cursor);
    }
  }
  page.truncated = truncated;
  return true;
}

bool select_sources(const std::string& source, std::vector<LogSourceSpec>& out, std::string& error) {
  out.clear();
  if (source == "all") {
    out.assign(kLogSources.begin(), kLogSources.end());
    return true;
  }
  const LogSourceSpec* spec = find_source(source);
  if (spec == nullptr) {
    error = "unknown log source: " + source;
    return false;
  }
  out.push_back(*spec);
  return true;
}

bool resolve_project_root(const CommandContext& context, const char* command, std::string& out) {
  std::string project_option;
  if (context.options != nullptr && context.options->option_text("project", project_option) &&
      !project_option.empty()) {
    if (!services::target::find_godot_project_root(project_option, out) ||
        services::target::project_install_state(out) != services::target::InstallState::kProject) {
      report_failure(context, command, "invalid GDA project installation marker for --project",
                     "reinstall GDA into this project to repair the project installation marker", 3,
                     false, true);
      return false;
    }
    return true;
  }
  const auto installation = services::target::executable_installation();
  if (!installation.error.empty()) {
    report_failure(context, command, installation.error,
                   "reinstall GDA into this project to repair the project installation marker", 3,
                   false, true);
    return false;
  }
  out = installation.project_root;
  return true;
}

bool parse_waited_seconds(const CommandContext& context, double& seconds) {
  seconds = 0;
  std::string text;
  if (context.options == nullptr || !context.options->text("--wait", text) || text.empty()) {
    return true;
  }
  char* end = nullptr;
  const double value = std::strtod(text.c_str(), &end);
  if (*end != '\0' || !(value >= 0 && value <= 60)) {
    seconds = -1;
    return false;
  }
  seconds = value;
  return true;
}

}  // namespace

bool encode_log_cursor(const LogCursor& cursor, std::string& out) {
  out = std::string(kCursorPrefix) + cursor.source + "/" + cursor.segment + "/" +
        std::to_string(cursor.offset);
  return true;
}

bool decode_log_cursor(std::string_view text, LogCursor& out) {
  if (text.substr(0, kCursorPrefix.size()) != kCursorPrefix) return false;
  const std::string body(text.substr(kCursorPrefix.size()));
  const std::size_t first = body.find('/');
  if (first == std::string::npos) return false;
  const std::size_t last = body.rfind('/');
  if (last <= first + 1 || last == body.size() - 1) return false;
  const std::string source = body.substr(0, first);
  const std::string segment = body.substr(first + 1, last - first - 1);
  const std::string offset_text = body.substr(last + 1);
  const LogSourceSpec* spec = find_source(source);
  if (spec == nullptr) return false;
  if (segment.find('\\') != std::string::npos || segment.front() == '/') return false;
  const std::size_t split = segment.rfind('/');
  if (split == std::string::npos) return false;
  const std::string directory = segment.substr(0, split);
  const std::string name = segment.substr(split + 1);
  if (!valid_segment_name(name)) return false;
  if (directory != std::string(spec->directory)) return false;
  std::uint64_t offset = 0;
  if (!parse_offset(offset_text, offset)) return false;
  out.source = source;
  out.segment = segment;
  out.offset = offset;
  return true;
}

bool parse_log_cursor_arg(std::string_view text, LogQuery& query, std::string& error) {
  query.cursors.clear();
  if (text.empty()) return true;
  if (text.front() == '{') {
    JsonValue doc;
    std::string parse_error;
    if (!model::parse_json(std::string(text), doc, parse_error) || !doc.is_object()) {
      error = "--cursor must be a valid cursor string or JSON object of cursors";
      return false;
    }
    for (const auto& member : doc.members()) {
      const std::string& key = member.first;
      const JsonValue& value = member.second;
      if (!value.is_string() || find_source(key) == nullptr) {
        error = "--cursor contains an unknown log source: " + key;
        return false;
      }
      if (value.as_string().empty()) continue;
      LogCursor cursor;
      if (!decode_log_cursor(value.as_string(), cursor) || cursor.source != key) {
        error = "invalid cursor for log source " + key;
        return false;
      }
      query.cursors[cursor.source] = std::move(cursor);
    }
    return true;
  }
  LogCursor cursor;
  if (!decode_log_cursor(text, cursor)) {
    error = "invalid --cursor format";
    return false;
  }
  if (query.source == "all") {
    error = "--cursor for all sources must be a JSON object returned in data.cursors";
    return false;
  }
  if (cursor.source != query.source) {
    error = "--cursor source does not match --source";
    return false;
  }
  query.cursors[cursor.source] = std::move(cursor);
  return true;
}

bool collect_log_tail(const std::string& logs_root, const LogQuery& query, JsonValue& out,
                      std::string& error, bool* cursor_expired) {
  if (cursor_expired != nullptr) *cursor_expired = false;
  std::vector<LogSourceSpec> selected;
  if (!select_sources(query.source, selected, error)) return false;
  JsonValue lines = JsonValue::array();
  JsonValue cursors = JsonValue::object();
  std::size_t remaining_bytes = kLogTailMaxBytes;
  bool truncated = false;
  for (const auto& spec : selected) {
    const auto it = query.cursors.find(std::string(spec.name));
    std::string input_cursor;
    if (it != query.cursors.end()) encode_log_cursor(it->second, input_cursor);
    cursors.set(std::string(spec.name), JsonValue::string(input_cursor));
  }
  for (const auto& spec : selected) {
    SourcePage page;
    const auto it = query.cursors.find(std::string(spec.name));
    bool expired = false;
    if (!collect_source(logs_root, spec, it == query.cursors.end() ? nullptr : &it->second, query,
                        remaining_bytes, page, error, &expired)) {
      if (expired && cursor_expired != nullptr) *cursor_expired = true;
      return false;
    }
    for (const auto& item : page.lines.items()) lines.push(item);
    cursors.set(std::string(spec.name), JsonValue::string(page.next_cursor));
    truncated = truncated || page.truncated;
    if (page.budget_exhausted) break;
  }
  auto& items = lines.items();
  std::stable_sort(items.begin(), items.end(), [](const JsonValue& a, const JsonValue& b) {
    std::int64_t a_ts = 0;
    std::int64_t b_ts = 0;
    parse_number_field(a, "ts_ms", a_ts);
    parse_number_field(b, "ts_ms", b_ts);
    if (a_ts != b_ts) return a_ts < b_ts;
    const std::size_t a_order = source_order(a.find("source")->as_string());
    const std::size_t b_order = source_order(b.find("source")->as_string());
    if (a_order != b_order) return a_order < b_order;
    const std::string& a_segment = a.find("segment")->as_string();
    const std::string& b_segment = b.find("segment")->as_string();
    if (a_segment != b_segment) return a_segment < b_segment;
    return a.find("offset")->as_number() < b.find("offset")->as_number();
  });
  out = JsonValue::object();
  out.set("source", JsonValue::string(query.source));
  out.set("lines", std::move(lines));
  out.set("cursors", std::move(cursors));
  out.set("truncated", JsonValue::boolean(truncated));
  out.set("unredacted", JsonValue::boolean(true));
  out.set("redacted", JsonValue::boolean(query.redact));
  out.set("redaction_marker", JsonValue::string(kLogRedactionMarker));
  out.set("cursor_expired", JsonValue::boolean(false));
  out.set("segments", collect_segment_index(logs_root, selected));
  out.set("links", collect_links(logs_root));
  out.set("rotation", rotation_info());
  if (query.since_ms > 0) out.set("since_ms", JsonValue::integer(query.since_ms));
  return true;
}

int log_tail_command(const CommandContext& context, const std::vector<std::string>& args) {
  if (args.empty() || args[0] != "tail") {
    return report_failure(context, "log.tail", "expected log tail", "run gda log --help", 3, false, true);
  }
  LogQuery query;
  query.redact = resolve_desensitize_enabled();
  std::string cursor_text;
  std::string since_text;
  for (std::size_t i = 1; i < args.size(); ++i) {
    const std::string arg = args[i];
    const std::size_t eq = arg.find('=');
    const std::string name = eq == std::string::npos ? arg : arg.substr(0, eq);
    auto value = [&](std::string& out) -> bool {
      if (eq != std::string::npos) {
        out = arg.substr(eq + 1);
        return true;
      }
      if (i + 1 >= args.size() || args[i + 1].rfind("--", 0) == 0) return false;
      out = args[++i];
      return true;
    };
    if (name == "--source") {
      if (!value(query.source)) return report_failure(context, "log.tail", "missing value for --source", "run gda log --help", 3, false, true);
    } else if (name == "--cursor") {
      if (!value(cursor_text)) return report_failure(context, "log.tail", "missing value for --cursor", "run gda log --help", 3, false, true);
    } else if (name == "--limit") {
      std::string text;
      std::string error;
      if (!value(text) || !parse_limit(text, query.limit, error)) {
        return report_failure(context, "log.tail", error.empty() ? "missing value for --limit" : error, "run gda log --help", 3, false, true);
      }
    } else if (name == "--since") {
      if (!value(since_text) || !parse_since(since_text, query.since_ms)) {
        return report_failure(context, "log.tail", "invalid --since timestamp", "run gda log --help", 3, false, true);
      }
    } else if (name == "--type") {
      if (!value(query.type)) return report_failure(context, "log.tail", "missing value for --type", "run gda log --help", 3, false, true);
    } else if (name == "--severity") {
      if (!value(query.severity)) return report_failure(context, "log.tail", "missing value for --severity", "run gda log --help", 3, false, true);
    } else if (name == "--request-id") {
      if (!value(query.request_id)) return report_failure(context, "log.tail", "missing value for --request-id", "run gda log --help", 3, false, true);
    } else if (name == "--session-id") {
      if (!value(query.session_id)) return report_failure(context, "log.tail", "missing value for --session-id", "run gda log --help", 3, false, true);
    } else if (name == "--run-id") {
      if (!value(query.run_id)) return report_failure(context, "log.tail", "missing value for --run-id", "run gda log --help", 3, false, true);
    } else {
      return report_failure(context, "log.tail", "unrecognized log tail argument: " + name, "run gda log --help", 3, false, true);
    }
  }
  std::string cursor_error;
  if (!parse_log_cursor_arg(cursor_text, query, cursor_error)) {
    return report_failure(context, "log.tail", cursor_error, "run gda log --help", 3, false, true);
  }
  std::vector<LogSourceSpec> selected;
  if (!select_sources(query.source, selected, cursor_error)) {
    return report_failure(context, "log.tail", cursor_error, "run gda log --help", 3, false, true);
  }
  double wait_seconds = 0;
  if (!parse_waited_seconds(context, wait_seconds)) {
    return report_failure(context, "log.tail", "--wait must be between 0 and 60 seconds", "run gda log --help", 3, false, true);
  }
  std::string project_root;
  if (!resolve_project_root(context, "log.tail", project_root)) return 3;
  const std::string logs_root = platform::path_join(project_root, ".gda/logs");
  const std::int64_t deadline = platform::clock_now_millis() +
                                static_cast<std::int64_t>(wait_seconds * 1000.0);
  JsonValue data;
  std::string error;
  for (;;) {
    bool expired = false;
    if (!collect_log_tail(logs_root, query, data, error, &expired)) {
      if (expired) {
        return report_failure(context, "log.tail", error,
                              "restart pagination with a fresh --cursor from gda log tail", 3,
                              false, true);
      }
      return report_failure(context, "log.tail", error, "run gda log --help", 1, false, true);
    }
    if (wait_seconds <= 0 || data.find("lines")->size() > 0 ||
        data.find("truncated")->as_boolean() || platform::clock_now_millis() >= deadline) {
      break;
    }
    platform::sleep_millis(100);
  }
  write_payload(context, std::move(data), "log.tail", true);
  return 0;
}

int log_status_command(const CommandContext& context, const std::vector<std::string>& args) {
  std::string source = "all";
  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::string arg = args[i];
    const std::size_t eq = arg.find('=');
    const std::string name = eq == std::string::npos ? arg : arg.substr(0, eq);
    if (name != "--source") {
      return report_failure(context, "log.status", "unrecognized log status argument: " + name,
                            "run gda log --help", 3, false, true);
    }
    if (eq != std::string::npos) {
      source = arg.substr(eq + 1);
    } else if (i + 1 < args.size() && args[i + 1].rfind("--", 0) != 0) {
      source = args[++i];
    } else {
      return report_failure(context, "log.status", "missing value for --source",
                            "run gda log --help", 3, false, true);
    }
  }
  std::vector<LogSourceSpec> selected;
  std::string error;
  if (!select_sources(source, selected, error)) {
    return report_failure(context, "log.status", error, "run gda log --help", 3, false, true);
  }
  std::string project_root;
  if (!resolve_project_root(context, "log.status", project_root)) return 3;
  const std::string logs_root = platform::path_join(project_root, ".gda/logs");
  JsonValue sources = JsonValue::object();
  for (const auto& spec : selected) {
    std::vector<std::string> segments;
    if (!list_segments(logs_root, spec, segments, error)) {
      return report_failure(context, "log.status", error, "run gda log --help", 1, false, true);
    }
    JsonValue summary = JsonValue::object();
    std::int64_t total_bytes = 0;
    std::string latest_id;
    bool complete = false;
    std::int64_t started_ms = 0;
    std::int64_t ended_ms = 0;
    std::string end_reason;
    for (const auto& name : segments) {
      const std::string path = encoded_segment(spec.directory, name);
      const SegmentMeta meta = load_segment_meta(logs_root, spec, path, name);
      total_bytes += meta.bytes;
      latest_id = meta.segment_id;
      complete = meta.complete;
      started_ms = meta.started_ms;
      ended_ms = meta.ended_ms;
      end_reason = meta.end_reason;
    }
    summary.set("segments", JsonValue::integer(static_cast<std::int64_t>(segments.size())));
    summary.set("total_bytes", JsonValue::integer(total_bytes));
    summary.set("latest_segment_id", JsonValue::string(latest_id));
    summary.set("complete", JsonValue::boolean(complete));
    summary.set("started_at_ms", JsonValue::integer(started_ms));
    summary.set("ended_at_ms", JsonValue::integer(ended_ms));
    if (!end_reason.empty()) summary.set("end_reason", JsonValue::string(end_reason));
    sources.set(std::string(spec.name), std::move(summary));
  }
  const bool redact = resolve_desensitize_enabled();
  JsonValue desensitize = JsonValue::object();
  desensitize.set("redact_on_read", JsonValue::boolean(redact));
  desensitize.set("marker", JsonValue::string(kLogRedactionMarker));
  desensitize.set("disk_unredacted", JsonValue::boolean(true));
  JsonValue data = JsonValue::object();
  data.set("source", JsonValue::string(source));
  data.set("sources", std::move(sources));
  data.set("rotation", rotation_info());
  data.set("desensitize", std::move(desensitize));
  data.set("links", collect_links(logs_root));
  data.set("cursor_expired", JsonValue::boolean(false));
  write_payload(context, std::move(data), "log.status", true);
  return 0;
}

}  // namespace app
}  // namespace cli
}  // namespace gda
