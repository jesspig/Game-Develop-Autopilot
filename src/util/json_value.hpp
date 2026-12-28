#ifndef GDA_JSON_VALUE_HPP
#define GDA_JSON_VALUE_HPP

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <utility>
#include <vector>

#include "util/owned_exception.hpp"

namespace game_develop_autopilot {
namespace util {

enum class JsonErrorCode { parse_error, deserialization_failed };

class JsonError : public RuntimeError {
 public:
  JsonError(JsonErrorCode code, std::string message);
  [[nodiscard]] JsonErrorCode Code() const noexcept;

 private:
  JsonErrorCode code_;
};

enum class DuplicateKeyPolicy { compat, strict };

struct ParseLimits {
  std::size_t max_nodes = 1000000;
  std::size_t max_bytes = 4 * 1024 * 1024;
  std::size_t max_depth = 1000;
};

class JsonValue {
 public:
  using Object = std::map<std::string, JsonValue, std::less<>>;
  using Array = std::vector<JsonValue>;

 private:
  std::variant<std::nullptr_t, bool, int64_t, double, std::string, Array, Object> data_;

 public:
  JsonValue();
  JsonValue(std::nullptr_t);
  JsonValue(bool);
  JsonValue(int);
  JsonValue(int64_t);
  JsonValue(double);
  JsonValue(const std::string&);
  JsonValue(std::string&&);
  JsonValue(const char*);
  JsonValue(const char*, size_t);
  JsonValue(Array);
  JsonValue(Object);

  enum ObjectTag { object_tag };
  enum ArrayTag { array_tag };
  JsonValue(ObjectTag);
  JsonValue(ArrayTag);

  ~JsonValue();
  JsonValue(const JsonValue& other);
  JsonValue& operator=(const JsonValue& other);
  JsonValue(JsonValue&& other) noexcept = default;
  JsonValue& operator=(JsonValue&& other) noexcept = default;

  static JsonValue Parse(std::string_view json,
                         DuplicateKeyPolicy policy = DuplicateKeyPolicy::compat);
  static JsonValue Parse(std::string_view json, DuplicateKeyPolicy policy,
                         const ParseLimits &limits);
  static std::string SanitizeUtf8(std::string_view text);

  std::string Dump(int indent = -1) const;

  struct DumpStats {
    std::size_t size = 0;
    std::uint64_t fnv1a = 14695981039346656037ULL;
  };

  DumpStats MeasureDump(int indent = -1) const;

  [[nodiscard]] bool IsNull() const;
  [[nodiscard]] bool IsBool() const;
  [[nodiscard]] bool IsInt() const;
  [[nodiscard]] bool IsDouble() const;
  [[nodiscard]] bool IsNumber() const;
  [[nodiscard]] bool IsString() const;
  [[nodiscard]] bool IsArray() const;
  [[nodiscard]] bool IsObject() const;

  [[nodiscard]] bool GetBool() const;
  [[nodiscard]] int64_t GetInt() const;
  [[nodiscard]] double GetDouble() const;
  [[nodiscard]] const std::string& GetString() const;
  [[nodiscard]] const Array& GetArray() const;
  [[nodiscard]] Array& GetArray();
  [[nodiscard]] const Object& GetObject() const;
  [[nodiscard]] Object& GetObject();

  size_t Size() const;
  [[nodiscard]] bool Empty() const;
  [[nodiscard]] bool Contains(std::string_view key) const;

  JsonValue& operator[](size_t i);
  const JsonValue& operator[](size_t i) const;
  JsonValue& operator[](int i);
  const JsonValue& operator[](int i) const;
  JsonValue& operator[](char) = delete;
  const JsonValue& operator[](char) const = delete;
  JsonValue& operator[](std::string_view key);
  const JsonValue& operator[](std::string_view key) const;

  const JsonValue* Find(std::string_view key) const;
  JsonValue* Find(std::string_view key);
  const JsonValue& At(std::string_view key) const;
  JsonValue& At(std::string_view key);

  void PushBack(JsonValue val);

  bool operator==(const JsonValue& other) const;
  bool operator!=(const JsonValue& other) const;

  Object::const_iterator begin() const;
  Object::const_iterator end() const;
  Object::iterator begin();
  Object::iterator end();
};

inline size_t json_nesting_depth(const JsonValue &root) {
  size_t max_depth = 1;
  std::vector<std::pair<const JsonValue *, size_t>> stack;
  stack.push_back({&root, 1});
  while (!stack.empty()) {
    const auto [node, depth] = stack.back();
    stack.pop_back();
    if (depth > max_depth) {
      max_depth = depth;
    }
    if (node->IsArray()) {
      for (const auto &elem : node->GetArray()) {
        stack.push_back({&elem, depth + 1});
      }
    } else if (node->IsObject()) {
      for (const auto &[key, val] : node->GetObject()) {
        stack.push_back({&val, depth + 1});
      }
    }
  }
  return max_depth;
}

} // namespace util
} // namespace game_develop_autopilot

#endif
