#include <tools/base/tool_pipeline.hpp>

#include <tools/base/domain_hooks.hpp>
#include <tools/base/tool_spec.hpp>
#include <util/error_util.hpp>
#include <util/scene_path.hpp>

namespace game_develop_autopilot {
namespace pipeline {

namespace {

void merge_observe_result(game_develop_autopilot::util::JsonValue &inner) {
  game_develop_autopilot::util::JsonValue capture;
  const domain_hooks::ObserveCaptureHook &hook =
      domain_hooks::observe_capture_hook();
  if (hook) {
    capture = hook();
  }
  const game_develop_autopilot::util::JsonValue *capture_result = util::find_result_or_data(capture);
  if (capture_result && capture_result->IsObject()) {
    const char *keys[] = {"data", "format", "width", "height", "path"};
    for (const char *key : keys) {
      if (const game_develop_autopilot::util::JsonValue *value = capture_result->Find(key)) {
        inner[key] = *value;
      }
    }
    return;
  }
  const game_develop_autopilot::util::JsonValue *error = capture.Find("error");
  if (error && error->IsString()) {
    inner["observe_error"] = *error;
  } else {
    inner["observe_error"] = game_develop_autopilot::util::JsonValue("capture failed");
  }
}

} // namespace

game_develop_autopilot::util::JsonValue run_post(const ToolSpec &spec, const game_develop_autopilot::util::JsonValue &args,
                        game_develop_autopilot::util::JsonValue result) {
  if ((spec.flags & tool_flags::kObserve) != 0 && args.IsObject() &&
      result.IsObject()) {
    const game_develop_autopilot::util::JsonValue *observe = args.Find("observe");
    if (observe && observe->IsBool() && observe->GetBool()) {
      game_develop_autopilot::util::JsonValue *target = util::find_result_or_data(result);
      if (!target || !target->IsObject()) {
        target = &result;
      }
      merge_observe_result(*target);
      game_develop_autopilot::util::JsonValue *mirror = nullptr;
      if (target == result.Find("result")) {
        mirror = result.Find("data");
      } else if (target == result.Find("data")) {
        mirror = result.Find("result");
      }
      if (mirror && mirror->IsObject()) {
        const char *keys[] = {"data",         "format", "width",
                              "height",       "path",   "observe_error"};
        for (const char *key : keys) {
          if (const game_develop_autopilot::util::JsonValue *value = target->Find(key)) {
            (*mirror)[key] = *value;
          }
        }
      }
    }
  }
  if ((spec.flags & tool_flags::kSceneTarget) != 0 && result.IsObject() &&
      result.Find("error") == nullptr) {
    const char *envelopes[] = {"result", "data"};
    for (const char *key : envelopes) {
      game_develop_autopilot::util::JsonValue *target = result.Find(key);
      if (target && target->IsObject() &&
          target->Find("scene_path") == nullptr) {
        util::add_scene_info_fields(*target, util::edited_scene_info());
      }
    }
  }
  return result;
}

} // namespace pipeline
} // namespace game_develop_autopilot
