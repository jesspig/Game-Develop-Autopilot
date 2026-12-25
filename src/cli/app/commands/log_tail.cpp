#include "app/commands/log_tail.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "app/output.hpp"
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

const LogSourceSpec* find_source(std::string_view name) {
  for (const auto& spec : kLogSources) {
    if (spec.name == name) return &spec;
  }
  return nullptr;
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

void push_field_if_present(const JsonValue& object, std::string_view key, const char* target, JsonValue& out) {
  const JsonValue* value = object.find(std::string(key));
  if (value == nullptr) return;
  if (value->is_number()) {
    out.set(target, JsonValue::number(value->as_number()));
  } else if (value->is_string()) {
    out.set(target, JsonValue::string(value->as_string()));
  }
}

JsonValue make_line(const std::string& source, const std::string& segment, std::uint64_t offset,
                    const std::string& text) {
  JsonValue entry = JsonValue::object();
  entry.set("source", JsonValue::string(source));
  entry.set("segment", JsonValue::string(segment));
  entry.set("offset", JsonValue::number(static_cast<double>(offset)));
  entry.set("line", JsonValue::string(text));
  JsonValue doc;
  std::string parse_error;
  if (model::parse_json(text, doc, parse_error) && doc.is_object()) {
    push_field_if_present(doc, "seq", "seq", entry);
    push_field_if_present(doc, "type", "type", entry);
    push_field_if_present(doc, "severity", "severity", entry);
    push_field_if_present(doc, "request_id", "request_id", entry);
    push_field_if_present(doc, "ts", "ts", entry);
  }
  return entry;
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
};

bool collect_source(const std::string& root, const LogSourceSpec& spec, const LogCursor* cursor,
                    std::size_t limit, std::size_t& remaining_bytes, SourcePage& page, std::string& error) {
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
      error = "cursor segment not found for source " + std::string(spec.name) + ": " + cursor->segment;
      return false;
    }
    start_offset = cursor->offset;
  }
  std::size_t count = 0;
  bool truncated = false;
  for (std::size_t index = start_index; index < segments.size(); ++index) {
    const std::string segment_path = encoded_segment(spec.directory, segments[index]);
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
        if (count >= limit || line.size() + 160 > remaining_bytes) {
          truncated = true;
          break;
        }
        page.lines.push(make_line(std::string(spec.name), segment_path, pos, line));
        remaining_bytes -= line.size() + 160;
        ++count;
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
                      std::string& error) {
  std::vector<LogSourceSpec> selected;
  if (query.source == "all") {
    selected.assign(kLogSources.begin(), kLogSources.end());
  } else {
    const LogSourceSpec* spec = find_source(query.source);
    if (spec == nullptr) {
      error = "unknown log source: " + query.source;
      return false;
    }
    selected.push_back(*spec);
  }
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
    if (truncated) break;
    SourcePage page;
    const auto it = query.cursors.find(std::string(spec.name));
    if (!collect_source(logs_root, spec, it == query.cursors.end() ? nullptr : &it->second,
                        query.limit, remaining_bytes, page, error)) {
      return false;
    }
    for (const auto& item : page.lines.items()) lines.push(item);
    cursors.set(std::string(spec.name), JsonValue::string(page.next_cursor));
    truncated = truncated || page.truncated;
    if (truncated) break;
  }
  out = JsonValue::object();
  out.set("source", JsonValue::string(query.source));
  out.set("lines", std::move(lines));
  out.set("cursors", std::move(cursors));
  out.set("truncated", JsonValue::boolean(truncated));
  out.set("unredacted", JsonValue::boolean(true));
  return true;
}

int log_tail_command(const CommandContext& context, const std::vector<std::string>& args) {
  if (args.empty() || args[0] != "tail") {
    return report_failure(context, "log.tail", "expected log tail", "run gda log --help", 3, false, true);
  }
  LogQuery query;
  std::string cursor_text;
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
    } else {
      return report_failure(context, "log.tail", "unrecognized log tail argument: " + name, "run gda log --help", 3, false, true);
    }
  }
  std::string cursor_error;
  if (!parse_log_cursor_arg(cursor_text, query, cursor_error)) {
    return report_failure(context, "log.tail", cursor_error, "run gda log --help", 3, false, true);
  }
  if (query.source != "all" && find_source(query.source) == nullptr) {
    return report_failure(context, "log.tail", "unknown log source: " + query.source, "run gda log --help", 3, false, true);
  }
  std::string project_root;
  std::string project_option;
  if (context.options != nullptr && context.options->option_text("project", project_option) &&
      !project_option.empty()) {
    if (!services::target::find_godot_project_root(project_option, project_root) ||
        services::target::project_install_state(project_root) != services::target::InstallState::kProject) {
      return report_failure(context, "log.tail", "invalid GDA project installation marker for --project",
                            "reinstall GDA into this project to repair the project installation marker", 3, false, true);
    }
  } else {
    const auto installation = services::target::executable_installation();
    if (!installation.error.empty()) {
      return report_failure(context, "log.tail", installation.error,
                            "reinstall GDA into this project to repair the project installation marker", 3, false, true);
    }
    project_root = installation.project_root;
  }
  const std::string logs_root = platform::path_join(project_root, ".gda/logs");
  JsonValue data;
  std::string error;
  if (!collect_log_tail(logs_root, query, data, error)) {
    return report_failure(context, "log.tail", error, "run gda log --help", 1, false, true);
  }
  write_payload(context, std::move(data), "log.tail", true);
  return 0;
}

}  // namespace app
}  // namespace cli
}  // namespace gda
