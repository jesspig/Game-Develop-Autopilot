#include "model/json_parse.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include <rapidjson/document.h>
#include <rapidjson/error/en.h>
#include <rapidjson/memorystream.h>
#include <rapidjson/reader.h>

namespace gda {
namespace cli {
namespace model {
namespace {

constexpr int kMaxParseDepth = 256;

JsonValue convert(const rapidjson::Value& value, int depth);

JsonValue convert_object(const rapidjson::Value& value, int depth) {
  JsonValue result = JsonValue::object();
  for (auto member = value.MemberBegin(); member != value.MemberEnd(); ++member) {
    result.set(std::string(member->name.GetString(), member->name.GetStringLength()),
               convert(member->value, depth + 1));
  }
  return result;
}

JsonValue convert_array(const rapidjson::Value& value, int depth) {
  JsonValue result = JsonValue::array();
  for (auto element = value.Begin(); element != value.End(); ++element) {
    result.push(convert(*element, depth + 1));
  }
  return result;
}

JsonValue convert(const rapidjson::Value& value, int depth) {
  if (depth > kMaxParseDepth) return JsonValue::null_value();
  if (value.IsNull()) return JsonValue::null_value();
  if (value.IsBool()) return JsonValue::boolean(value.GetBool());
  if (value.IsString()) return JsonValue::string(std::string(value.GetString(), value.GetStringLength()));
  if (value.IsArray()) return convert_array(value, depth);
  if (value.IsObject()) return convert_object(value, depth);
  if (value.IsNumber()) {
    if (value.IsInt64()) return JsonValue::integer(value.GetInt64());
    if (value.IsUint64()) return JsonValue::integer(value.GetUint64());
    return JsonValue::number(value.GetDouble());
  }
  return JsonValue::null_value();
}

class StrictCheckHandler : public rapidjson::BaseReaderHandler<rapidjson::UTF8<>, StrictCheckHandler> {
 public:
  using Ch = rapidjson::UTF8<>::Ch;
  using SizeType = rapidjson::SizeType;

  bool Null() { return true; }
  bool Bool(bool) { return true; }
  bool Int(int) { return true; }
  bool Uint(unsigned) { return true; }
  bool Int64(std::int64_t) { return true; }
  bool Uint64(std::uint64_t) { return true; }
  bool Double(double) { return true; }
  bool RawNumber(const Ch*, SizeType, bool) { return true; }
  bool String(const Ch*, SizeType, bool) { return true; }
  bool StartObject() {
    if (++depth_ > kMaxParseDepth) return fail("maximum nesting depth exceeded");
    object_keys_.emplace_back();
    return true;
  }
  bool Key(const Ch* str, SizeType length, bool) {
    if (object_keys_.empty()) return fail("unexpected object key");
    if (!object_keys_.back().emplace(std::string(str, length)).second) {
      return fail("duplicate object key: " + std::string(str, length));
    }
    return true;
  }
  bool EndObject(SizeType) {
    if (object_keys_.empty()) return fail("unexpected object end");
    object_keys_.pop_back();
    --depth_;
    return true;
  }
  bool StartArray() {
    if (++depth_ > kMaxParseDepth) return fail("maximum nesting depth exceeded");
    return true;
  }
  bool EndArray(SizeType) {
    --depth_;
    return true;
  }
  const std::string& error() const { return error_; }

 private:
  bool fail(const std::string& message) {
    error_ = message;
    return false;
  }

  std::vector<std::unordered_set<std::string>> object_keys_;
  int depth_ = 0;
  std::string error_;
};

}  // namespace

bool parse_json(std::string_view text, JsonValue& out, std::string& error) {
  error.clear();
  if (text.size() > 64u * 1024u * 1024u) {
    error = "payload is larger than 64 MiB";
    return false;
  }
  {
    rapidjson::Reader checker;
    StrictCheckHandler handler;
    rapidjson::MemoryStream check_stream(text.data(), text.size());
    if (!checker.Parse<rapidjson::kParseIterativeFlag |
                       rapidjson::kParseFullPrecisionFlag |
                       rapidjson::kParseValidateEncodingFlag>(check_stream, handler)) {
      error = handler.error().empty()
                  ? std::string("invalid JSON: ") +
                        rapidjson::GetParseError_En(checker.GetParseErrorCode()) +
                        " at offset " + std::to_string(checker.GetErrorOffset())
                  : handler.error();
      return false;
    }
  }
  rapidjson::Document document;
  document.Parse<rapidjson::kParseIterativeFlag | rapidjson::kParseFullPrecisionFlag | rapidjson::kParseValidateEncodingFlag>(
      text.data(), text.size());
  if (document.HasParseError()) {
    error = std::string("invalid JSON: ") +
            rapidjson::GetParseError_En(document.GetParseError()) + " at offset " +
            std::to_string(document.GetErrorOffset());
    return false;
  }
  out = convert(document, 0);
  return true;
}

}  // namespace model
}  // namespace cli
}  // namespace gda