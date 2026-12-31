#pragma once

#include <cctype>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "model/json_parse.hpp"
#include "model/json_value.hpp"
#include "platform/lock.hpp"
#include "platform/platform.hpp"

namespace gda {
namespace cli {
namespace services {
namespace target {

struct InstanceRegistration {
  std::string instance_id;
  std::string backend;
  std::string host;
  int port = 0;
  std::string project;
  std::string updated_at;
  bool stale = false;
};

inline bool valid_backend(std::string_view text) {
  if (text.empty() || text.size() > 64) return false;
  for (const char ch : text) {
    const bool ok = (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-';
    if (!ok) return false;
  }
  return true;
}

inline bool valid_loopback_host(std::string_view text) {
  return text == "127.0.0.1" || text == "::1";
}

inline bool valid_instance_id(std::string_view text) {
  return !text.empty() && text.size() <= 128;
}

inline bool valid_port(int port) { return port >= 1 && port <= 65535; }

inline bool valid_registration(const InstanceRegistration& record) {
  return valid_instance_id(record.instance_id) && valid_backend(record.backend) &&
         valid_loopback_host(record.host) && valid_port(record.port) && !record.updated_at.empty();
}

inline std::string redact_value(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  std::size_t i = 0;
  while (i < text.size()) {
    const bool at_key = (i == 0 || text[i - 1] == '"' || text[i - 1] == '=' || text[i - 1] == ':' ||
                         text[i - 1] == ' ' || text[i - 1] == '\n');
    const bool token_key = text.substr(i).rfind("gda_token", 0) == 0 ||
                           text.substr(i).rfind("auth_token", 0) == 0 ||
                           text.substr(i).rfind("token", 0) == 0;
    if (at_key && token_key) {
      const std::size_t keyword = text.substr(i).rfind("gda_token", 0) == 0 ? 9 :
                                  text.substr(i).rfind("auth_token", 0) == 0 ? 10 : 5;
      std::size_t j = i + keyword;
      while (j < text.size() && (text[j] == '"' || text[j] == '\'' || text[j] == ' ' ||
                                 text[j] == ':' || text[j] == '=')) ++j;
      if (j < text.size() && text[j] == '"') {
        const std::size_t close = text.find('"', j + 1);
        if (close != std::string_view::npos) {
          out.append(text.substr(i, j - i));
          out += "\"REDACTED\"";
          i = close + 1;
          continue;
        }
      }
      const std::size_t end = text.find_first_of(" \t\r\n,\"}'", j);
      const std::size_t stop = end == std::string_view::npos ? text.size() : end;
      if (stop > j) {
        out.append(text.substr(i, j - i));
        out += "REDACTED";
        i = stop;
        continue;
      }
    }
    const bool windows_path = text[i] >= 'A' && text[i] <= 'Z' && i + 2 < text.size() &&
                              text[i + 1] == ':' && (text[i + 2] == '\\' || text[i + 2] == '/');
    const bool posix_path = text[i] == '/' && i + 1 < text.size() &&
                            text[i + 1] != '/' && text[i + 1] != ' ' && text[i + 1] != '"';
    if (windows_path || posix_path) {
      std::size_t end = i + 1;
      while (end < text.size()) {
        const char ch = text[end];
        if (ch == ' ' || ch == '"' || ch == '\'' || ch == ',' || ch == '}' || ch == ']' ||
            ch == '\n' || ch == '\r' || ch == ';') break;
        ++end;
      }
      out += "REDACTED_PATH";
      i = end;
      continue;
    }
    out.push_back(text[i]);
    ++i;
  }
  return out;
}

inline const model::JsonValue* member(const model::JsonValue& object, std::string_view key) {
  return object.is_object() ? object.find(key) : nullptr;
}

inline std::string string_field(const model::JsonValue& object, std::string_view key) {
  const model::JsonValue* value = member(object, key);
  return value != nullptr && value->is_string() ? value->as_string() : std::string();
}

inline std::string escape_json(std::string_view text) {
  std::string out;
  out.reserve(text.size() + 2);
  for (const char ch : text) {
    if (ch == '"' || ch == '\\') {
      out.push_back('\\');
      out.push_back(ch);
    } else if (static_cast<unsigned char>(ch) < 0x20) {
      out += "\\u00";
      const unsigned char code = static_cast<unsigned char>(ch);
      out.push_back(code < 16 ? '0' : '1');
      out.push_back("0123456789abcdef"[code % 16]);
    } else {
      out.push_back(ch);
    }
  }
  return out;
}

inline bool parse_registration_line(std::string_view line, InstanceRegistration& out) {
  model::JsonValue document;
  std::string error;
  if (!model::parse_json(line, document, error) || !document.is_object()) return false;
  InstanceRegistration record;
  record.instance_id = string_field(document, "instance_id");
  record.backend = string_field(document, "backend");
  record.host = string_field(document, "host");
  const model::JsonValue* port = member(document, "port");
  if (port != nullptr && port->is_number()) record.port = static_cast<int>(port->as_number());
  record.project = string_field(document, "project");
  record.updated_at = string_field(document, "updated_at");
  const model::JsonValue* stale = member(document, "stale");
  record.stale = stale != nullptr && stale->is_boolean() && stale->as_boolean();
  if (!valid_registration(record)) return false;
  out = record;
  return true;
}

inline std::string serialize_registration(const InstanceRegistration& record) {
  std::string line = "{\"instance_id\":\"" + escape_json(record.instance_id) + "\",\"backend\":\"" +
                     escape_json(record.backend) + "\",\"host\":\"" + escape_json(record.host) +
                     "\",\"port\":" + std::to_string(record.port) + ",\"project\":\"" +
                     escape_json(record.project) + "\",\"updated_at\":\"" + escape_json(record.updated_at) + "\"";
  if (record.stale) line += ",\"stale\":true";
  line += "}";
  return line;
}

inline bool load_registrations(std::string_view path, std::vector<InstanceRegistration>& out,
                               std::string& error) {
  out.clear();
  error.clear();
  if (!platform::fs_exists(path) || platform::fs_is_directory(path)) return true;
  std::string text;
  if (!platform::fs_read_file(path, text, error)) return false;
  std::size_t start = 0;
  while (start <= text.size()) {
    const std::size_t end = text.find('\n', start);
    std::string line = text.substr(start, end == std::string::npos ? std::string::npos : end - start);
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (!line.empty()) {
      InstanceRegistration record;
      if (!parse_registration_line(line, record)) {
        error = "invalid registration record";
        return false;
      }
      out.push_back(record);
    }
    if (end == std::string::npos) break;
    start = end + 1;
  }
  return true;
}

inline bool write_registrations(std::string_view path, const std::vector<InstanceRegistration>& records,
                                std::string& error) {
  const std::string parent = platform::path_parent(path);
  if (!parent.empty() && !platform::fs_make_directories(parent, error)) return false;
  std::string text;
  for (const InstanceRegistration& record : records) {
    text += serialize_registration(record);
    text.push_back('\n');
  }
  return platform::fs_write_file(path, text, error);
}

namespace detail {

class RegistryLock {
 public:
  RegistryLock(std::string_view path, std::string& error) : path_(std::string(path) + ".lock") {
    const platform::LockAttempt attempt = platform::lock_acquire(
        path_, platform::kLockDefaultTimeoutMillis, platform::kLockDefaultStaleMillis);
    if (attempt.outcome == platform::LockOutcome::Acquired) {
      held_ = true;
      return;
    }
    error = "cannot acquire registry lock: " + path_;
    if (!attempt.error.empty()) error += " (" + attempt.error + ")";
  }
  ~RegistryLock() {
    if (held_) platform::lock_release(path_);
  }
  RegistryLock(const RegistryLock&) = delete;
  RegistryLock& operator=(const RegistryLock&) = delete;

 private:
  std::string path_;
  bool held_ = false;
};

}  // namespace detail

inline bool register_instance(std::string_view path, const InstanceRegistration& record,
                              std::string& error) {
  error.clear();
  if (!valid_registration(record)) {
    error = "invalid instance registration";
    return false;
  }
  detail::RegistryLock lock(path, error);
  if (!error.empty()) return false;
  std::vector<InstanceRegistration> records;
  if (!load_registrations(path, records, error)) return false;
  for (InstanceRegistration& existing : records) {
    if (existing.instance_id != record.instance_id) continue;
    if (existing.backend != record.backend || existing.host != record.host || existing.port != record.port) {
      error = "instance_id already registered with a different endpoint";
      return false;
    }
    existing = record;
    return write_registrations(path, records, error);
  }
  records.push_back(record);
  return write_registrations(path, records, error);
}

inline bool mark_instance_stale(std::string_view path, std::string_view instance_id,
                                std::string& error) {
  error.clear();
  detail::RegistryLock lock(path, error);
  if (!error.empty()) return false;
  std::vector<InstanceRegistration> records;
  if (!load_registrations(path, records, error)) return false;
  bool changed = false;
  for (InstanceRegistration& record : records) {
    if (record.instance_id != instance_id || record.stale) continue;
    record.stale = true;
    changed = true;
  }
  return !changed || write_registrations(path, records, error);
}

inline bool prune_stale_registrations(
    std::string_view path, const std::function<bool(const InstanceRegistration&)>& reachable,
    std::size_t& removed, std::string& error) {
  removed = 0;
  error.clear();
  detail::RegistryLock lock(path, error);
  if (!error.empty()) return false;
  std::vector<InstanceRegistration> records;
  if (!load_registrations(path, records, error)) return false;
  std::vector<InstanceRegistration> kept;
  for (const InstanceRegistration& record : records) {
    if (!reachable(record)) {
      ++removed;
      continue;
    }
    kept.push_back(record);
  }
  if (removed == 0) return true;
  return write_registrations(path, kept, error);
}

inline std::string sanitize_segment_part(std::string_view text) {
  std::string out;
  for (const char ch : text) {
    const bool ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                    (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' || ch == '.';
    out.push_back(ok ? ch : '_');
  }
  return out.empty() ? "unknown" : out.substr(0, 128);
}

inline std::string log_segment_name(std::string_view instance_id, std::string_view started_at) {
  return sanitize_segment_part(instance_id) + "-" + sanitize_segment_part(started_at) + ".jsonl";
}

inline std::string format_log_line(std::string_view timestamp, std::string_view instance_id,
                                   std::string_view backend, std::string_view level,
                                   std::string_view message, std::string_view traceparent) {
  return "{\"timestamp\":\"" + escape_json(redact_value(timestamp)) + "\",\"instance_id\":\"" +
         escape_json(redact_value(instance_id)) + "\",\"backend\":\"" + escape_json(redact_value(backend)) +
         "\",\"level\":\"" + escape_json(redact_value(level)) + "\",\"message\":\"" +
         escape_json(redact_value(message)) + "\",\"traceparent\":\"" +
         escape_json(redact_value(traceparent)) + "\"}";
}

inline bool append_log_segment(std::string_view logs_dir, std::string_view segment,
                               std::string_view line, std::string& error) {
  error.clear();
  if (!platform::fs_make_directories(logs_dir, error)) return false;
  const std::string path = platform::path_join(logs_dir, sanitize_segment_part(segment));
  std::string existing;
  if (platform::fs_exists(path) && !platform::fs_read_file(path, existing, error)) return false;
  if (!existing.empty() && existing.back() != '\n') existing.push_back('\n');
  existing += redact_value(line);
  existing.push_back('\n');
  return platform::fs_write_file(path, existing, error);
}

}  // namespace target
}  // namespace services
}  // namespace cli
}  // namespace gda
