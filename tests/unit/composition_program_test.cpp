#include <gtest/gtest.h>

#include <stdexcept>
#include <string>
#include <utility>

#include "composition/action_protocol.hpp"
#include "composition/program_step.hpp"
#include "composition/program_runner.hpp"
#include "composition/godot_action_catalog.hpp"
#include "composition/program.hpp"

namespace {

using game_develop_autopilot::composition::run_program;
using Json = game_develop_autopilot::util::JsonValue;

Json plan(const char *verb = "get", const char *dimension = "scene", const char *target = ".") {
  return Json::Object{{"backend", "godot"}, {"verb", verb},
                      {"ref", Json::Object{{"dimension", dimension}, {"value", target}}}};
}

Json batch(Json::Array steps) {
  Json program(Json::object_tag);
  program["steps"] = std::move(steps);
  return program;
}

Json success(Json value = nullptr) {
  Json result(Json::object_tag);
  result["ok"] = true;
  result["value"] = std::move(value);
  return result;
}

void rejected(const Json &program) {
  int calls = 0;
  const auto response = run_program(program, [&](const Json &) {
    ++calls;
    return success();
  });
  EXPECT_EQ(calls, 0);
  EXPECT_FALSE(response.At("ok").GetBool());
  EXPECT_FALSE(response.At("error").GetString().empty());
}

TEST(CompositionProgramTest, SingleStepReturnsExactResponse) {
  auto step = plan();
  step["member"] = Json::Object{{"kind", ""}, {"name", ""}};
  step["value"] = nullptr;
  step["call_args"] = nullptr;
  step["type_hint"] = "";
  step["confirm"] = false;
  step["flags"] = Json::Array{};
  const Json error = Json::Object{{"ok", false}, {"error", "unavailable"}};
  for (const auto &result : {success(42), error}) {
    EXPECT_EQ(run_program(batch({step}), [&](const Json &input) {
      EXPECT_EQ(input, step);
      return result;
    }), result);
  }
}

TEST(CompositionProgramTest, ChecksEveryConfirmationBeforeDispatch) {
  auto first = plan("delete", "scene", "Child");
  first["confirm"] = true;
  for (auto step : {plan("delete"), plan("resource", "resource", "res://x.tres"),
                    plan("get", "resource", "res://x.tres"), plan("list", "resource", "res://x.tres")}) {
    rejected(batch({first, step}));
    step["confirm"] = "true";
    rejected(batch({first, step}));
    step["confirm"] = true;
    EXPECT_TRUE(run_program(batch({first, step}), [](const Json &) { return success(); }).At("ok").GetBool());
  }
}

TEST(CompositionProgramTest, ValidatesAllShapesAndReferencesUpFront) {
  auto first = plan();
  first["as"] = "root";
  auto call = plan("call");
  call["confirm"] = true;
  call["member"] = Json::Object{{"kind", "method"}, {"name", "spawn"}};
  for (const auto &step : {first, plan("bad"), plan("get", "object-id", "0"),
                           plan("get", "memory", "missing"), plan("get", "bad"), plan("set")}) {
    rejected(batch({first, step}));
  }
  for (const auto &args : {R"({})", R"([{"$ref":7}])", R"([{"$ref":"root","extra":1}])",
                           R"([{"nested":{"$ref":"future"}}])"}) {
    call["call_args"] = Json::Parse(args);
    auto later = plan();
    later["as"] = "future";
    rejected(batch({first, call, later}));
  }
  for (const auto &field : {"backend", "member", "flags", "type_hint", "as", "unexpected"}) {
    auto step = plan();
    step[field] = 1;
    rejected(batch({first, step}));
  }
}

TEST(CompositionProgramTest, ResolvesPriorValuesAndPreservesLiteralReturnedReferences) {
  auto first = plan();
  first["as"] = "root";
  auto set = plan("set", "memory", "root");
  set["member"] = Json::Object{{"kind", "property"}, {"name", "data"}};
  set["value"] = Json::Parse(R"({"$ref":"root"})");
  set["confirm"] = true;
  set["as"] = "saved";
  auto call = plan("call", "memory", "root");
  call["member"] = Json::Object{{"kind", "method"}, {"name", "apply"}};
  call["call_args"] = Json::Parse(R"([{"field":[{"$ref":"saved"}]}])");
  call["confirm"] = true;
  const auto program = batch({first, set, call});
  const auto object = Json::Parse(R"({"object_id":"18446744073709551615","data":{"$ref":"literal"}})");
  int calls = 0;
  const auto response = run_program(program, [&](const Json &step) {
    if (++calls == 1) return success(object);
    EXPECT_EQ(step.At("ref").At("dimension").GetString(), "object-id");
    EXPECT_EQ(step.At("ref").At("value"), object.At("object_id"));
    if (calls == 2) EXPECT_EQ(step.At("value"), object);
    if (calls == 3) EXPECT_EQ(step.At("call_args"), Json::Parse(R"([{"field":[false]}])"));
    return success(false);
  });
  EXPECT_TRUE(response.At("ok").GetBool());
  EXPECT_EQ(response.At("results").Size(), 3u);
  EXPECT_EQ(program, batch({first, set, call}));
}

TEST(CompositionProgramTest, StopsAtFirstFailureAndKeepsPartialResults) {
  for (const auto &failed : {Json::Parse(R"({"ok":false,"error":"denied"})"), Json(),
                             Json::Parse(R"({"ok":true})")}) {
    int calls = 0;
    const auto response = run_program(batch({plan(), plan("tree"), plan("list")}), [&](const Json &) {
      return ++calls == 1 ? success() : failed;
    });
    EXPECT_EQ(calls, 2);
    EXPECT_FALSE(response.At("ok").GetBool());
    EXPECT_EQ(response.At("results").Size(), 2u);
  }
  const auto thrown = run_program(batch({plan()}), [](const Json &) -> Json { throw std::runtime_error("failed"); });
  EXPECT_FALSE(thrown.At("ok").GetBool());
}

TEST(CompositionProgramTest, RejectsInvalidMemoryAndExcessiveExpansionBeforeSecondCall) {
  auto first = plan();
  first["as"] = "item";
  for (const auto &value : {Json(), Json::Parse(R"({"object_id":"-1"})"), Json::Parse(R"({"object_id":1})")}) {
    int calls = 0;
    const auto result = run_program(batch({first, plan("get", "memory", "item")}), [&](const Json &) {
      ++calls;
      return success(value);
    });
    EXPECT_FALSE(result.At("ok").GetBool());
    EXPECT_EQ(calls, 1);
  }
  auto tree = plan("tree");
  tree["call_args"] = Json::Parse(R"({"a":{"$ref":"item"},"b":{"$ref":"item"}})");
  int calls = 0;
  const auto result = run_program(batch({first, tree}), [&](const Json &) {
    ++calls;
    return success(std::string(2 * 1024 * 1024, 'x'));
  });
  EXPECT_FALSE(result.At("ok").GetBool());
  EXPECT_EQ(calls, 1);
}

TEST(CompositionProgramTest, ChecksRuntimeIdsAndManagedArgumentsBeforeAndAfterResolution) {
  rejected(batch({plan("get", "runtime", "0")}));
  auto runtime = plan("exec", "runtime", "2147483648");
  runtime["confirm"] = true;
  runtime["call_args"] = Json::Object{};
  rejected(batch({runtime}));
  auto first = plan();
  first["as"] = "args";
  auto call = plan("call", "managed", "Player");
  call["confirm"] = true;
  call["member"] = Json::Object{{"kind", "method"}, {"name", "Move"}};
  call["call_args"] = Json::Array(17, 1);
  rejected(batch({first, call}));
  call["call_args"] = Json::Object{{"$ref", "args"}};
  for (const int count : {16, 17}) {
    int calls = 0;
    const auto response = run_program(batch({first, call}), [&](const Json &) {
      ++calls;
      return success(Json::Array(count, 1));
    });
    EXPECT_EQ(response.At("ok").GetBool(), count == 16);
    EXPECT_EQ(calls, count == 16 ? 2 : 1);
  }
}

TEST(CompositionProgramTest, EnforcesEnvelopeAndInputLimits) {
  rejected(nullptr);
  rejected(batch({}));
  rejected(batch(Json::Array(1025, plan())));
  auto step = plan("tree");
  step["call_args"] = Json::Object{{"x", std::string(4 * 1024 * 1024, 'x')}};
  rejected(batch({step}));
  Json deep;
  for (int i = 0; i < 65; ++i) deep = Json::Object{{"next", deep}};
  step["call_args"] = std::move(deep);
  rejected(batch({step}));
}

bool valid_utf8(const std::string &text) {
  for (std::size_t i = 0; i < text.size();) {
    const unsigned char c = static_cast<unsigned char>(text[i]);
    std::size_t length = 1;
    if (c >= 0xF0 && c <= 0xF4) length = 4;
    else if (c >= 0xE0 && c <= 0xEF) length = 3;
    else if (c >= 0xC2 && c <= 0xDF) length = 2;
    else if (c >= 0x80) return false;
    if (i + length > text.size()) return false;
    for (std::size_t j = 1; j < length; ++j) {
      if ((static_cast<unsigned char>(text[i + j]) & 0xC0U) != 0x80U) return false;
    }
    i += length;
  }
  return true;
}

TEST(CompositionProgramTest, ExceptionTruncationPreservesUtf8Boundary) {
  const std::string prefix(1022, 'a');
  const std::string message = prefix + "\xE4\xB8\xAD" + std::string(64, 'b');
  const auto response = run_program(batch({plan()}), [&](const Json &) -> Json {
    throw std::runtime_error(message);
  });
  EXPECT_FALSE(response.At("ok").GetBool());
  const std::string error = response.At("error").GetString();
  EXPECT_EQ(prefix + "...", error);
  EXPECT_TRUE(valid_utf8(error));
  EXPECT_NO_THROW(Json::Parse(response.Dump()));
}

TEST(ActionCatalogTest, ParsesCompleteSelfReportedCatalog) {
  const std::string text = R"json({
    "surface": "actions",
    "protocol_version": 1,
    "instance_id": "godot-editor-7f3a",
    "backend": "godot",
    "confirmation_default": "required",
    "sensitive_dimensions": ["resource"],
    "actions": [
      {
        "name": "Get",
        "description": "Read a property",
        "read_only": true,
        "dimensions": [{
          "name": "node_property",
          "description": "Scene node property",
          "target_required": true,
          "input_schema": {"type": "object", "properties": {"property": {"type": "string"}}, "required": ["property"]}
        }],
        "input_schema": {"type": "object", "properties": {}, "additionalProperties": false}
      },
      {
        "name": "Set",
        "description": "Write a property",
        "read_only": false,
        "confirmation": "required",
        "default_dimension": "node_property",
        "dimensions": [{
          "name": "node_property",
          "description": "Scene node property",
          "target_required": true,
          "input_schema": {"type": "object", "properties": {"value": {"type": "string"}}, "required": ["value"]}
        }],
        "input_schema": {"type": "object", "properties": {}, "additionalProperties": false}
      }
    ]
  })json";
  game_develop_autopilot::composition::actions::Catalog catalog;
  std::string error;
  ASSERT_TRUE(game_develop_autopilot::composition::actions::parse_catalog(Json::Parse(text), catalog, error)) << error;
  EXPECT_EQ(catalog.protocol_version, 1);
  EXPECT_EQ(catalog.instance_id, "godot-editor-7f3a");
  EXPECT_EQ(catalog.backend, "godot");
  EXPECT_EQ(catalog.confirmation_default, "required");
  ASSERT_EQ(catalog.sensitive_dimensions.size(), 1u);
  EXPECT_EQ(catalog.sensitive_dimensions.front(), "resource");
  ASSERT_EQ(catalog.actions.size(), 2u);
  EXPECT_EQ(catalog.actions[0].name, "Get");
  EXPECT_TRUE(catalog.actions[0].read_only);
  ASSERT_EQ(catalog.actions[0].dimensions.size(), 1u);
  EXPECT_TRUE(catalog.actions[0].dimensions[0].target_required);
  EXPECT_EQ(catalog.actions[1].name, "Set");
  EXPECT_FALSE(catalog.actions[1].read_only);
  EXPECT_EQ(catalog.actions[1].confirmation, "required");
  EXPECT_EQ(catalog.actions[1].default_dimension, "node_property");
}

TEST(ActionCatalogTest, RejectsUnknownFieldsAndBrokenBindings) {
  using game_develop_autopilot::composition::actions::parse_catalog;
  const std::string base_text = R"json({
    "surface": "actions", "protocol_version": 1, "instance_id": "inst-1",
    "backend": "godot", "confirmation_default": "required",
    "sensitive_dimensions": [], "actions": [{
      "name": "Get", "description": "Read", "read_only": true,
      "dimensions": [{"name": "node", "description": "Node",
        "target_required": true,
        "input_schema": {"type": "object", "properties": {}, "additionalProperties": false}}],
      "input_schema": {"type": "object", "properties": {}, "additionalProperties": false}
    }]
  })json";
  const Json original = Json::Parse(base_text);
  game_develop_autopilot::composition::actions::Catalog catalog;
  std::string error;
  ASSERT_TRUE(parse_catalog(original, catalog, error)) << error;

  for (const char *forbidden : {"verbs", "dimensions", "object_model", "translation_map"}) {
    Json bad = original;
    bad[forbidden] = Json::Array{};
    EXPECT_FALSE(parse_catalog(bad, catalog, error)) << forbidden;
  }
  Json wrong_surface = original;
  wrong_surface["surface"] = "verbs";
  EXPECT_FALSE(parse_catalog(wrong_surface, catalog, error));
  Json wrong_version = original;
  wrong_version["protocol_version"] = 2;
  EXPECT_FALSE(parse_catalog(wrong_version, catalog, error));
  Json empty_actions = original;
  empty_actions["actions"] = Json::Array{};
  EXPECT_FALSE(parse_catalog(empty_actions, catalog, error));
  Json bad_default = original;
  bad_default["actions"].GetArray()[0]["default_dimension"] = "missing";
  EXPECT_FALSE(parse_catalog(bad_default, catalog, error));
  Json duplicate_dimension = original;
  duplicate_dimension["actions"].GetArray()[0]["dimensions"].PushBack(
      duplicate_dimension["actions"].GetArray()[0]["dimensions"].GetArray()[0]);
  EXPECT_FALSE(parse_catalog(duplicate_dimension, catalog, error));
}

TEST(ActionSchemaTest, ValidatesAllAllowedKeywords) {
  using game_develop_autopilot::composition::actions::validate_args;
  using game_develop_autopilot::composition::actions::validate_schema;
  const std::string text = R"json({
    "type": "object",
    "required": ["name", "count"],
    "properties": {
      "name": {"type": "string", "minLength": 2, "maxLength": 6, "pattern": "^[a-z]+$"},
      "count": {"type": "integer", "minimum": 1, "maximum": 10},
      "mode": {"type": "string", "enum": ["fast", "safe"]},
      "tags": {"type": "array", "items": {"type": "string"}},
      "nested": {"type": "object", "properties": {"flag": {"type": "boolean"}}, "additionalProperties": false}
    },
    "additionalProperties": false
  })json";
  const Json schema = Json::Parse(text);
  std::string error;
  ASSERT_TRUE(validate_schema(schema, error)) << error;
  const Json valid = Json::Parse(R"json({
    "name": "abc", "count": 3, "mode": "safe", "tags": ["a"], "nested": {"flag": true}
  })json");
  EXPECT_TRUE(validate_args(schema, valid, error)) << error;
  const std::vector<std::string> invalid = {
      R"json({"count": 3})json",
      R"json({"name": "abc", "count": 3, "extra": 1})json",
      R"json({"name": "A", "count": 3})json",
      R"json({"name": "abc", "count": 11})json",
      R"json({"name": "abc", "count": 3, "mode": "other"})json",
      R"json({"name": "abc", "count": 3, "tags": [1]})json",
      R"json({"name": "abc", "count": 3, "nested": {"flag": true, "x": 1}})json",
      R"json({"name": 123, "count": 3})json"};
  for (const auto &sample : invalid) {
    EXPECT_FALSE(validate_args(schema, Json::Parse(sample), error)) << sample;
  }
}

TEST(ActionSchemaTest, RejectsForbiddenKeywordsAndBrokenSchema) {
  using game_develop_autopilot::composition::actions::validate_schema;
  std::string error;
  for (const char *forbidden : {"oneOf", "anyOf", "allOf", "not", "$ref", "format", "const"}) {
    Json schema = Json::Object{{"type", "string"}};
    schema[forbidden] = Json::Array{};
    EXPECT_FALSE(validate_schema(schema, error)) << forbidden;
  }
  EXPECT_FALSE(validate_schema(Json::Parse(R"json({"type": "integer", "minimum": 5, "maximum": 2})json"), error));
  EXPECT_FALSE(validate_schema(Json::Parse(R"json({"type": "object", "required": ["missing"]})json"), error));
  EXPECT_FALSE(validate_schema(Json::Parse(R"json({"type": "string", "pattern": "(?=x)"})json"), error));
  EXPECT_FALSE(validate_schema(Json::Parse(R"json({"type": "object", "additionalProperties": "false"})json"), error));
  Json bad_catalog = Json::Parse(R"json({
    "surface": "actions", "protocol_version": 1, "instance_id": "inst-1",
    "backend": "godot", "confirmation_default": "required", "sensitive_dimensions": [],
    "actions": [{"name": "Get", "description": "Read", "read_only": true,
      "input_schema": {"type": "object", "properties": {}, "additionalProperties": false},
      "dimensions": [{"name": "node", "description": "Node", "target_required": true,
        "input_schema": {"type": "object", "oneOf": []}}]}]
  })json");
  game_develop_autopilot::composition::actions::Catalog catalog;
  EXPECT_FALSE(game_develop_autopilot::composition::actions::parse_catalog(bad_catalog, catalog, error));
}


TEST(ActionBindingTest, RejectsFourCatalogErrorClasses) {
  using namespace game_develop_autopilot::composition::actions;
  const std::string text = R"json({
    "surface": "actions", "protocol_version": 1, "instance_id": "inst-1",
    "backend": "godot", "confirmation_default": "required", "sensitive_dimensions": [],
    "actions": [
      {"name": "Get", "description": "Read", "read_only": true,
       "input_schema": {"type": "object", "properties": {}, "additionalProperties": false},
       "dimensions": [{"name": "node_property", "description": "Node", "target_required": true,
         "input_schema": {"type": "object", "properties": {"property": {"type": "string"}},
                          "required": ["property"], "additionalProperties": false}}]},
      {"name": "Set", "description": "Write", "read_only": false,
       "default_dimension": "node_property",
       "input_schema": {"type": "object", "properties": {"mode": {"type": "string"}},
                        "additionalProperties": false},
       "dimensions": [{"name": "node_property", "description": "Node", "target_required": true,
         "input_schema": {"type": "object", "properties": {"value": {"type": "string"}},
                          "required": ["value"], "additionalProperties": false}}]}
    ]
  })json";
  Catalog catalog;
  std::string error;
  ASSERT_TRUE(parse_catalog(Json::Parse(text), catalog, error)) << error;
  Binding binding;
  EXPECT_EQ(resolve_binding(catalog, "unity", "Get", "node_property", binding, error), 24);
  EXPECT_EQ(resolve_binding(catalog, "godot", "Pick", "node_property", binding, error), 21);
  EXPECT_EQ(resolve_binding(catalog, "godot", "Get", "missing", binding, error), 22);
  EXPECT_EQ(resolve_binding(catalog, "godot", "Set", "", binding, error), 0);
  EXPECT_EQ(binding.dimension->name, "node_property");
}

TEST(ActionBindingTest, ValidatesMergedArgumentsAndTarget) {
  using namespace game_develop_autopilot::composition::actions;
  const std::string text = R"json({
    "surface": "actions", "protocol_version": 1, "instance_id": "inst-1",
    "backend": "godot", "confirmation_default": "required", "sensitive_dimensions": [],
    "actions": [{"name": "Set", "description": "Write", "read_only": false,
      "input_schema": {"type": "object", "properties": {"mode": {"type": "string", "enum": ["a", "b"]}},
                       "required": ["mode"], "additionalProperties": false},
      "dimensions": [{"name": "node_property", "description": "Node", "target_required": true,
        "input_schema": {"type": "object", "properties": {"value": {"type": "string"}},
                         "required": ["value"], "additionalProperties": false}}]}]
  })json";
  Catalog catalog;
  std::string error;
  ASSERT_TRUE(parse_catalog(Json::Parse(text), catalog, error)) << error;
  Binding binding;
  const Json valid = Json::Parse(R"json({"action": "Set", "dimension": "node_property",
    "target": "Root/Player", "args": {"mode": "a", "value": "1"}})json");
  EXPECT_EQ(validate_step(catalog, "godot", valid, binding, error), 0) << error;
  const Json no_target = Json::Parse(R"json({"action": "Set", "args": {"mode": "a", "value": "1"}})json");
  EXPECT_EQ(validate_step(catalog, "godot", no_target, binding, error), 23);
  const Json missing_required = Json::Parse(R"json({"action": "Set", "target": "Root/Player",
    "args": {"mode": "a"}})json");
  EXPECT_EQ(validate_step(catalog, "godot", missing_required, binding, error), 23);
  const Json extra_arg = Json::Parse(R"json({"action": "Set", "target": "Root/Player",
    "args": {"mode": "a", "value": "1", "unknown": true}})json");
  EXPECT_EQ(validate_step(catalog, "godot", extra_arg, binding, error), 23);
  const Json bad_enum = Json::Parse(R"json({"action": "Set", "target": "Root/Player",
    "args": {"mode": "c", "value": "1"}})json");
  EXPECT_EQ(validate_step(catalog, "godot", bad_enum, binding, error), 23);
}
}
TEST(ActionConfirmationTest, AppliesFiveDeterministicRules) {
  using namespace game_develop_autopilot::composition::actions;
  const std::string text = R"json({
    "surface": "actions", "protocol_version": 1, "instance_id": "inst-1",
    "backend": "godot", "confirmation_default": "optional",
    "sensitive_dimensions": ["secret"],
    "actions": [
      {"name": "Read", "description": "Read", "read_only": true,
       "input_schema": {"type": "object", "properties": {}, "additionalProperties": false},
       "dimensions": [
         {"name": "plain", "description": "Plain", "target_required": false,
          "input_schema": {"type": "object", "properties": {}, "additionalProperties": false}},
         {"name": "secret", "description": "Secret", "target_required": false,
          "input_schema": {"type": "object", "properties": {}, "additionalProperties": false}},
         {"name": "guarded", "description": "Guarded", "confirmation": "required",
          "target_required": false,
          "input_schema": {"type": "object", "properties": {}, "additionalProperties": false}}]},
      {"name": "Write", "description": "Write", "read_only": false,
       "input_schema": {"type": "object", "properties": {}, "additionalProperties": false},
       "dimensions": [{"name": "plain", "description": "Plain", "target_required": false,
         "input_schema": {"type": "object", "properties": {}, "additionalProperties": false}}]}]
  })json";
  Catalog catalog;
  std::string error;
  ASSERT_TRUE(parse_catalog(Json::Parse(text), catalog, error)) << error;
  Binding binding;
  const Json plain = Json::Parse(R"json({"action": "Read", "dimension": "plain"})json");
  const Json secret = Json::Parse(R"json({"action": "Read", "dimension": "secret"})json");
  const Json guarded = Json::Parse(R"json({"action": "Read", "dimension": "guarded"})json");
  const Json write = Json::Parse(R"json({"action": "Write"})json");
  ASSERT_EQ(validate_step(catalog, "godot", plain, binding, error), 0) << error;
  EXPECT_FALSE(needs_confirmation(catalog, binding));
  EXPECT_EQ(cli_gate_code(catalog, "godot", plain, binding, error), 0);
  EXPECT_EQ(backend_gate_code(catalog, "godot", plain, binding, error), 0);
  ASSERT_EQ(validate_step(catalog, "godot", secret, binding, error), 0) << error;
  EXPECT_TRUE(needs_confirmation(catalog, binding));
  EXPECT_EQ(cli_gate_code(catalog, "godot", secret, binding, error), 4);
  EXPECT_EQ(backend_gate_code(catalog, "godot", secret, binding, error), 13);
  ASSERT_EQ(validate_step(catalog, "godot", guarded, binding, error), 0) << error;
  EXPECT_TRUE(needs_confirmation(catalog, binding));
  ASSERT_EQ(validate_step(catalog, "godot", write, binding, error), 0) << error;
  EXPECT_TRUE(needs_confirmation(catalog, binding));
  const Json granted = Json::Parse(R"json({"action": "Write", "confirm": true})json");
  EXPECT_TRUE(needs_confirmation(catalog, binding));
  EXPECT_EQ(cli_gate_code(catalog, "godot", granted, binding, error), 0);
  EXPECT_EQ(backend_gate_code(catalog, "godot", granted, binding, error), 0);
  Catalog strict;
  std::string strict_text = text;
  strict_text.replace(strict_text.find("\"optional\""), 10, "\"required\"");
  ASSERT_TRUE(parse_catalog(Json::Parse(strict_text), strict, error)) << error;
  ASSERT_EQ(validate_step(strict, "godot", plain, binding, error), 0) << error;
  EXPECT_TRUE(needs_confirmation(strict, binding));
  EXPECT_EQ(cli_gate_code(strict, "godot", plain, binding, error), 4);
}

TEST(ActionConfirmationTest, RejectsOverridesAndKeepsPriority) {
  using namespace game_develop_autopilot::composition::actions;
  const std::string text = R"json({
    "surface": "actions", "protocol_version": 1, "instance_id": "inst-1",
    "backend": "godot", "confirmation_default": "optional",
    "sensitive_dimensions": [],
    "actions": [
      {"name": "Read", "description": "Read", "read_only": true,
       "input_schema": {"type": "object", "properties": {}, "additionalProperties": false},
       "dimensions": [{"name": "plain", "description": "Plain", "target_required": false,
         "input_schema": {"type": "object", "properties": {}, "additionalProperties": false}}]},
      {"name": "Write", "description": "Write", "read_only": false,
       "input_schema": {"type": "object", "properties": {}, "additionalProperties": false},
       "dimensions": [{"name": "plain", "description": "Plain", "target_required": false,
         "input_schema": {"type": "object", "properties": {}, "additionalProperties": false}}]}]
  })json";
  Catalog catalog;
  std::string error;
  ASSERT_TRUE(parse_catalog(Json::Parse(text), catalog, error)) << error;
  Binding binding;
  const Json forged = Json::Parse(R"json({"action": "Write", "confirm": false,
    "flags": ["confirm=true"], "extensions": {"confirm": true},
    "needs_confirm": false})json");
  EXPECT_EQ(cli_gate_code(catalog, "godot", forged, binding, error), 4);
  EXPECT_EQ(backend_gate_code(catalog, "godot", forged, binding, error), 13);
  EXPECT_EQ(cli_gate_code(catalog, "godot", forged, binding, error, true), 11);
  EXPECT_EQ(backend_gate_code(catalog, "godot", forged, binding, error, true), 11);
  const Json unknown = Json::Parse(R"json({"action": "Missing"})json");
  EXPECT_EQ(cli_gate_code(catalog, "godot", unknown, binding, error), 21);
  EXPECT_EQ(backend_gate_code(catalog, "godot", unknown, binding, error), 21);
  const Json read = Json::Parse(R"json({"action": "Read"})json");
  EXPECT_EQ(backend_gate_code(catalog, "godot", read, binding, error, true), 0);
  const Json granted = Json::Parse(R"json({"action": "Write", "confirm": true})json");
  EXPECT_EQ(backend_gate_code(catalog, "godot", granted, binding, error, true), 11);
}

TEST(ActionCatalogTest, RegistersSensitiveDimensionsOnParse) {
  using namespace game_develop_autopilot::composition::actions;
  const std::string text = R"json({
    "surface": "actions", "protocol_version": 1, "instance_id": "inst-1",
    "backend": "godot", "confirmation_default": "required",
    "sensitive_dimensions": ["vault_pin"],
    "actions": [{"name": "Read", "description": "Read", "read_only": true,
      "input_schema": {"type": "object", "properties": {}, "additionalProperties": false},
      "dimensions": [{"name": "plain", "description": "Plain", "target_required": false,
        "input_schema": {"type": "object", "properties": {}, "additionalProperties": false}}]}]
  })json";
  Catalog catalog;
  std::string error;
  ASSERT_TRUE(parse_catalog(Json::Parse(text), catalog, error)) << error;
  EXPECT_TRUE(game_develop_autopilot::sanitize_policy::is_sensitive_key("vault_pin"));
  const Json payload = Json::Parse(R"json({"vault_pin":"hidden-pin","name":"kept"})json");
  const auto redacted = game_develop_autopilot::sanitize_policy::redact_sensitive_values(payload);
  EXPECT_TRUE(redacted.redacted);
  EXPECT_EQ(redacted.value.Dump().find("hidden-pin"), std::string::npos);
  game_develop_autopilot::sanitize_policy::clear_sensitive_dimensions();
}

TEST(ProgramStepGrammarTest, AcceptsAllEightAllowedFields) {
  using namespace game_develop_autopilot::composition;
  const std::string text = R"json({
    "v": 1, "backend": "godot",
    "memory": [{"as": "MEM", "from": "POS"}],
    "steps": [
      {"action": "Get", "dimension": "node_property", "target": "Root/Player",
       "args": {"property": "position"}, "as": "POS"},
      {"action": "Set", "dimension": "node_property", "target": "Root/Enemy",
       "args": {"property": "position", "value": {"$ref": "POS"}},
       "confirm": true, "as": "OUT", "flags": ["fast", "dry-run"], "backend": "godot"}
    ]
  })json";
  program::ParsedProgram parsed;
  std::string error;
  ASSERT_EQ(program::parse_program(Json::Parse(text), parsed, error), 0) << error;
  EXPECT_EQ(parsed.root.v, 1);
  EXPECT_EQ(parsed.root.backend, "godot");
  ASSERT_EQ(parsed.root.memory.size(), 1u);
  EXPECT_EQ(parsed.root.memory.front().as_name, "MEM");
  EXPECT_EQ(parsed.root.memory.front().from, "POS");
  ASSERT_EQ(parsed.steps.size(), 2u);
  EXPECT_EQ(parsed.steps[0].action, "Get");
  EXPECT_EQ(parsed.steps[0].dimension, "node_property");
  EXPECT_EQ(parsed.steps[0].target, "Root/Player");
  EXPECT_EQ(parsed.steps[0].as_name, "POS");
  EXPECT_FALSE(parsed.steps[0].confirm);
  EXPECT_EQ(parsed.steps[1].action, "Set");
  EXPECT_TRUE(parsed.steps[1].confirm);
  EXPECT_EQ(parsed.steps[1].as_name, "OUT");
  ASSERT_EQ(parsed.steps[1].flags.size(), 2u);
  EXPECT_EQ(parsed.steps[1].flags[1], "dry-run");
  EXPECT_EQ(parsed.steps[1].backend, "godot");
}

TEST(ProgramStepGrammarTest, RejectsLegacyFieldsAndInvalidConstraints) {
  using namespace game_develop_autopilot::composition;
  const char *const legacy[] = {"verb", "ref", "member", "value", "call_args",
                                "type_hint", "object_ref", "managed", "list_kind",
                                "runtime_op"};
  for (const char *field : legacy) {
    Json step = Json::Object{{"action", "Get"}};
    step[field] = Json(1);
    Json program = Json::Object{{"v", 1}, {"backend", "godot"},
                                {"steps", Json::Array{step}}};
    program::ParsedProgram parsed;
    std::string error;
    EXPECT_EQ(program::parse_program(program, parsed, error), 23) << field;
  }
  const std::string bad_alias = R"json({"v":1,"backend":"godot",
    "steps":[{"action":"Get","as":"bad alias"}]})json";
  program::ParsedProgram parsed;
  std::string error;
  EXPECT_EQ(program::parse_program(Json::Parse(bad_alias), parsed, error), 23);
  const std::string bad_flag = R"json({"v":1,"backend":"godot",
    "steps":[{"action":"Get","flags":["ok","bad flag"]}]})json";
  EXPECT_EQ(program::parse_program(Json::Parse(bad_flag), parsed, error), 23);
  const std::string duplicate_alias = R"json({"v":1,"backend":"godot",
    "steps":[{"action":"Get","as":"A"},{"action":"Get","as":"A"}]})json";
  EXPECT_EQ(program::parse_program(Json::Parse(duplicate_alias), parsed, error), 23);
  const std::string backend_mismatch = R"json({"v":1,"backend":"godot",
    "steps":[{"action":"Get","backend":"unity"}]})json";
  EXPECT_EQ(program::parse_program(Json::Parse(backend_mismatch), parsed, error), 24);
  const std::string bad_version = R"json({"v":2,"backend":"godot",
    "steps":[{"action":"Get"}]})json";
  EXPECT_EQ(program::parse_program(Json::Parse(bad_version), parsed, error), 23);
  const std::string empty_steps = R"json({"v":1,"backend":"godot","steps":[]})json";
  EXPECT_EQ(program::parse_program(Json::Parse(empty_steps), parsed, error), 23);
  const std::string bad_memory = R"json({"v":1,"backend":"godot",
    "memory":[{"as":"MEM","from":"bad from"}],"steps":[{"action":"Get"}]})json";
  EXPECT_EQ(program::parse_program(Json::Parse(bad_memory), parsed, error), 23);
  const std::string extra_root = R"json({"v":1,"backend":"godot","engine":"godot",
    "steps":[{"action":"Get"}]})json";
  EXPECT_EQ(program::parse_program(Json::Parse(extra_root), parsed, error), 23);
}

TEST(ProgramRunnerTest, RunsCatalogStepsAndStopsAtFirstFailure) {
  using namespace game_develop_autopilot::composition;
  const std::string catalog_text = R"json({
    "surface": "actions", "protocol_version": 1, "instance_id": "inst-1",
    "backend": "godot", "confirmation_default": "optional", "sensitive_dimensions": [],
    "actions": [
      {"name": "Read", "description": "Read", "read_only": true,
       "input_schema": {"type": "object", "properties": {}, "additionalProperties": false},
       "dimensions": [{"name": "plain", "description": "Plain", "target_required": false,
         "input_schema": {"type": "object", "properties": {}, "additionalProperties": false}}]},
      {"name": "Write", "description": "Write", "read_only": false,
       "input_schema": {"type": "object", "properties": {}, "additionalProperties": false},
       "dimensions": [{"name": "plain", "description": "Plain", "target_required": false,
         "input_schema": {"type": "object", "properties": {}, "additionalProperties": false}}]}]
  })json";
  actions::Catalog catalog;
  std::string error;
  ASSERT_TRUE(actions::parse_catalog(Json::Parse(catalog_text), catalog, error)) << error;
  runner::RunOptions options;
  options.catalog = &catalog;
  options.traceparent = std::string(55, '0');
  int calls = 0;
  const auto executor = [&](const std::string &, const std::string &,
                            const std::string &, const Json &,
                            const std::vector<std::string> &) {
    ++calls;
    runner::StepOutcome outcome;
    if (calls == 2) {
      outcome.error_code = 1;
      outcome.error_message = "boom";
    } else {
      outcome.data = Json::Object{{"value", "ok"}};
    }
    return outcome;
  };
  Json first = Json::Object{{"action", "Read"}, {"as", "A"}};
  Json second = Json::Object{{"action", "Write"}, {"confirm", true}, {"as", "B"}};
  Json third = Json::Object{{"action", "Read"}, {"as", "C"}};
  Json program = Json::Object{{"v", 1}, {"backend", "godot"},
                              {"steps", Json::Array{first, second, third}}};
  const auto result = runner::run(program, options, executor);
  EXPECT_EQ(calls, 2);
  EXPECT_EQ(result.completed_steps, 1u);
  EXPECT_EQ(result.error_code, 1);
  EXPECT_EQ(result.status, "error");
  EXPECT_NE(result.error_message.find("step 1"), std::string::npos);
  ASSERT_EQ(result.results.Size(), 2u);
  EXPECT_EQ(result.results[0]["status"], Json("ok"));
  EXPECT_EQ(result.results[1]["status"], Json("error"));
  EXPECT_EQ(result.results[1]["error_code"], Json(1));
  EXPECT_EQ(result.results[1]["trace"]["traceparent"], Json(options.traceparent));
  EXPECT_EQ(result.results[1]["dimension"], Json("plain"));
  EXPECT_EQ(result.data_by_alias.Size(), 1u);
}

TEST(ProgramRunnerTest, EnforcesSizeDepthAndAliasLimits) {
  using namespace game_develop_autopilot::composition;
  const std::string catalog_text = R"json({
    "surface": "actions", "protocol_version": 1, "instance_id": "inst-1",
    "backend": "godot", "confirmation_default": "optional", "sensitive_dimensions": [],
    "actions": [{"name": "Read", "description": "Read", "read_only": true,
      "input_schema": {"type": "object", "properties": {}, "additionalProperties": false},
      "dimensions": [{"name": "plain", "description": "Plain", "target_required": false,
        "input_schema": {"type": "object", "properties": {}, "additionalProperties": false}}]}]
  })json";
  actions::Catalog catalog;
  std::string error;
  ASSERT_TRUE(actions::parse_catalog(Json::Parse(catalog_text), catalog, error)) << error;
  runner::RunOptions options;
  options.catalog = &catalog;
  options.traceparent = std::string(55, '0');
  int calls = 0;
  const auto executor = [&](const std::string &, const std::string &,
                            const std::string &, const Json &,
                            const std::vector<std::string> &) {
    ++calls;
    runner::StepOutcome outcome;
    outcome.data = Json::Object{{"value", "ok"}};
    return outcome;
  };
  const Json read = Json::Object{{"action", "Read"}};
  const Json zero = Json::Object{{"v", 1}, {"backend", "godot"}, {"steps", Json::Array{}}};
  EXPECT_EQ(runner::run(zero, options, executor).error_code, 23);
  Json::Array too_many;
  for (std::size_t i = 0; i < 1025; ++i) too_many.push_back(read);
  const Json over_steps = Json::Object{{"v", 1}, {"backend", "godot"}, {"steps", std::move(too_many)}};
  EXPECT_EQ(runner::run(over_steps, options, executor).error_code, 23);
  const Json huge = Json::Object{{"action", "Read"}, {"args",
    Json::Object{{"blob", Json(std::string(runner::kMaxProgramBytes + 16, 'x'))}}}};
  const Json over_bytes = Json::Object{{"v", 1}, {"backend", "godot"},
                                       {"steps", Json::Array{huge}}};
  EXPECT_EQ(runner::run(over_bytes, options, executor).error_code, 23);
  Json nested = Json("leaf");
  for (int i = 0; i < 64; ++i) nested = Json::Object{{"n", nested}};
  const Json deep_step = Json::Object{{"action", "Read"}, {"args",
    Json::Object{{"n", nested}}}};
  const Json deep = Json::Object{{"v", 1}, {"backend", "godot"},
                                 {"steps", Json::Array{deep_step}}};
  EXPECT_EQ(runner::run(deep, options, executor).error_code, 23);
  Json::Array memories;
  for (std::size_t i = 0; i < 1025; ++i) memories.push_back(Json::Object{{"as", "M" + std::to_string(i)},
                                                                          {"from", "A"}});
  const Json many_aliases = Json::Object{{"v", 1}, {"backend", "godot"},
                                         {"memory", std::move(memories)},
                                         {"steps", Json::Array{read}}};
  EXPECT_EQ(runner::run(many_aliases, options, executor).error_code, 23);
  EXPECT_EQ(calls, 0);
}

TEST(ProgramRunnerTest, ChecksCatalogExportAndConfirmationBeforeExecution) {
  using namespace game_develop_autopilot::composition;
  const std::string catalog_text = R"json({
    "surface": "actions", "protocol_version": 1, "instance_id": "inst-1",
    "backend": "godot", "confirmation_default": "optional", "sensitive_dimensions": [],
    "actions": [
      {"name": "Read", "description": "Read", "read_only": true,
       "input_schema": {"type": "object", "properties": {}, "additionalProperties": false},
       "dimensions": [{"name": "plain", "description": "Plain", "target_required": false,
         "input_schema": {"type": "object", "properties": {}, "additionalProperties": false}}]},
      {"name": "Write", "description": "Write", "read_only": false,
       "input_schema": {"type": "object", "properties": {}, "additionalProperties": false},
       "dimensions": [{"name": "plain", "description": "Plain", "target_required": false,
         "input_schema": {"type": "object", "properties": {}, "additionalProperties": false}}]}]
  })json";
  actions::Catalog catalog;
  std::string error;
  ASSERT_TRUE(actions::parse_catalog(Json::Parse(catalog_text), catalog, error)) << error;
  runner::RunOptions options;
  options.catalog = &catalog;
  options.traceparent = std::string(55, '0');
  int calls = 0;
  const auto executor = [&](const std::string &, const std::string &,
                            const std::string &, const Json &,
                            const std::vector<std::string> &) {
    ++calls;
    runner::StepOutcome outcome;
    outcome.data = Json::Object{{"value", "ok"}};
    return outcome;
  };
  const Json unknown = Json::Object{{"action", "Missing"}};
  const Json unconfirmed = Json::Object{{"action", "Write"}};
  const Json unconfirmed_write = Json::Object{{"action", "Write"}};
  const Json write = Json::Object{{"action", "Write"}, {"confirm", true}};
  const Json program_unknown = Json::Object{{"v", 1}, {"backend", "godot"},
                                            {"steps", Json::Array{unconfirmed, unknown}}};
  EXPECT_EQ(runner::run(program_unknown, options, executor).error_code, 21);
  const Json program_write = Json::Object{{"v", 1}, {"backend", "godot"},
                                          {"steps", Json::Array{write}}};
  const Json program_unconfirmed = Json::Object{{"v", 1}, {"backend", "godot"},
                                                {"steps", Json::Array{unconfirmed_write}}};
  EXPECT_EQ(runner::run(program_unconfirmed, options, executor).error_code, 13);
  options.exporting = true;
  EXPECT_EQ(runner::run(program_write, options, executor).error_code, 11);
  options.exporting = false;
  EXPECT_EQ(runner::run(program_write, options, executor).error_code, 0);
  EXPECT_EQ(calls, 1);
}

TEST(GodotCatalogTest, SelfReportedCatalogIsValidAndCoversNativeCapabilities) {
  using namespace game_develop_autopilot::composition;
  const auto doc = godot_action_catalog("godot-editor");
  actions::Catalog catalog;
  std::string error;
  ASSERT_TRUE(actions::parse_catalog(doc, catalog, error)) << error;
  EXPECT_EQ(catalog.backend, "godot");
  EXPECT_EQ(catalog.instance_id, "godot-editor");
  ASSERT_EQ(catalog.actions.size(), 9u);
  ASSERT_EQ(catalog.sensitive_dimensions.size(), 3u);
  EXPECT_TRUE(game_develop_autopilot::sanitize_policy::is_sensitive_key("resource"));
  EXPECT_TRUE(game_develop_autopilot::sanitize_policy::is_sensitive_key("script"));
  EXPECT_TRUE(game_develop_autopilot::sanitize_policy::is_sensitive_key("runtime_input"));
  const char *const expected[] = {"NodeRead", "NodeWrite", "ResourceQuery",
                                  "ResourceSave", "ClassInspect", "SignalConnect",
                                  "RuntimeInput", "ScriptEval", "EditorLogQuery"};
  for (const char *name : expected) {
    bool found = false;
    for (const auto &action : catalog.actions) {
      if (action.name == name) {
        found = true;
        EXPECT_FALSE(action.description.empty());
        EXPECT_FALSE(action.dimensions.empty());
        EXPECT_TRUE(action.input_schema.IsObject());
        EXPECT_TRUE(action.result_schema.IsObject());
        EXPECT_FALSE(action.confirmation.empty());
        break;
      }
    }
    EXPECT_TRUE(found) << name;
  }
  game_develop_autopilot::sanitize_policy::clear_sensitive_dimensions();
}

TEST(GodotCatalogTest, EnforcesConfirmationAndExportOnWriteSteps) {
  using namespace game_develop_autopilot::composition;
  actions::Catalog catalog;
  std::string error;
  ASSERT_TRUE(actions::parse_catalog(godot_action_catalog("godot-editor"), catalog, error)) << error;
  actions::Binding binding;
  const Json read = Json::Parse(R"json({"action":"NodeRead","dimension":"node_property",
    "target":"Root/Player","args":{"property":"position"}})json");
  EXPECT_EQ(actions::backend_gate_code(catalog, catalog.backend, read, binding, error), 0) << error;
  const Json write = Json::Parse(R"json({"action":"NodeWrite","dimension":"node_property",
    "target":"Root/Player","args":{"property":"position","value":"1"}})json");
  EXPECT_EQ(actions::backend_gate_code(catalog, catalog.backend, write, binding, error), 13);
  EXPECT_EQ(actions::backend_gate_code(catalog, catalog.backend, write, binding, error, true), 11);
  const Json confirmed = Json::Parse(R"json({"action":"NodeWrite","dimension":"node_property",
    "confirm":true,"target":"Root/Player","args":{"property":"position","value":"1"}})json");
  EXPECT_EQ(actions::backend_gate_code(catalog, catalog.backend, confirmed, binding, error), 0) << error;
  EXPECT_EQ(actions::backend_gate_code(catalog, catalog.backend, confirmed, binding, error, true), 11);
  const Json save = Json::Parse(R"json({"action":"ResourceSave",
    "target":"res://a.tres","args":{"content":"x"}})json");
  EXPECT_EQ(actions::backend_gate_code(catalog, catalog.backend, save, binding, error), 13);
  const Json eval = Json::Parse(R"json({"action":"ScriptEval","args":{"code":"1+1"}})json");
  EXPECT_EQ(actions::backend_gate_code(catalog, catalog.backend, eval, binding, error), 13);
  game_develop_autopilot::sanitize_policy::clear_sensitive_dimensions();
}

TEST(ProgramRunnerReferenceTest, ResolvesStepDataRefAndMemoryHandle) {
  using namespace game_develop_autopilot::composition;
  const std::string catalog_text = R"json({
    "surface": "actions", "protocol_version": 1, "instance_id": "inst-1",
    "backend": "godot", "confirmation_default": "optional", "sensitive_dimensions": [],
    "actions": [
      {"name": "Produce", "description": "Produce", "read_only": true,
       "input_schema": {"type": "object", "properties": {}, "additionalProperties": false},
       "dimensions": [{"name": "plain", "description": "Plain", "target_required": false,
         "input_schema": {"type": "object", "properties": {}, "additionalProperties": false}}]},
      {"name": "Consume", "description": "Consume", "read_only": false,
       "input_schema": {"type": "object",
                        "properties": {
                          "ref_data": {"type": "object",
                            "properties": {"handle": {"type": "string"}, "value": {"type": "string"}},
                            "additionalProperties": false},
                          "ref_handle": {"type": "string"}},
                        "additionalProperties": false},
       "dimensions": [{"name": "plain", "description": "Plain", "target_required": false,
         "input_schema": {"type": "object", "properties": {}, "additionalProperties": false}}]}]
  })json";
  actions::Catalog catalog;
  std::string error;
  ASSERT_TRUE(actions::parse_catalog(Json::Parse(catalog_text), catalog, error)) << error;
  runner::RunOptions options;
  options.catalog = &catalog;
  options.traceparent = std::string(55, '0');
  Json received;
  int calls = 0;
  const auto executor = [&](const std::string &action, const std::string &,
                            const std::string &, const Json &args,
                            const std::vector<std::string> &) {
    ++calls;
    runner::StepOutcome outcome;
    if (action == "Produce") {
      outcome.data = Json::Object{{"handle", "opaque-1"}, {"value", "ok"}};
    } else {
      received = args;
      outcome.data = Json::Object{{"done", true}};
    }
    return outcome;
  };
  const std::string program_text = R"json({
    "v": 1, "backend": "godot",
    "memory": [{"as": "MEM", "from": "POS"}],
    "steps": [
      {"action": "Produce", "as": "POS"},
      {"action": "Consume", "confirm": true, "args": {
        "ref_data": {"$ref": "POS"}, "ref_handle": {"$ref": "MEM"}}}
    ]
  })json";
  const auto result = runner::run(Json::Parse(program_text), options, executor);
  EXPECT_EQ(result.error_code, 0) << result.error_message;
  EXPECT_EQ(result.completed_steps, 2u);
  EXPECT_EQ(calls, 2);
  const Json *handle = received.Find("ref_handle");
  ASSERT_NE(handle, nullptr);
  EXPECT_EQ(*handle, Json("opaque-1"));
  const Json *data = received.Find("ref_data");
  ASSERT_NE(data, nullptr);
  ASSERT_TRUE(data->IsObject());
  const Json *value = data->Find("value");
  ASSERT_NE(value, nullptr);
  EXPECT_EQ(*value, Json("ok"));
}

TEST(ProgramRunnerReferenceTest, RejectsUnknownForwardAndCyclicReferences) {
  using namespace game_develop_autopilot::composition;
  const std::string catalog_text = R"json({
    "surface": "actions", "protocol_version": 1, "instance_id": "inst-1",
    "backend": "godot", "confirmation_default": "optional", "sensitive_dimensions": [],
    "actions": [{"name": "Read", "description": "Read", "read_only": true,
      "input_schema": {"type": "object", "properties": {"x": {}}, "additionalProperties": false},
      "dimensions": [{"name": "plain", "description": "Plain", "target_required": false,
        "input_schema": {"type": "object", "properties": {}, "additionalProperties": false}}]}]
  })json";
  actions::Catalog catalog;
  std::string error;
  ASSERT_TRUE(actions::parse_catalog(Json::Parse(catalog_text), catalog, error)) << error;
  runner::RunOptions options;
  options.catalog = &catalog;
  options.traceparent = std::string(55, '0');
  const auto executor = [](const std::string &, const std::string &,
                           const std::string &, const Json &,
                           const std::vector<std::string> &) {
    runner::StepOutcome outcome;
    outcome.data = Json::Object{{"value", "ok"}};
    return outcome;
  };
  const Json self_program = Json::Parse(R"json({"v":1,"backend":"godot","steps":[
    {"action":"Read","as":"A","args":{"x":{"$ref":"A"}}}]})json");
  EXPECT_EQ(runner::run(self_program, options, executor).error_code, 9);
  const Json forward_program = Json::Parse(R"json({"v":1,"backend":"godot","steps":[
    {"action":"Read","args":{"x":{"$ref":"B"}}},{"action":"Read","as":"B"}]})json");
  EXPECT_EQ(runner::run(forward_program, options, executor).error_code, 9);
  const Json unknown_program = Json::Parse(R"json({"v":1,"backend":"godot","steps":[
    {"action":"Read","args":{"x":{"$ref":"MISSING"}}}]})json");
  EXPECT_EQ(runner::run(unknown_program, options, executor).error_code, 9);
  int calls = 0;
  const auto counting = [&](const std::string &, const std::string &,
                            const std::string &, const Json &,
                            const std::vector<std::string> &) {
    ++calls;
    runner::StepOutcome outcome;
    outcome.data = Json::Object{{"$ref", "LOOP"}};
    return outcome;
  };
  const Json loop_program = Json::Parse(R"json({"v":1,"backend":"godot","steps":[
    {"action":"Read","as":"LOOP"},
    {"action":"Read","args":{"x":{"$ref":"LOOP"}}}]})json");
  EXPECT_EQ(runner::run(loop_program, options, counting).error_code, 9);
  EXPECT_EQ(calls, 1);
}

TEST(ProgramRunnerReferenceTest, RequiresStringHandleForMemorySource) {
  using namespace game_develop_autopilot::composition;
  const std::string catalog_text = R"json({
    "surface": "actions", "protocol_version": 1, "instance_id": "inst-1",
    "backend": "godot", "confirmation_default": "optional", "sensitive_dimensions": [],
    "actions": [{"name": "Read", "description": "Read", "read_only": true,
      "input_schema": {"type": "object", "properties": {}, "additionalProperties": false},
      "dimensions": [{"name": "plain", "description": "Plain", "target_required": false,
        "input_schema": {"type": "object", "properties": {}, "additionalProperties": false}}]}]
  })json";
  actions::Catalog catalog;
  std::string error;
  ASSERT_TRUE(actions::parse_catalog(Json::Parse(catalog_text), catalog, error)) << error;
  runner::RunOptions options;
  options.catalog = &catalog;
  options.traceparent = std::string(55, '0');
  int calls = 0;
  const auto executor = [&](const std::string &, const std::string &,
                            const std::string &, const Json &,
                            const std::vector<std::string> &) {
    ++calls;
    runner::StepOutcome outcome;
    outcome.data = Json::Object{{"value", "ok"}};
    return outcome;
  };
  const Json program = Json::Parse(R"json({"v":1,"backend":"godot",
    "memory": [{"as": "MEM", "from": "POS"}],
    "steps": [{"action": "Read", "as": "POS"}, {"action": "Read", "as": "NEXT"}]})json");
  const auto result = runner::run(program, options, executor);
  EXPECT_EQ(result.error_code, 23);
  EXPECT_EQ(result.completed_steps, 0u);
  EXPECT_EQ(calls, 1);
}
