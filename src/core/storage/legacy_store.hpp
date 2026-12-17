#ifndef GDA_LEGACY_STORE_HPP
#define GDA_LEGACY_STORE_HPP

#include "util/json_value.hpp"

#include <string>

namespace game_develop_autopilot {

class LegacyStore {
public:
  static std::string legacy_config_path();

  static bool should_fallback_to_legacy(bool primary_present,
                                        bool legacy_present);

  static bool select_config_value(const std::string &primary_json,
                                  const std::string &legacy_json,
                                  const char *key, game_develop_autopilot::util::JsonValue &out,
                                  bool &from_legacy, std::string &error);
};

} // namespace game_develop_autopilot

#endif
