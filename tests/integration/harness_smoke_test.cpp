#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "composition/action_protocol.hpp"
#include "composition/godot_action_catalog.hpp"
#include "composition/program_runner.hpp"
#include "core/control/gcp_dispatcher.hpp"
#include "support/gcp_dispatcher_fixture.hpp"
#include "util/json_value.hpp"

namespace {

using namespace gda;
using namespace game_develop_autopilot::composition;
using game_develop_autopilot::util::JsonValue;

class ProgramSink final : public control::InvocationSink {
public:
  std::vector<std::string> executed;

  control::InvocationResult dispatch(const control::InvocationRequest &request) override {
    control::InvocationResult result;
    actions::Catalog catalog;
    std::string error;
    actions::parse_catalog(godot_action_catalog("inst-1"), catalog, error);
    runner::RunOptions options;
    options.catalog = &catalog;
    options.traceparent = std::string(55, '0');
    const auto output = runner::run(JsonValue::Parse(request.program), options,
        [this](const std::string &action, const std::string &dimension,
               const std::string &target, const JsonValue &args,
               const std::vector<std::string> &) {
          executed.push_back(action + "/" + dimension + " target=" + target +
                             " args=" + args.Dump());
          runner::StepOutcome outcome;
          outcome.data = JsonValue::Object{{"handle", "Root"}};
          return outcome;
        });
    JsonValue payload(JsonValue::object_tag);
    payload["error_code"] = JsonValue(output.error_code);
    payload["completed_steps"] = JsonValue(static_cast<std::int64_t>(output.completed_steps));
    payload["results"] = output.results;
    result.payload = payload.Dump();
    return result;
  }
};

TEST(ProgramIntegrationTest, BatchResolvesMemoryHandlesAcrossStepsInOneFrame) {
  control::ControlService service;
  ProgramSink sink;
  control::GcpDispatcher dispatcher(service, "inst-1", &sink);
  const std::string program = R"json({"v":1,"backend":"godot","memory":[{"as":"M","from":"original"}],
    "steps":[
    {"action":"NodeRead","dimension":"node_property","target":".","as":"original","args":{"property":"name"}},
    {"action":"NodeWrite","dimension":"node_property","target":".",
     "args":{"property":"name","value":{"$ref":"M"}},"confirm":true}
  ]})json";
  const auto frame = control::fixture::make_request_json(
      "program.run", "batch", "inst-1", {{"program", program}});
  const auto result = dispatcher.handle_frame(1, frame);
  ASSERT_EQ(result.status, gcp::Status::ok);
  ASSERT_EQ(sink.executed.size(), 2u) << result.response_text;
  EXPECT_NE(sink.executed.back().find(R"("value":"Root")"), std::string::npos);
  EXPECT_EQ(dispatcher.handle_frame(1, frame).state, control::DispatchState::duplicate_rejected);
  EXPECT_EQ(sink.executed.size(), 2u);
}

TEST(ProgramIntegrationTest, InvalidLaterStepPreventsEarlierExecution) {
  control::ControlService service;
  ProgramSink sink;
  control::GcpDispatcher dispatcher(service, "inst-1", &sink);
  const std::string program = R"json({"v":1,"backend":"godot","steps":[
    {"action":"NodeRead","dimension":"node_property","target":".","args":{"property":"name"}},
    {"action":"UnknownAction","dimension":"node_property","target":".","confirm":true}
  ]})json";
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
  EXPECT_EQ(payload.At("error_code").GetInt(), 21);
  EXPECT_TRUE(payload.At("results").IsArray());
  EXPECT_EQ(payload.At("results").Size(), 0u);
}

}
