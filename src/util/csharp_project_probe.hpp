#ifndef GDA_CSHARP_PROJECT_PROBE_HPP
#define GDA_CSHARP_PROJECT_PROBE_HPP

#include <cctype>
#include <cstddef>
#include <string>

#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/project_settings.hpp>

#include "util/dotnet_env.hpp"
#include "util/error_util.hpp"

namespace game_develop_autopilot {
namespace csharp_project_probe {

struct Result {
  bool engine_is_dotnet = false;
  bool project_is_csharp = false;
  bool addon_file_present = false;
  bool csproj_covers_addon = false;
  bool autoload_present = false;
  std::string project_file;
  std::string reason;
};

inline size_t find_ci(const std::string &text, const std::string &needle,
                      size_t from = 0) {
  if (needle.empty())
    return from <= text.size() ? from : std::string::npos;
  for (size_t i = from; i + needle.size() <= text.size(); ++i) {
    size_t j = 0;
    for (; j < needle.size(); ++j) {
      if (std::tolower(static_cast<unsigned char>(text[i + j])) !=
          std::tolower(static_cast<unsigned char>(needle[j])))
        break;
    }
    if (j == needle.size())
      return i;
  }
  return std::string::npos;
}

inline std::string csproj_trim_ci_value(const std::string &value) {
  const size_t begin = value.find_first_not_of(" \t\r\n");
  if (begin == std::string::npos)
    return "";
  const size_t end = value.find_last_not_of(" \t\r\n");
  std::string lowered;
  for (size_t i = begin; i <= end; ++i) {
    lowered.push_back(static_cast<char>(
        std::tolower(static_cast<unsigned char>(value[i]))));
  }
  return lowered;
}

inline bool csproj_property_is_false(const std::string &content,
                                     const std::string &name) {
  size_t search = 0;
  while (search < content.size()) {
    const size_t open = find_ci(content, "<" + name, search);
    if (open == std::string::npos)
      return false;
    const size_t name_end = open + 1 + name.size();
    const size_t open_end = content.find('>', name_end);
    if (open_end == std::string::npos)
      return false;
    if (name_end < open_end) {
      const char next = content[name_end];
      if (next != ' ' && next != '\t' && next != '\r' &&
          next != '\n' && next != '/') {
        search = open_end + 1;
        continue;
      }
    }
    const size_t close = find_ci(content, "</" + name, open_end + 1);
    if (close == std::string::npos)
      return false;
    const std::string value = csproj_trim_ci_value(
        content.substr(open_end + 1, close - open_end - 1));
    if (value == "false" || value == "0" || value == "no")
      return true;
    search = close + name.size() + 2;
  }
  return false;
}

inline bool csproj_disables_default_compile_items(const std::string &content) {
  return csproj_property_is_false(content, "EnableDefaultCompileItems") ||
         csproj_property_is_false(content, "EnableDefaultItems");
}

inline bool text_contains_ci(const std::string &text, const std::string &needle) {
  if (needle.empty())
    return true;
  if (text.size() < needle.size())
    return false;
  for (size_t i = 0; i + needle.size() <= text.size(); ++i) {
    bool match = true;
    for (size_t j = 0; j < needle.size(); ++j) {
      const unsigned char a = static_cast<unsigned char>(text[i + j]);
      const unsigned char b = static_cast<unsigned char>(needle[j]);
      if (std::tolower(a) != std::tolower(b)) {
        match = false;
        break;
      }
    }
    if (match)
      return true;
  }
  return false;
}

inline bool ends_with_ci(const std::string &text, const std::string &suffix) {
  return text.size() >= suffix.size() &&
         text_contains_ci(text.substr(text.size() - suffix.size()), suffix);
}

inline std::string find_project_file() {
  godot::Ref<godot::DirAccess> dir = godot::DirAccess::open("res://");
  if (dir.is_null())
    return std::string();
  std::string sln;
  dir->list_dir_begin();
  godot::String entry = dir->get_next();
  while (entry != godot::String()) {
    if (!dir->current_is_dir()) {
      const std::string name = util::to_std(entry);
      if (ends_with_ci(name, ".csproj")) {
        dir->list_dir_end();
        return "res://" + name;
      }
      if (sln.empty() && ends_with_ci(name, ".sln"))
        sln = "res://" + name;
    }
    entry = dir->get_next();
  }
  dir->list_dir_end();
  return sln;
}

inline bool csproj_compile_covers(const std::string &content,
                                  const std::string &target_name) {
  const std::string addon_relative =
      "addons/game-develop-autopilot/" + target_name;
  bool included = false;
  bool removed = false;
  size_t search = 0;
  while (search < content.size()) {
    const size_t open = find_ci(content, "<Compile", search);
    if (open == std::string::npos)
      break;
    const size_t tag_end = content.find('>', open + 8);
    if (tag_end == std::string::npos)
      break;
    const char boundary = open + 8 < content.size() ? content[open + 8] : '>';
    if (boundary == ' ' || boundary == '\t' || boundary == '\r' ||
        boundary == '\n' || boundary == '/') {
      std::string attrs = content.substr(open + 8, tag_end - open - 8);
      for (char &c : attrs) {
        if (c == '\\')
          c = '/';
      }
      const size_t inc = find_ci(attrs, "Include=");
      const size_t rem = find_ci(attrs, "Remove=");
      if (inc != std::string::npos) {
        const size_t quote = attrs.find('"', inc + 8);
        if (quote != std::string::npos) {
          const size_t close = attrs.find('"', quote + 1);
          if (close != std::string::npos) {
            const std::string value = attrs.substr(quote + 1, close - quote - 1);
            if (text_contains_ci(value, addon_relative))
              included = true;
          }
        }
      }
      if (rem != std::string::npos) {
        const size_t quote = attrs.find('"', rem + 7);
        if (quote != std::string::npos) {
          const size_t close = attrs.find('"', quote + 1);
          if (close != std::string::npos) {
            const std::string value = attrs.substr(quote + 1, close - quote - 1);
            if (text_contains_ci(value, addon_relative) ||
                text_contains_ci(value, target_name))
              removed = true;
          }
        }
      }
    }
    search = tag_end + 1;
  }
  return included && !removed;
}

inline bool csproj_covers(const std::string &project_file,
                          const std::string &target_name) {
  if (project_file.empty() || ends_with_ci(project_file, ".sln"))
    return false;
  if (!ends_with_ci(project_file, ".csproj"))
    return true;
  godot::Ref<godot::FileAccess> file = godot::FileAccess::open(
      godot::String::utf8(project_file.c_str()), godot::FileAccess::READ);
  if (file.is_null())
    return false;
  const std::string content = util::to_std(file->get_as_text());
  file->close();
  const bool sdk_style = text_contains_ci(content, "Sdk=");
  const bool disables_glob = csproj_disables_default_compile_items(content);
  if (sdk_style && !disables_glob)
    return true;
  return csproj_compile_covers(content, target_name);
}

inline Result probe() {
  Result out;
  const dotnet_env::DotnetProbe env = dotnet_env::probe_current();
  out.engine_is_dotnet = dotnet_env::is_dotnet_environment(env);
  out.project_file = find_project_file();
  auto *settings = godot::ProjectSettings::get_singleton();
  bool has_assembly_setting = false;
  if (settings != nullptr)
    has_assembly_setting =
        settings->has_setting(godot::String("dotnet/project/assembly_name"));
  out.project_is_csharp =
      (!out.project_file.empty() && ends_with_ci(out.project_file, ".csproj")) ||
      has_assembly_setting;
  out.addon_file_present = godot::FileAccess::file_exists(godot::String(
      "res://addons/game-develop-autopilot/GdaCSharpRuntime.cs"));
  out.csproj_covers_addon =
      csproj_covers(out.project_file, "GdaCSharpRuntime.cs");
  if (settings != nullptr &&
      settings->has_setting(godot::String("autoload/GdaCSharpRuntime"))) {
    std::string value = util::to_std(godot::String(
        settings->get_setting(godot::String("autoload/GdaCSharpRuntime"))));
    if (!value.empty() && value.front() == '*')
      value.erase(0, 1);
    out.autoload_present =
        value == "res://addons/game-develop-autopilot/GdaCSharpRuntime.cs";
  }
  if (!out.engine_is_dotnet)
    out.reason = "standard_engine";
  else if (!out.project_is_csharp)
    out.reason = "gdscript_project";
  else if (!out.addon_file_present)
    out.reason = "addon_missing";
  else if (!out.csproj_covers_addon)
    out.reason = "csharp_script_not_compiled";
  else if (out.autoload_present)
    out.reason = "already_configured";
  else
    out.reason = "needs_configuration";
  return out;
}

} // namespace csharp_project_probe
} // namespace game_develop_autopilot

#endif
