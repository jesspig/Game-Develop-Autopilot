#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "composition/program.hpp"
#include "core/control/gcp_dispatcher.hpp"
#include "support/gcp_dispatcher_fixture.hpp"
#include "util/json_value.hpp"

namespace {

using namespace gda;
using game_develop_autopilot::util::JsonValue;

class ProgramSink final : public control::InvocationSink {
public:
  std::vector<JsonValue> executed;

  control::InvocationResult dispatch(const control::InvocationRequest &request) override {
    control::InvocationResult result;
    const auto program = JsonValue::Parse(request.program);
    const auto output = game_develop_autopilot::composition::run_program(
        program, [this](const JsonValue &step) -> JsonValue {
          executed.push_back(step);
          return JsonValue::Object{{"ok", true}, {"value", "Root"}};
        });
    result.payload = output.Dump();
    return result;
  }
};

TEST(ProgramIntegrationTest, BatchResolvesValuesAcrossStepsInOneFrame) {
  control::ControlService service;
  ProgramSink sink;
  control::GcpDispatcher dispatcher(service, "inst-1", &sink);
  const std::string program = R"({"steps":[
    {"backend":"godot","verb":"get","ref":{"dimension":"scene","value":"."},
     "member":{"kind":"property","name":"name"},"as":"original"},
    {"backend":"godot","verb":"set","ref":{"dimension":"scene","value":"."},
     "member":{"kind":"property","name":"name"},"value":{"$ref":"original"},"confirm":true}
  ]})";
  const auto frame = control::fixture::make_request_json(
      "program.run", "batch", "inst-1", {{"program", program}});
  const auto result = dispatcher.handle_frame(1, frame);
  ASSERT_EQ(result.status, gcp::Status::ok);
  ASSERT_EQ(sink.executed.size(), 2u) << result.response_text;
  EXPECT_EQ(sink.executed.back().At("value").GetString(), "Root");
  EXPECT_EQ(dispatcher.handle_frame(1, frame).state, control::DispatchState::duplicate_rejected);
  EXPECT_EQ(sink.executed.size(), 2u);
}

TEST(ProgramIntegrationTest, InvalidLaterStepPreventsEarlierExecution) {
  control::ControlService service;
  ProgramSink sink;
  control::GcpDispatcher dispatcher(service, "inst-1", &sink);
  const std::string program = R"({"steps":[
    {"backend":"godot","verb":"get","ref":{"dimension":"scene","value":"."},
     "member":{"kind":"property","name":"name"}},
    {"backend":"godot","verb":"set","ref":{"dimension":"scene","value":"."},
     "member":{"kind":"property","name":"name"},"value":{"$ref":"missing"},"confirm":true}
  ]})";
  const auto frame = control::fixture::make_request_json(
      "program.run", "invalid", "inst-1", {{"program", program}});
  const auto result = dispatcher.handle_frame(1, frame);
  EXPECT_TRUE(sink.executed.empty());
  bool parsed = false;
  const auto response = control::fixture::parse_response(result.response_text, parsed);
  ASSERT_TRUE(parsed);
  const auto *json = gcp::find_param(response.params, "result");
  ASSERT_NE(json, nullptr);
  const auto envelope = JsonValue::Parse(*json);
  const auto payload = JsonValue::Parse(envelope.At("payload").GetString());
  EXPECT_FALSE(payload.At("ok").GetBool());
  EXPECT_FALSE(payload.At("error").GetString().empty());
}

}
