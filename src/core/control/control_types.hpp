#pragma once

#include <cctype>
#include <cstddef>
#include <cstdint>
#include <string>

#include "core/protocol/gcp_envelope.hpp"

namespace gda {
namespace control {

struct Artifact {
  std::string id;
  std::string payload;
  std::string digest;
  std::size_t bytes = 0;
};

inline std::string fnv1a_hex(const std::string &text) {
  std::uint64_t hash = 14695981039346656037ULL;
  const std::uint64_t prime = 1099511628211ULL;
  for (char c : text) {
    hash ^= static_cast<unsigned char>(c);
    hash *= prime;
  }
  static const char hex[] = "0123456789abcdef";
  std::string out;
  out.reserve(16);
  for (int shift = 60; shift >= 0; shift -= 4) {
    out.push_back(hex[(hash >> shift) & 0xFULL]);
  }
  return out;
}

inline Artifact make_artifact(const std::string &payload,
                              const std::string &id = std::string()) {
  Artifact artifact;
  artifact.payload = payload;
  artifact.digest = fnv1a_hex(payload);
  artifact.bytes = payload.size();
  artifact.id = id.empty() ? artifact.digest : id;
  return artifact;
}

inline std::int64_t param_int(const gcp::Params &params, const std::string &key,
                              std::int64_t fallback) {
  for (const gcp::Param &param : params) {
    if (param.key == key) {
      try {
        return static_cast<std::int64_t>(std::stoll(param.value));
      } catch (...) {
        return fallback;
      }
    }
  }
  return fallback;
}

inline bool is_sensitive_text_key(const std::string &key) {
  static const char *sensitive[] = {"token", "password", "passwd", "secret",
                                     "credential", "api_key", "apikey"};
  std::string lowered;
  lowered.reserve(key.size());
  for (char c : key) {
    lowered.push_back(
        static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
  }
  for (const char *needle : sensitive) {
    if (lowered.find(needle) != std::string::npos) {
      return true;
    }
  }
  return false;
}

inline bool is_text_key_char(unsigned char c) {
  return std::isalnum(c) || c == '_' || c == '-';
}

inline std::string sanitize_text(const std::string &text) {
  std::string out;
  out.reserve(text.size());
  std::size_t index = 0;
  while (index < text.size()) {
    const unsigned char current = static_cast<unsigned char>(text[index]);
    if (!std::isalpha(current) && current != '_') {
      out += text[index++];
      continue;
    }
    std::size_t key_end = index;
    while (key_end < text.size() &&
           is_text_key_char(static_cast<unsigned char>(text[key_end]))) {
      ++key_end;
    }
    const std::string key = text.substr(index, key_end - index);
    std::size_t cursor = key_end;
    while (cursor < text.size() &&
           (text[cursor] == ' ' || text[cursor] == '\t' || text[cursor] == '"' ||
            text[cursor] == '\'')) {
      ++cursor;
    }
    if (cursor < text.size() &&
        (text[cursor] == '=' || text[cursor] == ':') &&
        is_sensitive_text_key(key)) {
      out += key;
      while (key_end < cursor) {
        out += text[key_end++];
      }
      out += text[cursor];
      ++cursor;
      while (cursor < text.size() &&
             (text[cursor] == ' ' || text[cursor] == '\t' ||
              text[cursor] == '"' || text[cursor] == '\'')) {
        out += text[cursor++];
      }
      while (cursor < text.size() && text[cursor] != ' ' && text[cursor] != '\t' &&
             text[cursor] != '\n' && text[cursor] != '\r' && text[cursor] != '&' &&
             text[cursor] != ',' && text[cursor] != ';' && text[cursor] != '\\' &&
             text[cursor] != '"' && text[cursor] != '\'' && text[cursor] != '}') {
        ++cursor;
      }
      out += "[redacted]";
      index = cursor;
      continue;
    }
    out += key;
    index = key_end;
  }
  return out;
}

} // namespace control
} // namespace gda
