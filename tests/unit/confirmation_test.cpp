#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "composition/action_protocol.hpp"
#include "composition/godot_action_catalog.hpp"
#include "composition/program_runner.hpp"

namespace {

using namespace game_develop_autopilot::composition;
using Json = game_develop_autopilot::util::JsonValue;

Json minimal_args(const Json &schema) {
  Json args(Json::object_tag);
  const Json *props = schema.Find("properties");
  const Json *required = schema.Find("required");
  if (props == nullptr || required == nullptr) return args;
  for (const Json &key : required->GetArray()) {
    const Json *def = props->Find(key.GetString());
    if (def == nullptr) continue;
    const Json *type = def->Find("type");
    const std::string type_name = type == nullptr ? "" : type->GetString();
    if (const Json *en = def->Find("enum")) {
      args[key.GetString()] = (*en)[0];
    } else if (type_name == "string") {
      args[key.GetString()] = Json("x");
    } else if (type_name == "integer" || type_name == "number") {
      args[key.GetString()] = Json(0);
    } else if (type_name == "boolean") {
      args[key.GetString()] = Json(false);
    } else if (type_name == "array") {
      args[key.GetString()] = Json(Json::array_tag);
    } else {
      args[key.GetString()] = Json(Json::object_tag);
    }
  }
  return args;
}

actions::Catalog load_catalog(std::string &error) {
  actions::Catalog catalog;
  EXPECT_TRUE(actions::parse_catalog(godot_action_catalog("inst-1"), catalog, error)) << error;
  return catalog;
}

TEST(CompositionConfirmationTest, EveryCatalogActionDeclaresItsOwnConfirmationGate) {
  std::string error;
  const actions::Catalog catalog = load_catalog(error);
  int confirmed_actions = 0;
  int open_actions = 0;
  for (const actions::ActionSpec &action : catalog.actions) {
    for (const actions::DimensionSpec &dimension : action.dimensions) {
      actions::Binding binding;
      ASSERT_EQ(actions::resolve_binding(catalog, catalog.backend, action.name, dimension.name,
                                         binding, error), 0) << error;
      const bool required = actions::needs_confirmation(catalog, binding);
      SCOPED_TRACE(action.name + "/" + dimension.name);
      Json schema;
      ASSERT_TRUE(actions::merged_schema(binding.action->input_schema,
                                         binding.dimension->input_schema, schema, error)) << error;
      Json step = Json::Object{{"action", action.name}, {"dimension", dimension.name},
                               {"args", minimal_args(schema)}};
      if (dimension.target_required) step["target"] = Json("target-1");
      runner::RunOptions options;
      options.catalog = &catalog;
      int calls = 0;
      const auto executor = [&](const std::string &, const std::string &,
                                const std::string &, const Json &,
                                const std::vector<std::string> &) {
        ++calls;
        runner::StepOutcome outcome;
        outcome.data = Json::Object{{"ok", true}};
        return outcome;
      };
      const auto without = runner::run(Json::Object{{"v", 1}, {"backend", catalog.backend},
                                                    {"steps", Json::Array{step}}}, options, executor);
      if (required) {
        EXPECT_EQ(without.error_code, 13);
        EXPECT_EQ(calls, 0);
        ++confirmed_actions;
        step["confirm"] = Json(false);
        EXPECT_EQ(runner::run(Json::Object{{"v", 1}, {"backend", catalog.backend},
                                           {"steps", Json::Array{step}}}, options, executor).error_code, 13);
        EXPECT_EQ(calls, 0);
        step["confirm"] = Json(true);
        calls = 0;
        EXPECT_EQ(runner::run(Json::Object{{"v", 1}, {"backend", catalog.backend},
                                           {"steps", Json::Array{step}}}, options, executor).error_code, 0);
        EXPECT_EQ(calls, 1);
      } else {
        EXPECT_NE(without.error_code, 13);
        ++open_actions;
      }
    }
  }
  EXPECT_GT(confirmed_actions, 0);
  EXPECT_GT(open_actions, 0);
}

TEST(CompositionConfirmationTest, ReferencesCannotSubstituteForConfirmation) {
  std::string error;
  const actions::Catalog catalog = load_catalog(error);
  runner::RunOptions options;
  options.catalog = &catalog;
  const auto program = Json::Parse(R"json({"v":1,"backend":"godot","steps":[
    {"action":"NodeRead","dimension":"node_property","target":".","as":"yes","args":{"property":"name"}},
    {"action":"NodeWrite","dimension":"node_property","target":".",
     "args":{"property":"name","value":"x"},
     "confirm":{"$ref":"yes"}}]})json");
  int calls = 0;
  const auto executor = [&](const std::string &, const std::string &,
                            const std::string &, const Json &,
                            const std::vector<std::string> &) {
    ++calls;
    runner::StepOutcome outcome;
    outcome.data = Json::Object{{"value", "Root"}};
    return outcome;
  };
  const auto result = runner::run(program, options, executor);
  EXPECT_EQ(result.error_code, 23);
  EXPECT_NE(result.error_message.find("confirm"), std::string::npos);
  EXPECT_EQ(calls, 0);
}

TEST(CompositionConfirmationTest, ConfirmationGateRunsBeforeAnyStepExecutes) {
  std::string error;
  const actions::Catalog catalog = load_catalog(error);
  runner::RunOptions options;
  options.catalog = &catalog;
  const auto program = Json::Parse(R"json({"v":1,"backend":"godot","steps":[
    {"action":"NodeRead","dimension":"node_property","target":".","as":"seed","args":{"property":"name"}},
    {"action":"NodeWrite","dimension":"node_property","target":".",
     "args":{"property":"name","value":"changed"}}]})json");
  int calls = 0;
  const auto executor = [&](const std::string &, const std::string &,
                            const std::string &, const Json &,
                            const std::vector<std::string> &) {
    ++calls;
    runner::StepOutcome outcome;
    outcome.data = Json::Object{{"value", "Root"}};
    return outcome;
  };
  const auto result = runner::run(program, options, executor);
  EXPECT_EQ(result.error_code, 13);
  EXPECT_EQ(result.completed_steps, 0u);
  EXPECT_EQ(calls, 0);
}

}
