#ifndef GDA_SCHEMA_BUILDER_HPP
#define GDA_SCHEMA_BUILDER_HPP

#include <initializer_list>
#include "util/json_value.hpp"
#include <string>
#include <vector>

namespace game_develop_autopilot {
namespace schema {

struct ParamDef {
  std::string name;
  std::string type;
  std::string description;
  bool required;
};

void add_required_flag(game_develop_autopilot::util::JsonValue &schema, const std::string &name);

bool is_supported_param_type(const std::string &type);

bool validate_param_defs(const std::vector<ParamDef> &params,
                         std::string &error);

game_develop_autopilot::util::JsonValue build_schema(std::initializer_list<ParamDef> params);

game_develop_autopilot::util::JsonValue build_schema(const std::vector<ParamDef> &params);

game_develop_autopilot::util::JsonValue build_action_schema(const std::vector<std::string> &actions,
                                   const std::vector<ParamDef> &params,
                                   const std::string &description = "");

} // namespace schema
} // namespace game_develop_autopilot

#endif
