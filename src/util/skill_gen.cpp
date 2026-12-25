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
  return ".agents/skills/" + name + "/" + relative_path;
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
