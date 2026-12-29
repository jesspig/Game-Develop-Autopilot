#include "app/test_command.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "app/commands/helpers.hpp"
#include "app/output.hpp"
#include "model/json_parse.hpp"
#include "model/json_value.hpp"
#include "platform/platform.hpp"
#include "platform/process.hpp"

namespace gda {
namespace cli {
namespace app {
namespace {

using model::JsonValue;

template <typename... Parts>
std::string paths(Parts... parts) {
  std::string result;
  bool first = true;
  for (const auto& part : {std::string(parts)...}) {
    if (first) { result = part; first = false; }
    else result = platform::path_join(result, part);
  }
  return result;
}

JsonValue num_int(std::int64_t value) { return JsonValue::integer(value); }

struct TestOptions {
  std::string subcommand;
  std::string project;
  std::string godot;
  std::string filter;
  std::string include;
  std::string exclude;
  std::string format;
  std::string out;
  std::string test_dir = "test";
  int shards = 1;
  int shard = -1;
  int parallel = 1;
  int seed = 1;
  int timeout_ms = 60000;
  bool explicit_timeout = false;
  bool confirm = false;
  bool apply_templates = false;
  bool help = false;
};

struct CaseSpec {
  std::string id;
  std::string suite;
  std::string name;
  std::string language;
  std::string target_language;
  std::string tags;
  std::string layer = "unit";
  std::string file;
  int timeout_ms = 5000;
  std::string command;
};

std::string trim(const std::string& text) {
  const auto begin = text.find_first_not_of(" \t\r\n");
  if (begin == std::string::npos) return {};
  const auto end = text.find_last_not_of(" \t\r\n");
  return text.substr(begin, end - begin + 1);
}

std::string sanitize_text(const std::string& text, const std::string& root);

std::vector<std::string> split(const std::string& text, char separator) {
  std::vector<std::string> parts;
  std::size_t start = 0;
  while (start <= text.size()) {
    const auto pos = text.find(separator, start);
    const auto len = pos == std::string::npos ? std::string::npos : pos - start;
    parts.push_back(text.substr(start, len));
    if (pos == std::string::npos) break;
    start = pos + 1;
  }
  return parts;
}

bool contains_token(const std::string& haystack, const std::string& needle) {
  if (needle.empty()) return true;
  std::set<std::string> wanted;
  for (const auto& part : split(needle, ',')) {
    const auto token = trim(part);
    if (!token.empty()) wanted.insert(token);
  }
  if (wanted.empty()) return true;
  for (const auto& part : split(haystack, ',')) {
    if (wanted.count(trim(part)) > 0) return true;
  }
  return false;
}

std::string json_string(const JsonValue& value, const std::string& key, const std::string& fallback = {}) {
  const auto* member = value.find(key);
  return member != nullptr && member->is_string() ? member->as_string() : fallback;
}

std::string escape_xml(const std::string& text) {
  std::string out;
  for (char c : text) {
    switch (c) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '"': out += "&quot;"; break;
      case '\'': out += "&apos;"; break;
      default: out.push_back(c);
    }
  }
  return out;
}

bool read_text(const std::string& path, std::string& out) {
  std::string error;
  return platform::fs_read_file(path, out, error);
}

bool write_text(const std::string& path, const std::string& content) {
  const auto parent = platform::path_parent(path);
  if (!parent.empty()) {
    std::string error;
    platform::fs_make_directories(parent, error);
  }
  std::string error;
  return platform::fs_write_file(path, content, error);
}

std::string project_root_for(const CommandContext& context, const TestOptions& options) {
  std::string project = options.project;
  if (project.empty() && context.options != nullptr) context.options->text("project", project);
  if (!project.empty()) return platform::path_absolute(project);
  const std::string candidates[] = {context.cwd, context.plugin_root};
  for (const auto& candidate : candidates) {
    if (!candidate.empty() && platform::fs_exists(paths(candidate, "project.godot"))) {
      return platform::path_absolute(candidate);
    }
  }
  return platform::path_absolute(context.cwd.empty() ? "." : context.cwd);
}

bool find_godot(const TestOptions& options, std::string& out) {
  if (!options.godot.empty()) {
    out = options.godot;
    return true;
  }
  std::string env_path;
  if (platform::env_get_non_empty("GDA_GODOT", env_path)) {
    out = env_path;
    return true;
  }
  std::string path_var;
  if (platform::env_get("PATH", path_var)) {
    const char separator = platform::path_separator() == '/' ? ':' : ';';
    const std::string names[] = {"godot.exe", "Godot.exe", "godot", "godot4"};
    for (const auto& dir : split(path_var, separator)) {
      for (const auto& name : names) {
        const auto candidate = paths(trim(dir), name);
        if (platform::fs_exists(candidate)) { out = candidate; return true; }
      }
    }
  }
  return false;
}

std::string template_root_for(const CommandContext& context) {
  std::string exe;
  if (platform::process_executable_path(exe)) {
    std::string dir = platform::path_parent(exe);
    for (int depth = 0; depth < 4 && !dir.empty(); ++depth) {
      const auto candidate = paths(dir, "testkit");
      if (platform::fs_exists(paths(candidate, "gd", "gda_runner.gd"))) return candidate;
      const auto parent = platform::path_parent(dir);
      if (parent == dir) break;
      dir = parent;
    }
  }
  const std::string candidates[] = {
      paths(context.cwd, "tools", "testkit"),
      paths(context.plugin_root, "tools", "testkit")};
  for (const auto& candidate : candidates) {
    if (platform::fs_exists(paths(candidate, "gd", "gda_runner.gd"))) return candidate;
  }
  return {};
}

void collect_files(const std::string& directory, std::vector<std::string>& files, int depth = 0) {
  constexpr int kMaxCollectDepth = 24;
  if (depth > kMaxCollectDepth) return;
  std::vector<std::string> entries;
  std::string error;
  if (!platform::fs_list_directory(directory, entries, error)) return;
  for (const auto& entry : entries) {
    if (entry == "." || entry == "..") continue;
    const auto full = paths(directory, entry);
    if (platform::fs_is_directory(full)) collect_files(full, files, depth + 1);
    else files.push_back(full);
  }
}

std::string relative_posix(const std::string& root, const std::string& full) {
  std::string rel = full;
  if (rel.rfind(root, 0) == 0) rel = rel.substr(root.size());
  while (!rel.empty() && (rel[0] == '/' || rel[0] == '\\')) rel.erase(rel.begin());
  for (auto& c : rel) if (c == '\\') c = '/';
  return "res://" + rel;
}

std::string metadata_from_line(const std::string& line, const std::string& key, const std::string& fallback) {
  std::size_t equals = std::string::npos;
  for (std::size_t i = 0; i + key.size() <= line.size(); ++i) {
    if (i > 0 && (std::isalnum(static_cast<unsigned char>(line[i - 1])) ||
                  line[i - 1] == '_')) continue;
    const std::size_t after = i + key.size();
    if (after < line.size() &&
        (std::isalnum(static_cast<unsigned char>(line[after])) ||
         line[after] == '_')) continue;
    bool matched = true;
    for (std::size_t k = 0; k < key.size(); ++k) {
      char c = line[i + k];
      if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
      if (c != key[k]) { matched = false; break; }
    }
    if (!matched) continue;
    std::size_t j = i + key.size();
    while (j < line.size() && (line[j] == ' ' || line[j] == '\t')) ++j;
    if (j < line.size() && line[j] == '=') { equals = j; break; }
  }
  if (equals == std::string::npos) return fallback;
  auto rest = trim(line.substr(equals + 1));
  if (rest.rfind("new[]", 0) != 0) {
    bool in_quote = false;
    std::size_t end = rest.size();
    for (std::size_t i = 0; i < rest.size(); ++i) {
      if (rest[i] == '"') { in_quote = !in_quote; continue; }
      if (in_quote) continue;
      if (std::strchr(",); \t*/", rest[i]) != nullptr) { end = i; break; }
    }
    rest = trim(rest.substr(0, end));
    if (rest.size() >= 2 && rest.front() == '"' && rest.back() == '"')
      rest = rest.substr(1, rest.size() - 2);
  }
  if (rest.rfind("new[]", 0) == 0) {
    const auto brace = rest.find('{');
    if (brace != std::string::npos) {
      std::string collected;
      std::size_t pos = brace + 1;
      while (pos < rest.size()) {
        const auto quote = rest.find('"', pos);
        if (quote == std::string::npos) break;
        const auto close = rest.find('"', quote + 1);
        if (close == std::string::npos) break;
        if (!collected.empty()) collected.push_back(',');
        collected += rest.substr(quote + 1, close - quote - 1);
        pos = close + 1;
      }
      return collected;
    }
  }
  if (rest.size() >= 2 && rest.front() == '"' && rest.back() == '"') rest = rest.substr(1, rest.size() - 2);
  return rest;
}

std::vector<CaseSpec> discover_cases(const std::string& root, const std::string& test_dir = "test") {
  std::vector<std::string> files;
  collect_files(paths(root, test_dir), files);
  std::sort(files.begin(), files.end());
  std::vector<CaseSpec> result;
  for (const auto& full : files) {
    const auto ext = platform::path_extension(full);
    const auto res_path = relative_posix(root, full);
    const auto filename = platform::path_filename(full);
    const auto stem = ext.empty() ? filename : filename.substr(0, filename.size() - ext.size());
    std::string content;
    if (!read_text(full, content)) continue;
    std::istringstream stream(content);
    std::string line;
    std::string suite_tags;
    std::string suite_layer = "unit";
  std::string current_layer;
  std::string current_tags;
  std::string suite_target;
  std::string current_target;
    int current_timeout = 5000;
    bool pending_cs_test = false;
    const bool is_cs = ext == ".cs";
    const bool is_gd = ext == ".gd";
    if (!is_cs && !is_gd) continue;
    while (std::getline(stream, line)) {
      const auto trimmed = trim(line);
      if (is_gd && trimmed.rfind("# gda:", 0) == 0) {
        suite_tags = metadata_from_line(trimmed, "tags", suite_tags);
        suite_layer = metadata_from_line(trimmed, "layer", suite_layer);
        suite_target = metadata_from_line(trimmed, "target", suite_target);
        continue;
      }
      if (is_cs && trimmed.rfind("[GdaTest", 0) == 0) {
        current_tags = metadata_from_line(trimmed, "tags", "");
        current_layer = metadata_from_line(trimmed, "layer", "");
        current_target = metadata_from_line(trimmed, "target", "");
        current_target = metadata_from_line(trimmed, "target", "");
        current_timeout = std::atoi(metadata_from_line(trimmed, "timeout_ms", "5000").c_str());
        pending_cs_test = true;
        continue;
      }
      std::string method;
      if (is_gd && trimmed.rfind("func test_", 0) == 0) {
        const auto start = std::string("func test_").size();
        const auto paren = trimmed.find('(', start);
        if (paren != std::string::npos) method = "test_" + trimmed.substr(start, paren - start);
      } else if (is_cs && pending_cs_test && trimmed.find("void ") != std::string::npos) {
        const auto void_pos = trimmed.find("void ");
        if (void_pos != std::string::npos) {
          const auto start = void_pos + 5;
          const auto paren = trimmed.find('(', start);
          if (paren != std::string::npos) method = trim(trimmed.substr(start, paren - start));
        }
      }
      if (method.empty()) continue;
      CaseSpec spec;
      spec.suite = stem;
      spec.name = method;
      spec.id = stem + "." + method;
      spec.language = is_cs ? "csharp" : "gdscript";
      spec.target_language = !current_target.empty() ? current_target : (!suite_target.empty() ? suite_target : (is_cs ? "csharp" : "gdscript"));
      spec.tags = current_tags.empty() ? suite_tags : current_tags;
      spec.layer = current_layer.empty() ? suite_layer : current_layer;
      spec.timeout_ms = current_timeout > 0 ? current_timeout : 5000;
      spec.file = res_path;
      spec.command = "gda test run --filter " + spec.id;
      result.push_back(spec);
      current_layer.clear();
      current_tags.clear();
      current_target.clear();
      current_timeout = 5000;
      pending_cs_test = false;
    }
  }
  return result;
}

JsonValue manifest_json(const std::vector<CaseSpec>& cases, int seed, const std::string& project) {
  JsonValue doc = JsonValue::object();
  doc.set("schema_version", num_int(1));
  doc.set("language", JsonValue::string("mixed"));
  doc.set("project", JsonValue::string(project));
  doc.set("seed", num_int(seed));
  JsonValue list = JsonValue::array();
  for (const auto& item : cases) {
    JsonValue entry = JsonValue::object();
    entry.set("id", JsonValue::string(item.id));
    entry.set("suite", JsonValue::string(item.suite));
    entry.set("case", JsonValue::string(item.name));
    entry.set("language", JsonValue::string(item.language));
    entry.set("target_language", JsonValue::string(item.target_language));
    entry.set("tags", JsonValue::string(item.tags));
    entry.set("layer", JsonValue::string(item.layer));
    entry.set("file", JsonValue::string(item.file));
    entry.set("timeout_ms", num_int(item.timeout_ms));
    entry.set("command", JsonValue::string(item.command));
    list.push(std::move(entry));
  }
  doc.set("tests", std::move(list));
  return doc;
}

std::vector<CaseSpec> filter_cases(const std::vector<CaseSpec>& source, const TestOptions& options) {
  std::vector<CaseSpec> cases;
  for (const auto& item : source) {
    if (!options.filter.empty() && item.id != options.filter && item.name != options.filter) continue;
    if (!options.include.empty() && !contains_token(item.tags, options.include) &&
        item.layer != options.include && item.language != options.include) continue;
    if (!options.exclude.empty() && (contains_token(item.tags, options.exclude) ||
        item.layer == options.exclude)) continue;
    cases.push_back(item);
  }
  std::sort(cases.begin(), cases.end(), [](const CaseSpec& a, const CaseSpec& b) { return a.id < b.id; });
  if (options.seed != 1) {
    std::uint64_t state = static_cast<std::uint64_t>(options.seed);
    for (std::size_t i = cases.size(); i > 1; --i) {
      state = state * 6364136223846793005ULL + 1442695040888963407ULL;
      const std::size_t j = static_cast<std::size_t>((state >> 33) % i);
      std::swap(cases[i - 1], cases[j]);
    }
  }
  return cases;
}

int usage_error_for_test(const CommandContext& context, const std::string& message) {
  return report_failure(context, "test", message, "run gda test --help", 3, false, true);
}

int run_init(const CommandContext& context, const TestOptions& options);

struct PresetInfo {
  std::string name;
  int mode = 0;
  std::string exclude;
  bool compliant = false;
};

std::vector<PresetInfo> parse_export_presets(const std::string& content) {
  std::vector<PresetInfo> presets;
  std::istringstream stream(content);
  std::string line;
  PresetInfo current;
  bool has_name = false;
  auto flush = [&]() {
    if (!has_name) return;
    current.compliant = current.exclude.find("res://test/") != std::string::npos &&
                        current.exclude.find("addons/game-develop-autopilot/testkit/") != std::string::npos;
    presets.push_back(current);
    current = PresetInfo();
    has_name = false;
  };
  while (std::getline(stream, line)) {
    const auto trimmed = trim(line);
    if (trimmed.rfind("[preset.", 0) == 0 && trimmed.find(".options]") == std::string::npos) {
      flush();
      continue;
    }
    if (trimmed.rfind("name=", 0) == 0) {
      current.name = trim(trimmed.substr(5));
      if (current.name.size() >= 2 && current.name.front() == '"' && current.name.back() == '"')
        current.name = current.name.substr(1, current.name.size() - 2);
      has_name = !current.name.empty();
    } else if (trimmed.rfind("script_export_mode=", 0) == 0) {
      current.mode = std::atoi(trim(trimmed.substr(19)).c_str());
    } else if (trimmed.rfind("exclude_filter=", 0) == 0) {
      std::string value = trim(trimmed.substr(15));
      if (value.size() >= 2 && value.front() == '"' && value.back() == '"')
        value = value.substr(1, value.size() - 2);
      current.exclude = value;
    }
  }
  flush();
  return presets;
}

int run_godot_once(const std::string& godot, const std::string& root,
                   const std::vector<std::string>& arguments,
                   const std::vector<std::pair<std::string, std::string>>& environment,
                   const std::string& log_path, int timeout_ms) {
  platform::ProcessLaunch launch;
  launch.executable = godot;
  launch.arguments = {"--headless", "--path", root};
  for (const auto& arg : arguments) launch.arguments.push_back(arg);
  launch.working_directory = root;
  launch.log_path = log_path;
  launch.environment = environment;
  const auto start = platform::process_launch(launch);
  if (!start.started) return -1;
  int code = -1;
  if (!platform::process_wait_for(start.pid, timeout_ms, code)) {
    platform::process_terminate(start.pid, false);
    platform::process_reap(start.pid);
    return -2;
  }
  return code;
}

bool enumerate_export_packs(const TestOptions& options,
                            const std::string& root, const std::vector<PresetInfo>& presets,
                            JsonValue& out_arr) {
  std::string godot;
  if (!find_godot(options, godot)) return false;
  const std::string token = "export_check_" + std::to_string(platform::process_current_pid());
  const auto tmp = paths(root, ".gda", "run", token);
  std::string cleanup_error;
  platform::fs_remove_tree(tmp, cleanup_error);
  const std::string inspector_gd =
      "extends Node\n"
      "func _ready() -> void:\n"
      "    var target: String = OS.get_environment(\"GDA_PCK_PATH\")\n"
      "    var out_path: String = OS.get_environment(\"GDA_PCK_PATHS_OUT\")\n"
      "    var ok: bool = ProjectSettings.load_resource_pack(target)\n"
      "    var lines: Array[String] = [\"LOAD_PACK=\" + str(ok)]\n"
      "    _walk(\"res://\", lines)\n"
      "    var f = FileAccess.open(out_path, FileAccess.WRITE)\n"
      "    if f != null:\n"
      "        f.store_string(\"\\n\".join(lines) + \"\\n\")\n"
      "        f.close()\n"
      "    get_tree().quit(0)\n"
      "func _walk(dir: String, lines: Array[String]) -> void:\n"
      "    var da = DirAccess.open(dir)\n"
      "    if da == null:\n"
      "        return\n"
      "    for item in da.get_files():\n"
      "        lines.append(\"PCK_FILE=\" + dir.path_join(item))\n"
      "    for sub in da.get_directories():\n"
      "        if sub != \".godot\":\n"
      "            _walk(dir.path_join(sub), lines)\n";
  const std::string inspector_tscn =
      "[gd_scene load_steps=2 format=3]\n\n"
      "[ext_resource type=\"Script\" path=\"res://pck_inspect.gd\" id=\"1_i\"]\n\n"
      "[node name=\"PckInspect\" type=\"Node\"]\nscript = ExtResource(\"1_i\")\n";
  bool all_ok = true;
  std::string dir_error;
  for (const auto& preset : presets) {
    std::string safe_name;
    if (!export_preset_path_token(preset.name, safe_name)) {
      all_ok = false;
      continue;
    }
    const auto pck_path = paths(root, ".gda", "run", token + "_" + safe_name + ".pck");
    std::string remove_error;
    platform::fs_remove_file(pck_path, remove_error);
    const int export_code = run_godot_once(godot, root,
        {"--export-pack", preset.name, pck_path}, {}, "", 30000);
    if (!platform::fs_make_directories(tmp, dir_error)) {
      platform::fs_remove_file(pck_path, remove_error);
      all_ok = false;
      continue;
    }
    write_text(paths(tmp, "project.godot"),
               "config_version=5\n\n[application]\n\nconfig/name=\"PckInspector\"\n");
    if (!write_text(paths(tmp, "pck_inspect.gd"), inspector_gd) ||
        !write_text(paths(tmp, "pck_inspect.tscn"), inspector_tscn)) {
      platform::fs_remove_file(pck_path, remove_error);
      all_ok = false;
      continue;
    }
    const auto out_path = paths(tmp, "export_" + safe_name + ".paths");
    int inspect_code = -1;
    std::string paths_text;
    if (export_code == 0) {
      inspect_code = run_godot_once(godot, tmp,
          {"--scene", "res://pck_inspect.tscn"},
          {{"GDA_PCK_PATH", pck_path}, {"GDA_PCK_PATHS_OUT", out_path}}, "", 30000);
      read_text(out_path, paths_text);
    }
    std::string line;
    std::istringstream stream(paths_text);
    JsonValue residuals = JsonValue::array();
    int residual_count = 0;
    bool load_pack = false;
    while (std::getline(stream, line)) {
      if (line.rfind("LOAD_PACK=", 0) == 0) load_pack = line.substr(10) == "true";
      if (line.rfind("PCK_FILE=", 0) != 0) continue;
      const auto file = line.substr(9);
      const bool is_test_residue =
          file.find("res://test/") == 0 ||
          file.find("res://addons/game-develop-autopilot/testkit/") == 0 ||
          file.find("res://.gda/") == 0;
      if (is_test_residue) {
        ++residual_count;
        residuals.push(JsonValue::string(file));
      }
    }
    platform::fs_remove_file(pck_path, remove_error);
    const bool ok = export_code == 0 && inspect_code == 0 && residual_count == 0 && load_pack;
    if (!ok) all_ok = false;
    JsonValue entry = JsonValue::object();
    entry.set("preset", JsonValue::string(preset.name));
    entry.set("script_export_mode", num_int(preset.mode));
    entry.set("export_exit", num_int(export_code));
    entry.set("inspect_exit", num_int(inspect_code));
    entry.set("residual_count", num_int(residual_count));
    entry.set("residuals", residuals);
    out_arr.push(std::move(entry));
  }
  std::string final_remove_error;
  platform::fs_remove_tree(tmp, final_remove_error);
  return all_ok;
}

int run_export_check(const CommandContext& context, const TestOptions& options, const std::string& root) {
  if (options.apply_templates && !options.confirm) {
    return report_failure(context, "test.export-check", "writing export templates requires --confirm",
                          "rerun with --confirm to write guidance into .gda/testkit", 4, false, true);
  }
  const auto preset_path = paths(root, "export_presets.cfg");
  std::string content;
  if (!read_text(preset_path, content)) {
    return report_failure(context, "test.export-check", "export_presets.cfg not found",
                          "run gda test init", 3, false, true);
  }
  const auto presets = parse_export_presets(content);
  bool compliant = true;
  JsonValue data = JsonValue::object();
  data.set("presets", num_int(static_cast<std::int64_t>(presets.size())));
  JsonValue preset_list = JsonValue::array();
  for (const auto& entry : presets) {
    if (!entry.compliant) compliant = false;
    preset_list.push(JsonValue::string(entry.name + " (mode=" + std::to_string(entry.mode) +
                                       ", excludes=" + (entry.compliant ? "complete" : "incomplete") + ")"));
  }
  data.set("preset_details", std::move(preset_list));
  data.set("compliant", JsonValue::boolean(compliant));
  data.set("policy", JsonValue::string("read-only by default; --confirm enables template guidance and PCK enumeration"));
  if (options.confirm) {
    const std::string guidance =
        "exclude_filter=\"res://test/*,res://addons/game-develop-autopilot/testkit/*\"\n"
        "script_export_mode=0 # or 1/2 (Binary tokens); exclude_filter blocks .gdc before compilation\n";
    const bool written = write_text(paths(root, ".gda", "testkit", "export_template.txt"), guidance);
    data.set("template_written", JsonValue::boolean(written));
    if (!written) compliant = false;
    JsonValue enumeration = JsonValue::array();
    const bool pck_ok = enumerate_export_packs(options, root, presets, enumeration);
    data.set("pck_enumeration", enumeration);
    data.set("pck_enumeration_ok", JsonValue::boolean(pck_ok));
    if (!pck_ok) compliant = false;
  } else {
    data.set("template_written", JsonValue::boolean(false));
  }
  write_payload(context, std::move(data), "test.export-check", true);
  return compliant ? 0 : 1;
}


bool copy_tree(const std::string& from, const std::string& to, std::vector<std::string>& installed) {
  std::vector<std::string> entries;
  std::string error;
  if (!platform::fs_list_directory(from, entries, error)) return false;
  for (const auto& entry : entries) {
    if (entry == "." || entry == "..") continue;
    const auto src = paths(from, entry);
    const auto dst = paths(to, entry);
    if (platform::fs_is_directory(src)) {
      if (!copy_tree(src, dst, installed)) return false;
    } else {
      std::string content;
      if (!read_text(src, content)) return false;
      if (!write_text(dst, content)) return false;
      installed.push_back(platform::path_filename(dst));
    }
  }
  return true;
}

int run_init(const CommandContext& context, const TestOptions& options) {
  const auto root = project_root_for(context, options);
  const auto templates = template_root_for(context);
  if (templates.empty()) {
    return report_failure(context, "test.init", "testkit templates missing from installation",
                          "reinstall GDA with testkit templates", 2, false, true);
  }
  const auto target = paths(root, "addons", "game-develop-autopilot", "testkit");
  const auto gd_src = paths(templates, "gd");
  const auto cs_src = paths(templates, "cs");
  std::vector<std::string> installed;
  if (!copy_tree(gd_src, target, installed) || !copy_tree(cs_src, target, installed)) {
    return report_failure(context, "test.init", "cannot install testkit runtime templates", "", 2, false, true);
  }
  const auto config = paths(root, ".gda", "testkit", "config.json");
  const std::string config_text = "{\"schema_version\":1,\"runtime\":\"addons/game-develop-autopilot/testkit\",\"tests\":\"res://test\"}\n";
  if (!write_text(config, config_text)) {
    return report_failure(context, "test.init", "cannot write .gda/testkit/config.json", "", 2, false, true);
  }
  std::string error;
  const auto test_dir = paths(root, "test");
  platform::fs_make_directories(test_dir, error);
  const auto sample = paths(test_dir, "sample_smoke_test.gd");
  if (!platform::fs_exists(sample)) {
    const std::string sample_text =
        "extends \"res://addons/game-develop-autopilot/testkit/gda_test_case.gd\"\n"
        "# gda: tags=smoke layer=unit\n"
        "func test_sample_pass() -> void:\n"
        "    assertions.eq(1 + 1, 2, \"smoke addition\")\n";
    write_text(sample, sample_text);
  }
  JsonValue data = JsonValue::object();
  data.set("project", JsonValue::string(root));
  data.set("runtime", JsonValue::string("addons/game-develop-autopilot/testkit"));
  data.set("tests", JsonValue::string("res://test"));
  JsonValue files = JsonValue::array();
  for (const auto& name : installed) files.push(JsonValue::string(name));
  data.set("installed", std::move(files));
  data.set("modified_user_configs", JsonValue::array());
  write_payload(context, std::move(data), "test.init", true);
  return 0;
}

int run_discover(const CommandContext& context, const TestOptions& options) {
  const auto root = project_root_for(context, options);
  if (!platform::fs_exists(paths(root, "project.godot"))) {
    return report_failure(context, "test.discover", "Godot project.godot not found: " + root,
                          "pass --project <godot project>", 3, false, true);
  }
  const auto cases = filter_cases(discover_cases(root, options.test_dir), options);
  const auto manifest = manifest_json(cases, options.seed, root);
  const auto manifest_path = paths(root, ".gda", "testkit", "manifest.json");
  if (!write_text(manifest_path, manifest.dump_pretty() + "\n"))
    return report_failure(context, "test.discover", "cannot write manifest", "", 2, false, true);
  write_payload(context, manifest, "test.discover", true);
  return 0;
}

int run_inventory_check(const CommandContext& context, const TestOptions& options) {
  const auto root = project_root_for(context, options);
  const auto cases = discover_cases(root, options.test_dir);
  std::string baseline_text;
  JsonValue baseline = JsonValue::object();
  const auto baseline_path = paths(root, ".gda", "testkit", "inventory_baseline.json");
  if (read_text(baseline_path, baseline_text)) {
    std::string parse_error;
    if (!model::parse_json(baseline_text, baseline, parse_error) || !baseline.is_object()) {
      return report_failure(context, "test.inventory-check", "invalid inventory baseline JSON", "", 3, false, true);
    }
  }
  JsonValue violations = JsonValue::array();
  std::set<std::string> ids;
  std::map<std::string, int> by_layer;
  for (const auto& item : cases) {
    if (!ids.insert(item.id).second)
      violations.push(JsonValue::string(sanitize_text("duplicate_id: " + item.id, root)));
    if (item.command.empty())
      violations.push(JsonValue::string(sanitize_text("missing_command: " + item.id, root)));
    if (item.tags.empty() || item.layer.empty())
      violations.push(JsonValue::string(sanitize_text("missing_tags_or_layer: " + item.id, root)));
    ++by_layer[item.layer];
  }
  const auto* min_cases = baseline.find("min_cases");
  const int lower_bound = min_cases != nullptr && min_cases->is_number()
      ? static_cast<int>(min_cases->as_number()) : 1;
  if (static_cast<int>(cases.size()) < lower_bound) {
    violations.push(JsonValue::string("below_lower_bound: expected >= " + std::to_string(lower_bound) +
                                      ", found " + std::to_string(cases.size())));
  }
  const auto* layer_min = baseline.find("layer_min_cases");
  if (layer_min != nullptr && layer_min->is_object()) {
    for (const auto& member : layer_min->members()) {
      if (!member.second.is_number()) {
        violations.push(JsonValue::string("invalid_layer_min_cases: " + member.first + " must be a number"));
        continue;
      }
      const int actual = by_layer[member.first];
      const int expected = static_cast<int>(member.second.as_number());
      if (actual < expected) {
        violations.push(JsonValue::string("layer_below_lower_bound: " + member.first + " expected >= " +
                                          std::to_string(expected) + ", found " + std::to_string(actual)));
      }
    }
  }
  const auto* required = baseline.find("required_ids");
  if (required != nullptr && required->is_array()) {
    for (const auto& item : required->items()) {
      if (item.is_string() && ids.find(item.as_string()) == ids.end())
        violations.push(JsonValue::string("missing_required_case: " + item.as_string()));
    }
  }
  JsonValue data = JsonValue::object();
  data.set("total", num_int(static_cast<std::int64_t>(cases.size())));
  JsonValue layer_obj = JsonValue::object();
  for (const auto& entry : by_layer) layer_obj.set(entry.first, num_int(entry.second));
  data.set("by_layer", std::move(layer_obj));
  data.set("violations", violations);
  const bool ok = !violations.is_array() || violations.items().empty();
  write_payload(context, std::move(data), "test.inventory-check", true);
  return ok ? 0 : 1;
}

JsonValue parse_json_line(const std::string& text) {
  JsonValue value = JsonValue::object();
  std::string error;
  if (!model::parse_json(text, value, error)) return JsonValue::object();
  return value;
}

std::string junit_report(const std::vector<JsonValue>& results, const JsonValue& summary) {
  std::string out = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<testsuites";
  const auto* total = summary.find("total");
  const auto* failed = summary.find("failed");
  const auto* error = summary.find("error");
  if (total != nullptr) out += " tests=\"" + std::to_string(static_cast<std::int64_t>(total->as_number())) + "\"";
  if (failed != nullptr) out += " failures=\"" + std::to_string(static_cast<std::int64_t>(failed->as_number())) + "\"";
  if (error != nullptr) out += " errors=\"" + std::to_string(static_cast<std::int64_t>(error->as_number())) + "\"";
  out += ">\n";
  std::map<std::string, std::vector<const JsonValue*>> suites;
  for (const auto& item : results) suites[json_string(item, "suite", "default")].push_back(&item);
  for (const auto& group : suites) {
    out += "  <testsuite name=\"" + escape_xml(group.first) + "\" tests=\"" +
           std::to_string(group.second.size()) + "\">\n";
    for (const auto* item : group.second) {
      const auto status = json_string(*item, "status", "error");
      out += "    <testcase name=\"" + escape_xml(json_string(*item, "case", json_string(*item, "id"))) + "\"";
      if (status == "skipped") {
        out += "><skipped message=\"" + escape_xml(json_string(*item, "reason")) + "\"/></testcase>\n";
      } else if (status == "failed" || status == "error") {
        out += "><" + (status == "failed" ? std::string("failure") : std::string("error")) +
               " message=\"" + escape_xml(json_string(*item, "reason")) + "\">" +
               escape_xml(json_string(*item, "stack")) + "</" +
               (status == "failed" ? std::string("failure") : std::string("error")) +
               "></testcase>\n";
      } else {
        out += "/>\n";
      }
    }
    out += "  </testsuite>\n";
  }
  out += "</testsuites>\n";
  return out;
}

struct ShardOutcome {
  int shard_index = 0;
  bool started = false;
  int exit_code = -1;
  bool timed_out = false;
  bool crashed = false;
  bool interrupted = false;
  std::string engine_error;
  std::vector<JsonValue> results;
};

std::string sanitize_text(const std::string& text, const std::string& root) {
  std::string out = text;
  auto replace_all = [&](const std::string& needle, const std::string& replacement) {
    if (needle.empty()) return;
    std::size_t pos = 0;
    while ((pos = out.find(needle, pos)) != std::string::npos) {
      out.replace(pos, needle.size(), replacement);
      pos += replacement.size();
    }
  };
  replace_all(root, "<PROJECT>");
  std::size_t pos = 0;
  while (pos < out.size()) {
    const bool drive = pos + 2 < out.size() &&
                       ((out[pos] >= 'A' && out[pos] <= 'Z') || (out[pos] >= 'a' && out[pos] <= 'z')) &&
                       out[pos + 1] == ':' && (out[pos + 2] == '/' || out[pos + 2] == '\\');
    if (!drive) { ++pos; continue; }
    const auto end = out.find_first_of(" \t\r\n\"',;", pos);
    const auto len = (end == std::string::npos ? out.size() : end) - pos;
    out.replace(pos, len, "<PATH>");
    pos += 6;
  }
  return out;
}

ShardOutcome run_shard(const TestOptions& options,
                       const std::string& root, const std::string& godot,
                       const std::vector<CaseSpec>& cases, int index,
                       const std::string& run_dir, int shard_timeout_ms) {
  ShardOutcome outcome;
  outcome.shard_index = index;
  const auto dir = paths(run_dir, "shard_" + std::to_string(index));
  std::string error;
  platform::fs_make_directories(dir, error);
  const auto manifest_path = paths(dir, "manifest.json");
  const auto gd_cases_path = paths(dir, "gd_cases.txt");
  const auto cs_cases_path = paths(dir, "cs_cases.txt");
  const auto result_path = paths(dir, "result.json");
  const auto cs_result_path = paths(dir, "cs_result.jsonl");
  write_text(manifest_path, manifest_json(cases, options.seed, root).dump_compact());
  std::string gd_lines;
  std::string cs_lines;
  for (const auto& item : cases) {
    const auto res = item.file.substr(item.file.find("res://") == 0 ? 6 : 0);
    const auto line = res + "|" + item.name + "|" + item.id + "\n";
    if (item.language == "csharp") cs_lines += line;
    else gd_lines += line;
  }
  write_text(gd_cases_path, gd_lines);
  write_text(cs_cases_path, cs_lines);
  platform::ProcessLaunch launch;
  launch.executable = godot;
  launch.arguments.push_back("--headless");
  launch.arguments.push_back("--path");
  launch.arguments.push_back(root);
  launch.arguments.push_back("--scene");
  launch.arguments.push_back("res://addons/game-develop-autopilot/testkit/runner.tscn");
  launch.working_directory = root;
  launch.log_path = paths(root, ".gda", "logs",
                                        "testkit_shard_" + std::to_string(index) + ".log");
  launch.environment.push_back({"GDA_TESTKIT_MANIFEST", manifest_path});
  launch.environment.push_back({"GDA_TESTKIT_RESULT", result_path});
  launch.environment.push_back({"GDA_TESTKIT_GD_CASES", gd_cases_path});
  launch.environment.push_back({"GDA_TESTKIT_CS_CASES", cs_cases_path});
  launch.environment.push_back({"GDA_TESTKIT_CS_RESULT", cs_result_path});
  launch.environment.push_back({"GDA_TESTKIT_SHARD", std::to_string(index)});
  launch.environment.push_back({"GDA_TESTKIT_SEED", std::to_string(options.seed)});
  const auto start = platform::process_launch(launch);
  if (!start.started) {
    outcome.engine_error = start.error.empty() ? "godot launch failed" : start.error;
    return outcome;
  }
  outcome.started = true;
  int code = -1;
  const int timeout = std::max(shard_timeout_ms, 1000);
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout);
  while (true) {
    const auto now = std::chrono::steady_clock::now();
    if (now >= deadline) {
      outcome.timed_out = true;
      platform::process_terminate(start.pid, false);
      platform::process_reap(start.pid);
      break;
    }
    if (platform::interrupted()) {
      outcome.interrupted = true;
      platform::process_terminate(start.pid, false);
      platform::process_reap(start.pid);
      break;
    }
    const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count();
    const int slice = static_cast<int>(std::min<std::int64_t>(100, remaining));
    if (platform::process_wait_for(start.pid, slice, code)) {
      outcome.exit_code = code;
      outcome.crashed = code != 0;
      break;
    }
  }
  std::string text;
  if (read_text(result_path, text)) {
    const auto doc = parse_json_line(text);
    const auto* results = doc.find("results");
    if (results != nullptr && results->is_array()) {
      for (const auto& item : results->items()) if (item.is_object()) outcome.results.push_back(item);
    }
  }
  return outcome;
}

int run_tests_impl(const CommandContext& context, const TestOptions& options, bool emit_stdout) {
  const auto root = project_root_for(context, options);
  if (platform::fs_exists(paths(root, ".gda", "run", "export.lock"))) {
    return report_failure(context, "test.run", "export in progress: test shards are refused",
                          "wait for export to finish", 2, false, true);
  }
  if (!platform::fs_exists(paths(root, "project.godot"))) {
    return report_failure(context, "test.run", "Godot project.godot not found: " + root,
                          "pass --project <godot project>", 3, false, true);
  }
  if (!platform::fs_exists(paths(root, "addons", "game-develop-autopilot", "testkit", "runner.tscn"))) {
    return report_failure(context, "test.run", "testkit runtime not installed",
                          "run gda test init", 3, false, true);
  }
  std::string godot;
  if (!find_godot(options, godot)) {
    return report_failure(context, "test.run", "Godot executable not found",
                          "pass --godot <path> or set GDA_GODOT", 2, false, true);
  }
  const auto cases = filter_cases(discover_cases(root, options.test_dir), options);
  const auto started_at = std::chrono::steady_clock::now();
  const auto total_shards = std::max(1, options.shards > 1 ? options.shards : options.parallel);
  if (options.shard >= total_shards)
    return report_failure(context, "test.run", "--shard out of range",
                          "use --shard 0.." + std::to_string(total_shards - 1), 3, false, true);
  const int concurrency = std::max(1, options.parallel);
  const auto run_id = std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
  const auto run_dir = paths(root, ".gda", "testkit", "run", run_id);
  std::string log_error;
  platform::fs_make_directories(paths(root, ".gda", "logs"), log_error);
  std::map<std::string, CaseSpec> by_id;
  for (const auto& item : cases) by_id[item.id] = item;
  std::vector<std::vector<CaseSpec>> buckets(total_shards);
  std::map<std::string, int> file_bucket;
  for (const auto& item : cases) {
    const auto found = file_bucket.find(item.file);
    int bucket = 0;
    if (found == file_bucket.end()) {
      bucket = static_cast<int>(file_bucket.size()) % total_shards;
      file_bucket[item.file] = bucket;
    } else {
      bucket = found->second;
    }
    buckets[bucket].push_back(item);
  }
  std::vector<ShardOutcome> outcomes(total_shards);
  for (int base = 0; base < total_shards; base += concurrency) {
    if (platform::interrupted()) {
      return report_failure(context, "test.run", "interrupted", "", platform::interrupt_exit_code(), false, true);
    }
    const int end = std::min(total_shards, base + concurrency);
    std::vector<std::thread> workers;
    for (int index = base; index < end; ++index) {
      if (options.shard >= 0 && options.shard != index) continue;
      if (buckets[index].empty()) continue;
      workers.emplace_back([&, index]() {
        std::int64_t budget = options.timeout_ms;
        if (!options.explicit_timeout) {
          budget = 5000;
          for (const auto& item : buckets[index]) budget += item.timeout_ms;
        }
        outcomes[index] = run_shard(options, root, godot, buckets[index], index, run_dir,
                                    static_cast<int>(std::min<std::int64_t>(
                                        budget, std::numeric_limits<int>::max())));
      });
    }
    for (auto& worker : workers) worker.join();
  }
  std::vector<JsonValue> rows;
  std::vector<std::string> shard_errors;
  int started_shards = 0;
  for (int index = 0; index < total_shards; ++index) {
    const auto& outcome = outcomes[index];
    if (outcome.started) ++started_shards;
    if (outcome.interrupted) return report_failure(context, "test.run", "interrupted", "", platform::interrupt_exit_code(), false, true);
    if (outcome.timed_out) shard_errors.push_back("shard " + std::to_string(index) + " timed out");
    if (outcome.crashed)
      shard_errors.push_back("shard " + std::to_string(index) + " crashed (exit=" + std::to_string(outcome.exit_code) + ")");
    if (!outcome.engine_error.empty())
      shard_errors.push_back("shard " + std::to_string(index) + ": " + sanitize_text(outcome.engine_error, root));
    std::set<std::string> seen;
    for (auto item : outcome.results) {
      const auto id = json_string(item, "id");
      seen.insert(id);
      const auto found = by_id.find(id);
      if (found != by_id.end()) {
        item.set("suite", JsonValue::string(found->second.suite));
        item.set("case", JsonValue::string(found->second.name));
        item.set("language", JsonValue::string(found->second.language));
        item.set("target_language", JsonValue::string(found->second.target_language));
        item.set("layer", JsonValue::string(found->second.layer));
        item.set("tags", JsonValue::string(found->second.tags));
        item.set("file", JsonValue::string(found->second.file));
        item.set("shard", num_int(index));
      }
      const std::string reason = json_string(item, "reason");
      const std::string stack = json_string(item, "stack");
      if (!reason.empty()) item.set("reason", JsonValue::string(sanitize_text(reason, root)));
      if (!stack.empty()) item.set("stack", JsonValue::string(sanitize_text(stack, root)));
      rows.push_back(std::move(item));
    }
    if (outcome.timed_out || outcome.crashed || !outcome.engine_error.empty()) {
      const std::string reason = outcome.interrupted ? "interrupted" : (outcome.timed_out ? "case timeout"
          : (outcome.crashed ? "runner or engine failure (exit=" + std::to_string(outcome.exit_code) + ")"
                             : sanitize_text(outcome.engine_error, root)));
      for (const auto& item : buckets[index]) {
        if (seen.find(item.id) != seen.end()) continue;
        JsonValue row = JsonValue::object();
        row.set("id", JsonValue::string(item.id));
        row.set("suite", JsonValue::string(item.suite));
        row.set("case", JsonValue::string(item.name));
        row.set("language", JsonValue::string(item.language));
        row.set("target_language", JsonValue::string(item.target_language));
        row.set("layer", JsonValue::string(item.layer));
        row.set("tags", JsonValue::string(item.tags));
        row.set("file", JsonValue::string(item.file));
        row.set("status", JsonValue::string("error"));
        row.set("reason", JsonValue::string(reason));
        row.set("stack", JsonValue::string(""));
        row.set("duration_ms", num_int(options.timeout_ms));
        row.set("shard", num_int(index));
        rows.push_back(std::move(row));
      }
    }
  }
  std::sort(rows.begin(), rows.end(), [](const JsonValue& a, const JsonValue& b) {
    return json_string(a, "id") < json_string(b, "id");
  });
  JsonValue combined = JsonValue::array();
  for (auto& row : rows) combined.push(std::move(row));
  const auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::steady_clock::now() - started_at).count();
  int passed = 0, failed = 0, skipped = 0, errors = 0;
  std::map<std::string, int> by_layer;
  std::map<std::string, int> by_language;
  for (const auto& item : combined.items()) {
    const auto status = json_string(item, "status", "error");
    if (status == "passed") ++passed;
    else if (status == "failed") ++failed;
    else if (status == "skipped") ++skipped;
    else ++errors;
    ++by_layer[json_string(item, "layer", "unknown")];
    ++by_language[json_string(item, "language", "unknown") + "->" + json_string(item, "target_language", "unknown")];
  }
  JsonValue summary = JsonValue::object();
  summary.set("total", num_int(static_cast<std::int64_t>(combined.items().size())));
  summary.set("passed", num_int(passed));
  summary.set("failed", num_int(failed));
  summary.set("skipped", num_int(skipped));
  summary.set("error", num_int(errors));
  summary.set("duration_ms", num_int(elapsed_ms));
  summary.set("shards", num_int(started_shards));
  summary.set("seed", num_int(options.seed));
  JsonValue layer_obj = JsonValue::object();
  for (const auto& entry : by_layer) layer_obj.set(entry.first, num_int(entry.second));
  JsonValue language_obj = JsonValue::object();
  for (const auto& entry : by_language) language_obj.set(entry.first, num_int(entry.second));
  summary.set("by_layer", std::move(layer_obj));
  summary.set("by_language", std::move(language_obj));
  JsonValue data = JsonValue::object();
  data.set("summary", std::move(summary));
  data.set("results", combined);
  JsonValue errs = JsonValue::array();
  for (const auto& text : shard_errors) errs.push(JsonValue::string(text));
  data.set("shard_errors", std::move(errs));
  if (!options.out.empty()) {
    const auto report = options.format == "junit" ? junit_report(combined.items(), data.find("summary") ? *data.find("summary") : JsonValue::object())
                                                  : data.dump_pretty() + "\n";
    write_text(options.out, report);
  }
  if (emit_stdout) {
    if (options.format == "junit") {
      platform::write_stdout(junit_report(combined.items(), *data.find("summary")));
    } else {
      write_payload(context, std::move(data), "test.run", true);
    }
  }
  return errors > 0 ? 2 : (failed > 0 ? 1 : 0);
}

int run_tests(const CommandContext& context, const TestOptions& options) {
  return run_tests_impl(context, options, true);
}

int run_self_test(const CommandContext& context, const TestOptions& options) {
  const auto root = project_root_for(context, options);
  if (!platform::fs_exists(paths(root, "addons", "game-develop-autopilot", "testkit", "runner.tscn"))) {
    return report_failure(context, "test.self-test", "testkit runtime not installed",
                          "run gda test init", 3, false, true);
  }
  const auto samples = paths(root, ".gda", "testkit", "self_test");
  const std::string header = "extends \"res://addons/game-develop-autopilot/testkit/gda_test_case.gd\"\n"
                             "# gda: tags=self_test layer=unit\n";
  write_text(paths(samples, "self_test_fail.gd"), header +
             "func test_intentional_fail() -> void:\n    assertions.eq(1, 2, \"intentional failure\")\n");
  write_text(paths(samples, "self_test_leak.gd"), header +
             "func test_intentional_leak() -> void:\n    var node := Node.new()\n    leak_watch(node)\n");
  write_text(paths(samples, "self_test_skip.gd"), header +
             "func test_intentional_skip() -> void:\n    skip(\"intentional skip\")\n"
             "    assertions.eq(1, 2, \"unreachable after skip\")\n");
  write_text(paths(samples, "self_test_pass.gd"), header +
             "func test_intentional_pass() -> void:\n    assertions.is_true(true, \"intentional pass\")\n");
  write_text(paths(samples, "self_test_timeout.gd"), header +
             "func test_intentional_timeout() -> void:\n    OS.delay_msec(15000)\n");

  struct SelfCase {
    const char* name;
    const char* filter;
    int timeout_ms;
    const char* expected_status;
    int expected_exit;
  };
  const SelfCase checklist[] = {
      {"fail", "self_test_fail.test_intentional_fail", 10000, "failed", 1},
      {"leak", "self_test_leak.test_intentional_leak", 10000, "failed", 1},
      {"skip", "self_test_skip.test_intentional_skip", 10000, "skipped", 0},
      {"pass", "self_test_pass.test_intentional_pass", 10000, "passed", 0},
      {"timeout", "self_test_timeout.test_intentional_timeout", 2000, "error", 2},
  };
  JsonValue checks = JsonValue::array();
  bool all_ok = true;
  for (const auto& item : checklist) {
    TestOptions inner = options;
    inner.filter = item.filter;
    inner.timeout_ms = item.timeout_ms;
    inner.format = "json";
    inner.test_dir = ".gda/testkit/self_test";
    inner.shards = 1;
    inner.parallel = 1;
    inner.shard = -1;
    inner.include.clear();
    inner.exclude.clear();
    const auto report_path = paths(samples, "reports", std::string(item.name) + ".json");
    inner.out = report_path;
    const int code = run_tests_impl(context, inner, false);
    std::string report_text;
    JsonValue report = JsonValue::object();
    std::string actual_status = "missing_report";
    if (read_text(report_path, report_text)) {
      std::string parse_error;
      if (model::parse_json(report_text, report, parse_error)) {
        const auto* results = report.find("results");
        if (results != nullptr && results->is_array() && !results->items().empty())
          actual_status = json_string(results->items().front(), "status", "missing_status");
      }
    }
    const bool ok = code == item.expected_exit && actual_status == item.expected_status;
    if (!ok) all_ok = false;
    JsonValue row = JsonValue::object();
    row.set("name", JsonValue::string(item.name));
    row.set("expected_status", JsonValue::string(item.expected_status));
    row.set("actual_status", JsonValue::string(actual_status));
    row.set("expected_exit", num_int(item.expected_exit));
    row.set("exit_code", num_int(code));
    row.set("ok", JsonValue::boolean(ok));
    checks.push(std::move(row));
  }
  JsonValue data = JsonValue::object();
  data.set("guard_detected", JsonValue::boolean(all_ok));
  data.set("samples", JsonValue::string("fail,leak,skip,pass,timeout"));
  data.set("checks", std::move(checks));
  write_payload(context, std::move(data), "test.self-test", all_ok);
  return all_ok ? 0 : 1;
}

bool parse_int_option(const std::string& value, int& out) {
  std::size_t pos = 0;
  try {
    const int parsed = std::stoi(value, &pos);
    if (pos != value.size()) return false;
    out = parsed;
    return true;
  } catch (const std::invalid_argument&) {
    return false;
  } catch (const std::out_of_range&) {
    return false;
  }
}

int parse_args(const CommandContext& context, const std::vector<std::string>& args, TestOptions& out) {
  if (args.size() < 2) {
    out.help = true;
    return 0;
  }
  out.subcommand = args[1];
  for (std::size_t i = 2; i < args.size(); ++i) {
    const auto& arg = args[i];
    const auto eq = arg.find('=');
    const auto key = eq == std::string::npos ? arg : arg.substr(0, eq);
    auto take = [&](std::string& target) -> bool {
      if (eq != std::string::npos) { target = arg.substr(eq + 1); return true; }
      if (i + 1 >= args.size()) return false;
      target = args[++i];
      return true;
    };
    if (key == "--help" || key == "-h") { out.help = true; continue; }
    if (key == "--confirm") { out.confirm = true; continue; }
    if (key == "--apply-templates") { out.apply_templates = true; continue; }
    int* number = nullptr;
    if (key == "--shards") number = &out.shards;
    else if (key == "--shard") number = &out.shard;
    else if (key == "--parallel") number = &out.parallel;
    else if (key == "--seed") number = &out.seed;
    else if (key == "--timeout") { out.explicit_timeout = true; number = &out.timeout_ms; }
    if (number != nullptr) {
      std::string value;
      if (!take(value) || !parse_int_option(value, *number) || *number < 0)
        return usage_error_for_test(context, "invalid value for " + key);
      continue;
    }
    std::string* text = nullptr;
    if (key == "--project") text = &out.project;
    else if (key == "--godot") text = &out.godot;
    else if (key == "--filter") text = &out.filter;
    else if (key == "--include") text = &out.include;
    else if (key == "--exclude") text = &out.exclude;
    else if (key == "--format") text = &out.format;
    else if (key == "--out") text = &out.out;
    else if (key == "--test-dir") text = &out.test_dir;
    if (text != nullptr) {
      if (!take(*text)) return usage_error_for_test(context, "missing value for " + key);
      continue;
    }
    return usage_error_for_test(context, "unknown test option: " + key);
  }
  if (context.options != nullptr) {
    std::string global_format;
    if (out.format.empty() && context.options->text("formatText", global_format) && !global_format.empty())
      out.format = global_format;
    std::string global_timeout;
    if (!out.explicit_timeout &&
        context.options->text("timeoutText", global_timeout) &&
        !global_timeout.empty()) {
      out.timeout_ms = seconds_to_millis(global_timeout, out.timeout_ms);
    }
  }
  if (out.format.empty()) out.format = "json";
  if (out.format != "json" && out.format != "junit")
    return usage_error_for_test(context, "--format must be json or junit");
  return 0;
}

int show_test_help(const CommandContext& context) {
  JsonValue data = JsonValue::object();
  JsonValue commands = JsonValue::array();
  for (const auto* name : {"init", "discover", "run", "inventory-check", "export-check", "self-test"})
    commands.push(JsonValue::string(name));
  data.set("commands", commands);
  data.set("options", JsonValue::string("--project --godot --filter --include --exclude --parallel --shards --shard --seed --timeout --format json|junit --out --confirm --apply-templates"));
  write_payload(context, std::move(data), "test.help", true);
  return 0;
}

int dispatch_test(const CommandContext& context, const TestOptions& options) {
  if (options.help) return show_test_help(context);
  const auto& sub = options.subcommand;
  if (sub == "init") return run_init(context, options);
  if (sub == "discover") return run_discover(context, options);
  if (sub == "run") return run_tests(context, options);
  if (sub == "inventory-check") return run_inventory_check(context, options);
  if (sub == "export-check") return run_export_check(context, options, project_root_for(context, options));
  if (sub == "self-test") return run_self_test(context, options);
  return usage_error_for_test(context, "unknown test subcommand: " + sub);
}
}  // namespace

bool export_preset_path_token(std::string_view name, std::string& out) {
  out.clear();
  if (name.empty() || name.find_first_not_of('.') == std::string_view::npos) return false;
  constexpr std::size_t kMaxToken = 96;
  for (unsigned char ch : name) {
    if (out.size() >= kMaxToken) break;
    const bool alnum = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9');
    if (alnum || ch == '_' || ch == '-' || (ch == '.' && !out.empty() && out.back() != '.')) {
      out.push_back(static_cast<char>(ch));
    } else {
      out.push_back('_');
    }
  }
  while (!out.empty() && out.back() == '.') out.pop_back();
  if (out.empty() || out.front() == '.' || out.find("..") != std::string::npos) return false;
  return true;
}

int test_command(const CommandContext& context, const std::vector<std::string>& args) {
  TestOptions options;
  const int parsed = parse_args(context, args, options);
  if (parsed != 0) return parsed;
  return dispatch_test(context, options);
}

}  // namespace app
}  // namespace cli
}  // namespace gda
