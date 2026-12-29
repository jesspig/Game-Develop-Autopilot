#include "composition/program.hpp"

#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "composition/grammar.hpp"

namespace game_develop_autopilot::composition {
namespace {

namespace grammar = ::gda::composition;
using Json = util::JsonValue;
using Bindings = std::map<std::string_view, std::size_t>;

constexpr std::size_t max_steps = 1024;
constexpr std::size_t max_bytes = 4 * 1024 * 1024;
constexpr int max_depth = 64;

void require(bool condition, const char *message) {
  if (!condition) throw RuntimeError(message);
}

void check_depth(const Json &value, int depth) {
  require(depth <= max_depth, "program exceeds nesting limit");
  if (value.IsArray()) {
    for (const auto &item : value.GetArray()) check_depth(item, depth + 1);
  } else if (value.IsObject()) {
    for (const auto &entry : value.GetObject()) check_depth(entry.second, depth + 1);
  }
}

void charge(const Json &value, std::size_t &remaining, int depth) {
  check_depth(value, depth);
  const auto bytes = value.MeasureDump().size;
  require(bytes <= remaining, "program exceeds byte limit");
  remaining -= bytes;
}

void fields(const Json &value, grammar::Names allowed) {
  require(value.IsObject(), "expected an object");
  for (const auto &entry : value.GetObject()) {
    require(grammar::contains(allowed, entry.first), "unexpected program field");
  }
}

std::string_view text(const Json &object, std::string_view key, bool optional = false) {
  const auto *value = object.Find(key);
  if (optional && !value) return {};
  require(value && value->IsString(), "expected string field");
  const auto &s = value->GetString();
  require((optional || !s.empty()) && s.find('\0') == std::string::npos, "invalid string field");
  return s;
}

void check_args(const grammar::Rule &rule, std::string_view dimension, const Json *args) {
  if (!args || args->IsNull()) {
    require(!rule.args_required, "missing call_args");
    return;
  }
  require((rule.args == grammar::Args::Array && args->IsArray()) ||
              (rule.args == grammar::Args::Object && args->IsObject()),
          "invalid call_args for verb");
  require(rule.valid_arg_count(dimension, args->Size()), "too many arguments for locator");
}

template <typename Value, typename Visit>
void references(Value &value, const Visit &visit, int depth = 3) {
  if (value.Contains("$ref")) {
    require(value.Size() == 1, "$ref must be the only field");
    visit(value, text(value, "$ref"), depth);
  } else if (value.IsObject()) {
    for (auto &entry : value.GetObject()) references(entry.second, visit, depth + 1);
  } else if (value.IsArray()) {
    for (auto &item : value.GetArray()) references(item, visit, depth + 1);
  }
}

bool preflight(const Json &step, Bindings &names, std::size_t index) {
  fields(step, {"backend", "verb", "ref", "member", "value", "call_args", "type_hint", "confirm", "flags", "as"});
  require(text(step, "backend") == "godot", "expected godot backend");
  const auto *rule = grammar::find_rule(text(step, "verb"));
  require(rule, "unknown verb");
  const auto &ref = step.At("ref");
  fields(ref, {"dimension", "value"});
  const auto dimension = text(ref, "dimension");
  const auto target = text(ref, "value");
  require(rule->accepts_ref(dimension), "invalid ref dimension for verb");
  require(rule->valid_target(dimension, target), "invalid locator value");
  if (dimension == "memory") require(names.count(target), "memory requires an earlier alias");

  const auto *confirm = step.Find("confirm");
  require(!confirm || confirm->IsBool(), "confirm must be boolean");
  if (rule->requires_confirmation(dimension)) {
    require(confirm && confirm->GetBool(), "step requires confirm");
  }
  if (const auto *flags = step.Find("flags")) {
    require(flags->IsArray() && flags->Empty(), "unsupported flags");
  }
  const auto *member = step.Find("member");
  if (member) fields(*member, {"kind", "name"});
  const auto kind = member ? text(*member, "kind", true) : std::string_view{};
  const auto name = member ? text(*member, "name", true) : std::string_view{};
  require(rule->valid_member(dimension, kind, name), "invalid member for locator");
  const auto *value = step.Find("value");
  require(rule->value_required ? value != nullptr : !value || value->IsNull(), "invalid value for verb");
  require(text(step, "type_hint", true).empty() || rule->value_required, "unexpected type_hint");
  const auto *args = step.Find("call_args");
  if (!args || !args->Contains("$ref") || rule->args == grammar::Args::None) {
    check_args(*rule, dimension, args);
  }

  bool resolve = dimension == "memory";
  for (const auto *payload : {value, args}) {
    if (!payload) continue;
    references(*payload, [&](const Json &, std::string_view alias, int) {
      require(names.count(alias), "$ref requires an earlier alias");
      resolve = true;
    });
  }
  if (step.Contains("as")) {
    const auto alias = text(step, "as");
    require(grammar::valid_alias(alias), "invalid alias");
    require(names.emplace(alias, index).second, "duplicate alias");
  }
  return resolve;
}

Json resolve_step(Json step, const Bindings &names, const Json::Array &results, std::size_t &remaining) {
  auto previous = [&](std::string_view alias) -> const Json & {
    return results.at(names.at(alias)).At("value");
  };
  auto &ref = step.At("ref");
  if (text(ref, "dimension") == "memory") {
    const auto &object = previous(text(ref, "value"));
    const auto id = text(object, "object_id");
    require(grammar::valid_object_id(id), "memory requires a valid object_id");
    charge(object.At("object_id"), remaining, 4);
    ref["dimension"] = "object-id";
    ref["value"] = std::string(id);
  }
  for (auto key : {"value", "call_args"}) {
    if (auto *payload = step.Find(key)) {
      references(*payload, [&](Json &slot, std::string_view alias, int depth) {
        const auto &source = previous(alias);
        charge(source, remaining, depth);
        slot = source;
      });
    }
  }
  check_args(*grammar::find_rule(text(step, "verb")), text(ref, "dimension"), step.Find("call_args"));
  return step;
}

std::string truncate_utf8(const std::string &text, std::size_t max_bytes) {
  if (text.size() <= max_bytes) return text;
  std::size_t cut = max_bytes;
  while (cut > 0 && (static_cast<unsigned char>(text[cut]) & 0xC0U) == 0x80U) --cut;
  return text.substr(0, cut) + "...";
}

Json failure(std::string message) {
  return Json::Object{{"ok", false}, {"error", std::move(message)}};
}

}

Json run_program(const Json &program, const std::function<Json(const Json &)> &execute) {
  Bindings names;
  std::vector<bool> resolve;
  std::size_t index = 0;
  try {
    fields(program, {"steps"});
    const auto &steps = program.At("steps").GetArray();
    require(!steps.empty() && steps.size() <= max_steps, "expected 1..1024 steps");
    std::size_t input = max_bytes;
    charge(program, input, 0);
    resolve.reserve(steps.size());
    for (const auto &step : steps) {
      resolve.push_back(preflight(step, names, index));
      ++index;
    }
  } catch (const std::exception &error) {
    return failure("preflight step " + std::to_string(index + 1) + ": " + error.what());
  }

  const auto &steps = program.At("steps").GetArray();
  Json::Array results;
  results.reserve(steps.size());
  std::size_t output = max_bytes;
  std::size_t expansion = max_bytes;
  for (index = 0; index < steps.size(); ++index) {
    const auto &step = steps[index];
    Json result;
    try {
      result = resolve[index] ? execute(resolve_step(step, names, results, expansion)) : execute(step);
      charge(result, output, steps.size() == 1 ? 0 : 2);
      const bool ok = result.At("ok").GetBool();
      require(ok ? result.Contains("value") : !text(result, "error").empty(), "invalid step result");
    } catch (const std::exception &error) {
      result = failure(truncate_utf8(error.what(), 1024));
    } catch (...) {
      result = failure("step execution failed");
    }
    if (steps.size() == 1) return result;
    results.push_back(std::move(result));
    if (!results.back().At("ok").GetBool()) {
      auto response = failure("step " + std::to_string(index + 1) + ": " + results.back().At("error").GetString());
      response["results"] = std::move(results);
      return response;
    }
  }
  Json response(Json::object_tag);
  response["ok"] = true;
  response["results"] = std::move(results);
  return response;
}

}
