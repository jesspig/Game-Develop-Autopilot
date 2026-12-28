#ifndef GDA_JSON_GODOT_HPP
#define GDA_JSON_GODOT_HPP

#include <cstdint>

#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/rid.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/variant/vector2.hpp>
#include <godot_cpp/variant/vector3.hpp>
#include "util/json_value.hpp"

namespace game_develop_autopilot {
namespace util {

inline double json_number(const game_develop_autopilot::util::JsonValue *value, double fallback) {
  if (!value || !value->IsNumber())
    return fallback;
  return value->IsInt() ? static_cast<double>(value->GetInt())
                        : value->GetDouble();
}

inline godot::Vector2 json_to_vec2(const game_develop_autopilot::util::JsonValue &j) {
  auto *x = j.Find("x");
  auto *y = j.Find("y");
  return godot::Vector2(
      static_cast<float>(json_number(x, 0.0)),
      static_cast<float>(json_number(y, 0.0)));
}

inline godot::Vector3 json_to_vec3(const game_develop_autopilot::util::JsonValue &j) {
  auto *x = j.Find("x");
  auto *y = j.Find("y");
  auto *z = j.Find("z");
  return godot::Vector3(
      static_cast<float>(json_number(x, 0.0)),
      static_cast<float>(json_number(y, 0.0)),
      static_cast<float>(json_number(z, 0.0)));
}

inline godot::Rect2 json_to_rect2(const game_develop_autopilot::util::JsonValue &j) {
  return godot::Rect2(json_to_vec2(j.At("position")),
                      json_to_vec2(j.At("size")));
}

inline godot::Color json_to_color(const game_develop_autopilot::util::JsonValue &j) {
  auto *r = j.Find("r");
  auto *g = j.Find("g");
  auto *b = j.Find("b");
  auto *a = j.Find("a");
  return godot::Color(
      static_cast<float>(json_number(r, 0.0)),
      static_cast<float>(json_number(g, 0.0)),
      static_cast<float>(json_number(b, 0.0)),
      static_cast<float>(json_number(a, 1.0)));
}

inline game_develop_autopilot::util::JsonValue vec2_to_json(const godot::Vector2 &v) {
  return game_develop_autopilot::util::JsonValue(
      game_develop_autopilot::util::JsonValue::Object{{"x", game_develop_autopilot::util::JsonValue(v.x)}, {"y", game_develop_autopilot::util::JsonValue(v.y)}});
}

inline game_develop_autopilot::util::JsonValue vec3_to_json(const godot::Vector3 &v) {
  return game_develop_autopilot::util::JsonValue(game_develop_autopilot::util::JsonValue::Object{{"x", game_develop_autopilot::util::JsonValue(v.x)},
                                               {"y", game_develop_autopilot::util::JsonValue(v.y)},
                                               {"z", game_develop_autopilot::util::JsonValue(v.z)}});
}

inline int64_t rid_int_from_json(const game_develop_autopilot::util::JsonValue &j) {
  if (j.IsInt())
    return j.GetInt();
  if (j.IsObject()) {
    for (const char *key : {"rid", "id"}) {
      const game_develop_autopilot::util::JsonValue *value = j.Find(key);
      if (value != nullptr && value->IsInt())
        return value->GetInt();
    }
  }
  return 0;
}

inline godot::RID rid_from_json(const game_develop_autopilot::util::JsonValue &j) {
  return godot::UtilityFunctions::rid_from_int64(rid_int_from_json(j));
}

inline game_develop_autopilot::util::JsonValue rid_to_json(const godot::RID &rid) {
  return game_develop_autopilot::util::JsonValue(game_develop_autopilot::util::JsonValue::Object{
      {"rid", game_develop_autopilot::util::JsonValue(static_cast<int64_t>(rid.get_id()))}});
}

} // namespace util
} // namespace game_develop_autopilot

#endif
