#ifndef GDA_STRING_UTIL_HPP
#define GDA_STRING_UTIL_HPP

#include "util/json_value.hpp"

#include <cstdio>
#include <string>

namespace game_develop_autopilot {
namespace util {

inline std::string json_escape(const std::string &text) {
  const std::string valid = JsonValue::SanitizeUtf8(text);
  std::string out;
  out.reserve(valid.size() + 2);
  for (unsigned char c : valid) {
    switch (c) {
      case '"':
        out += "\\\"";
        break;
      case '\\':
        out += "\\\\";
        break;
      case '\b':
        out += "\\b";
        break;
      case '\f':
        out += "\\f";
        break;
      case '\n':
        out += "\\n";
        break;
      case '\r':
        out += "\\r";
        break;
      case '\t':
        out += "\\t";
        break;
      default:
        if (c < 0x20) {
          char buf[8];
          std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(c));
          out += buf;
        } else {
          out += static_cast<char>(c);
        }
        break;
    }
  }
  return out;
}

inline void append_json_escaped(std::string &out, const std::string &text) {
  out += json_escape(text);
}

} // namespace util
} // namespace game_develop_autopilot

#endif
