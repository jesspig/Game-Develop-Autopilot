#include "util/skill_gen.hpp"

#include <version.hpp>

namespace game_develop_autopilot::skill_gen {

namespace {

bool needs_yaml_quotes(const std::string &value) {
  if (value.empty()) {
    return true;
  }
  switch (value.front()) {
    case '-':
    case '?':
    case ':':
    case ',':
    case '[':
    case ']':
    case '{':
    case '}':
    case '#':
    case '&':
    case '*':
    case '!':
    case '|':
    case '>':
    case '\'':
    case '"':
    case '%':
    case '@':
    case '`':
    case ' ':
      return true;
    default:
      return value.find(": ") != std::string::npos;
  }
}

bool is_valid_skill_name(const std::string &name) {
  if (name.empty() || name.size() > 64)
    return false;
  auto is_lower_alnum = [](char c) {
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
  };
  if (!is_lower_alnum(name.front()))
    return false;
  bool prev_dash = false;
  for (const char c : name) {
    if (c == '-') {
      if (prev_dash)
        return false;
      prev_dash = true;
      continue;
    }
    if (!is_lower_alnum(c))
      return false;
    prev_dash = false;
  }
  return !prev_dash;
}

bool is_valid_skill_relative_path(const std::string &path) {
  if (path.empty() || path.front() == '/' || path.front() == '\\' ||
      path.find('\\') != std::string::npos ||
      path.find('\0') != std::string::npos)
    return false;
  size_t start = 0;
  while (start <= path.size()) {
    const size_t end = path.find('/', start);
    const std::string part = path.substr(
        start, end == std::string::npos ? std::string::npos : end - start);
    if (part.empty() || part == "." || part == "..")
      return false;
    if (end == std::string::npos)
      break;
    start = end + 1;
  }
  return true;
}

std::string yaml_double_quoted(const std::string &value) {
  std::string quoted = "\"";
  for (const char c : value) {
    if (c == '"' || c == '\\') {
      quoted.push_back('\\');
      quoted.push_back(c);
      continue;
    }
    if (c == '\n') { quoted += "\\n"; continue; }
    if (c == '\r') { quoted += "\\r"; continue; }
    if (c == '\t') { quoted += "\\t"; continue; }
    if (static_cast<unsigned char>(c) < 0x20) {
      static constexpr char kHex[] = "0123456789abcdef";
      quoted += "\\u00";
      quoted += kHex[(static_cast<unsigned char>(c) >> 4) & 0x0f];
      quoted += kHex[static_cast<unsigned char>(c) & 0x0f];
      continue;
    }
    quoted.push_back(c);
  }
  quoted.push_back('"');
  return quoted;
}

} // namespace

std::vector<SkillSpec> all_skills() {
  return make_embedded_skills();
}

std::string skill_file_path(const std::string &name,
                            const std::string &relative_path) {
  if (!is_valid_skill_name(name) || !is_valid_skill_relative_path(relative_path))
    return {};
  const std::string result = ".agents/skills/" + name + "/" + relative_path;
  if (result.rfind(".agents/skills/" + name + "/", 0) != 0)
    return {};
  return result;
}

std::string render_skill_md(const SkillSpec &spec) {
  std::string md = "---\n";
  md += "name: " + spec.name + "\n";
  md += "description: " +
        (needs_yaml_quotes(spec.description)
             ? yaml_double_quoted(spec.description)
             : spec.description) +
        "\n";
  md += "metadata:\n";
  md += "  author: game-develop-autopilot\n";
  md += "  version: \"" + std::string(GDA_VERSION) + "\"\n";
  md += "---\n\n";
  if (!spec.files.empty()) {
    md += spec.files.front().body;
  }
  return md;
}

} // namespace game_develop_autopilot::skill_gen
