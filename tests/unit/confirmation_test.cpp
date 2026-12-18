#include <gtest/gtest.h>

#include <string>

#include "composition/grammar.hpp"
#include "composition/program.hpp"

namespace {

using Json = game_develop_autopilot::util::JsonValue;
using game_develop_autopilot::composition::run_program;

TEST(CompositionConfirmationTest, EveryMutationAndResourceLoadRequiresItsOwnBoolean) {
  for (const auto &rule : gda::composition::rules) {
    for (auto dimension : rule.refs) {
      if (dimension == "memory") continue;
      SCOPED_TRACE(std::string(rule.name) + " --" + std::string(dimension));
      const bool required = dimension == "resource" || dimension == "managed" ||
          (rule.name != "get" && rule.name != "list" && rule.name != "tree");
      Json step = Json::Object{{"backend", "godot"}, {"verb", std::string(rule.name)},
                               {"ref", Json::Object{{"dimension", std::string(dimension)}, {"value", "1"}}}};
      if (rule.member_required || (dimension == "managed" && rule.name == "get")) {
        step["member"] = Json::Object{{"kind", std::string(*rule.members.begin())}, {"name", "field"}};
      }
      if (rule.value_required) step["value"] = nullptr;
      if (rule.args_required) step["call_args"] = Json::Object{};
      auto first = step;
      first["confirm"] = true;
      for (const auto &confirm : {Json(false), Json(true), Json(1), Json("true"), Json(nullptr)}) {
        step["confirm"] = confirm;
        int calls = 0;
        const auto result = run_program(Json::Object{{"steps", Json::Array{first, step}}}, [&](const Json &) {
          ++calls;
          return Json(Json::Object{{"ok", true}, {"value", nullptr}});
        });
        const bool accepted = confirm.IsBool() && (confirm.GetBool() || !required);
        EXPECT_EQ(result.At("ok").GetBool(), accepted);
        EXPECT_EQ(calls, accepted ? 2 : 0);
      }
    }
  }
}

TEST(CompositionConfirmationTest, ReferencesCannotSubstituteForConfirmation) {
  const auto program = Json::Parse(R"({"steps":[
    {"backend":"godot","verb":"get","ref":{"dimension":"scene","value":"."},"as":"yes"},
    {"backend":"godot","verb":"call","ref":{"dimension":"singleton","value":"ProjectSettings"},
     "member":{"kind":"method","name":"set_setting"},"call_args":["autoload/Foo",true],
     "confirm":{"$ref":"yes"}}]})");
  const auto result = run_program(program, [](const Json &) {
    ADD_FAILURE() << "invalid confirmation reached execution";
    return Json::Parse(R"({"ok":true,"value":true})");
  });
  EXPECT_FALSE(result.At("ok").GetBool());
  EXPECT_NE(result.At("error").GetString().find("confirm"), std::string::npos);
}

}
