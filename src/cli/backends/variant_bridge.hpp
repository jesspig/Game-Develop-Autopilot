#pragma once

#include <cstddef>
#include <string>

#include "model/json_value.hpp"

namespace gda {
namespace cli {
namespace backends {

const char* const kVariantTypeNames[] = {
  "bool", "int", "float", "String", "StringName", "NodePath",
  "Vector2", "Vector2i", "Rect2", "Rect2i", "Vector3", "Vector3i",
  "Transform2D", "Vector4", "Vector4i", "Plane", "Quaternion", "AABB",
  "Basis", "Transform3D", "Projection", "Color", "RID", "Object",
  "Callable", "Signal", "Dictionary", "Array", "PackedByteArray",
  "PackedInt32Array", "PackedInt64Array", "PackedFloat32Array",
  "PackedFloat64Array", "PackedStringArray", "PackedVector2Array",
  "PackedVector3Array", "PackedColorArray", "PackedVector4Array"
};
constexpr std::size_t kVariantTypeCount = sizeof(kVariantTypeNames) / sizeof(*kVariantTypeNames);

bool is_variant_type(const std::string& type_hint);
bool json_to_variant_text(const model::JsonValue& value, const std::string& type_hint,
                          std::string& out, std::string& error);
bool variant_text_to_json(const std::string& variant_text, const std::string& type_hint,
                          model::JsonValue& out, std::string& error);

}  // namespace backends
}  // namespace cli
}  // namespace gda
