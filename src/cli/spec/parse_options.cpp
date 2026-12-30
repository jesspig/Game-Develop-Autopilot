#include "spec/parse_options.hpp"

#include "spec/global_flags.hpp"

namespace gda {
namespace cli {
namespace spec {
namespace {

bool is_space(char ch) {
  return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == '\v' || ch == '\f';
}

std::string trim(std::string_view text) {
  std::size_t begin = 0;
  std::size_t end = text.size();
  while (begin < end && is_space(text[begin])) ++begin;
  while (end > begin && is_space(text[end - 1])) --end;
  return std::string(text.substr(begin, end - begin));
}

}  // namespace

bool OptionsView::has(std::string_view name) const {
  for (const OptionValue& value : values_) if (value.name == name) return true;
  return false;
}

bool OptionsView::boolean(std::string_view name) const {
  for (const OptionValue& value : values_) if (value.name == name) return value.boolean;
  for (const OptionValue& value : keyed_) if (value.name == name) return value.boolean;
  return false;
}

bool OptionsView::text(std::string_view name, std::string& out) const {
  for (const OptionValue& value : values_) {
    if (value.name != name) continue;
    out = value.text;
    return true;
  }
  for (const OptionValue& value : keyed_) {
    if (value.name != name) continue;
    out = value.text;
    return true;
  }
  return false;
}

bool OptionsView::number(std::string_view name, double& out) const {
  for (const OptionValue& value : values_) {
    if (value.name != name) continue;
    out = value.number;
    return true;
  }
  return false;
}

std::vector<std::string> OptionsView::texts(std::string_view name) const {
  for (const OptionValue& value : values_) if (value.name == name) return value.texts;
  return {};
}

bool OptionsView::option_has(std::string_view key) const {
  for (const OptionValue& value : keyed_) if (value.name == key) return true;
  return false;
}

bool OptionsView::option_boolean(std::string_view key) const {
  for (const OptionValue& value : keyed_) if (value.name == key) return value.boolean;
  return false;
}

bool OptionsView::option_text(std::string_view key, std::string& out) const {
  for (const OptionValue& value : keyed_) {
    if (value.name != key) continue;
    out = value.text;
    return true;
  }
  return false;
}

void OptionsView::clear() { values_.clear(); keyed_.clear(); positionals_.clear(); }
void OptionsView::add_flag(const OptionValue& value) { values_.push_back(value); }
void OptionsView::add_keyed(std::string_view key, const OptionValue& value) {
  OptionValue stored = value;
  stored.name = std::string(key);
  for (OptionValue& existing : keyed_) {
    if (existing.name != key) continue;
    existing = stored;
    return;
  }
  keyed_.push_back(stored);
}
void OptionsView::add_positional(std::string value) { positionals_.push_back(std::move(value)); }
OptionValue* OptionsView::find_mutable_flag(std::string_view name) {
  for (OptionValue& value : values_) if (value.name == name) return &value;
  return nullptr;
}
OptionValue* OptionsView::find_mutable_key(std::string_view key) {
  for (OptionValue& value : keyed_) if (value.name == key) return &value;
  return nullptr;
}

bool parse_global_options(const std::vector<std::string>& argv, OptionsView& out, ParseFailure& failure) {
  out.clear();
  failure.clear();
  bool only_positionals = false;
  for (std::size_t i = 0; i < argv.size(); ++i) {
    const std::string& token = argv[i];
    if (token == "--") { only_positionals = true; continue; }
    if (only_positionals || token.empty() || token[0] != '-') { out.add_positional(token); continue; }
    const std::size_t eq = token.find('=');
    const std::string name = eq == std::string::npos ? token : token.substr(0, eq);
    FlagType type = FlagType::kString;
    if (!global_flag_type(name, type)) {
      failure.message = "unknown option " + name;
      failure.suggestion = "run gda --help";
      return false;
    }
    if (out.has(name)) { failure.message = "duplicate option " + name; return false; }
    if ((name == "--id" || name == "--project" || name == "--socket") &&
        (out.has("--id") || out.has("--project") || out.has("--socket"))) {
      failure.message = "choose one of --id, --project or --socket";
      return false;
    }
    if (type == FlagType::kBoolean) {
      OptionValue value;
      value.name = name;
      value.type = type;
      value.boolean = true;
      if (eq != std::string::npos) {
        const std::string raw = token.substr(eq + 1);
        std::string lowered = raw;
        for (char &ch : lowered) {
          if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
        }
        if (lowered == "false" || lowered == "0" || lowered == "no" ||
            lowered == "off") {
          value.boolean = false;
        } else if (lowered == "true" || lowered == "1" || lowered == "yes" || lowered == "on") {
          value.boolean = true;
        } else {
          failure.message =
              "option " + name + " requires a boolean value (true/false)";
          return false;
        }
      }
      out.add_flag(value);
      const std::string_view key = flag_option_key(name);
      if (!key.empty()) out.add_keyed(key, value);
      continue;
    }
    std::string text;
    if (eq != std::string::npos) text = token.substr(eq + 1);
    else if (i + 1 < argv.size() && argv[i + 1].rfind("-", 0) != 0) text = argv[++i];
    if (name != "--id" && name != "--project" && name != "--socket") text = trim(text);
    if (text.empty()) { failure.message = "option " + name + " requires a value"; return false; }
    if (name == "--format" && text != "json") { failure.message = "expected --format json"; return false; }
    if (name == "--fields") {
      bool has_key = false;
      for (char ch : text) {
        if (ch != ',' && !is_space(ch)) {
          has_key = true;
          break;
        }
      }
      if (!has_key) {
        failure.message = "option --fields requires a comma-separated key list";
        return false;
      }
    }
    OptionValue value;
    value.name = name;
    value.type = type;
    value.text = text;
    out.add_flag(value);
    const std::string_view key = flag_option_key(name);
    if (!key.empty()) out.add_keyed(key, value);
  }
  return true;
}

}  // namespace spec
}  // namespace cli
}  // namespace gda
