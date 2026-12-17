#ifndef GDA_PLUGIN_CONFIG_HPP
#define GDA_PLUGIN_CONFIG_HPP

#include <string>
#include <utility>

#include "util/json_value.hpp"

namespace game_develop_autopilot {

enum class ConfigReadStatus { kOk, kMissing, kParseFailed };

class PluginConfig {
public:
  static int load_port();
  static bool save_port(int port);

  static bool load_show_time();
  static bool save_show_time(bool show);

  static bool load_desensitize();
  static bool save_desensitize(bool value);

  static bool merge_value(ConfigReadStatus status,
                          const game_develop_autopilot::util::JsonValue::Object &doc, const char *key,
                          const game_develop_autopilot::util::JsonValue &value, std::string &out_text);
};

inline bool PluginConfig::merge_value(ConfigReadStatus status,
                                      const game_develop_autopilot::util::JsonValue::Object &doc,
                                      const char *key,
                                      const game_develop_autopilot::util::JsonValue &value,
                                      std::string &out_text) {
  if (status == ConfigReadStatus::kParseFailed) {
    return false;
  }
  game_develop_autopilot::util::JsonValue::Object merged = doc;
  merged[key] = value;
  out_text = game_develop_autopilot::util::JsonValue(std::move(merged)).Dump(2);
  return true;
}

} // namespace game_develop_autopilot

#endif
