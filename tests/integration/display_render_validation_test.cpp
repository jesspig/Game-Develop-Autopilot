#include <gtest/gtest.h>

#include "util/json_value.hpp"

#include <string>

#include "integration/harness.hpp"

namespace {

using gda_integration::IntegrationHarnessWithAllow;
using JsonValue = game_develop_autopilot::util::JsonValue;

class DisplayRenderSuite : public IntegrationHarnessWithAllow {
 public:
  DisplayRenderSuite() : IntegrationHarnessWithAllow("write") {}
};

TEST_F(DisplayRenderSuite, GetDisplayInfoMissingAction) {
  JsonValue result = call("get_display_info", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: action");
}

TEST_F(DisplayRenderSuite, GetDisplayInfoWindowNegativeId) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("window");
  args["window_id"] = JsonValue(-1);
  JsonValue result = call("get_display_info", args);
  IntegrationHarnessWithAllow::expect_error_exact(result,
                                                  "invalid window_id: -1");
}

TEST_F(DisplayRenderSuite, SetDisplayClipboardMissingText) {
  JsonValue result = call("set_display_clipboard", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: text");
}

TEST_F(DisplayRenderSuite, SetDisplayClipboardTextWrongType) {
  JsonValue args = empty_args();
  args["text"] = JsonValue(5);
  JsonValue result = call("set_display_clipboard", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "invalid parameter: text must be a string");
}

TEST_F(DisplayRenderSuite, ShowDisplayDialogMissingTitle) {
  JsonValue result = call("show_display_dialog", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: title");
}

TEST_F(DisplayRenderSuite, ShowDisplayDialogMissingDescription) {
  JsonValue args = empty_args();
  args["title"] = JsonValue("Build");
  JsonValue result = call("show_display_dialog", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: description");
}

TEST_F(DisplayRenderSuite, ShowDisplayDialogMissingButtons) {
  JsonValue args = empty_args();
  args["title"] = JsonValue("Build");
  args["description"] = JsonValue("Done");
  JsonValue result = call("show_display_dialog", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: buttons");
}

TEST_F(DisplayRenderSuite, CaptureDisplayScreenWrongType) {
  JsonValue args = empty_args();
  args["screen"] = JsonValue("0");
  JsonValue result = call("capture_display_screen", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "invalid parameter: screen must be an integer");
}

TEST_F(DisplayRenderSuite, DisplayWindowMissingAction) {
  JsonValue result = call("display_window", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: action");
}

TEST_F(DisplayRenderSuite, DisplayWindowPositionMissingX) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("position");
  JsonValue result = call("display_window", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: x");
}

TEST_F(DisplayRenderSuite, DisplayWindowPositionMissingY) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("position");
  args["x"] = JsonValue(10);
  JsonValue result = call("display_window", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: y");
}

TEST_F(DisplayRenderSuite, DisplayWindowSizeMissingWidth) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("size");
  JsonValue result = call("display_window", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: width");
}

TEST_F(DisplayRenderSuite, DisplayWindowFlagMissingFlag) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("flag");
  JsonValue result = call("display_window", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: flag");
}

TEST_F(DisplayRenderSuite, DisplayWindowTitleMissingTitle) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("title");
  JsonValue result = call("display_window", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: title");
}

TEST_F(DisplayRenderSuite, DisplayMouseMissingAction) {
  JsonValue result = call("display_mouse", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: action");
}

TEST_F(DisplayRenderSuite, DisplayMouseModeMissingMode) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("mode");
  JsonValue result = call("display_mouse", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: mode");
}

TEST_F(DisplayRenderSuite, DisplayMouseWarpMissingY) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("warp");
  args["x"] = JsonValue(640);
  JsonValue result = call("display_mouse", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: y");
}

TEST_F(DisplayRenderSuite, DisplayTtsMissingAction) {
  JsonValue result = call("display_tts", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: action");
}

TEST_F(DisplayRenderSuite, DisplayTtsSpeakMissingText) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("speak");
  JsonValue result = call("display_tts", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: text");
}

TEST_F(DisplayRenderSuite, DeleteDisplayWindowRequiresConfirm) {
  JsonValue args = empty_args();
  args["window_id"] = JsonValue(2);
  JsonValue result = call("delete_display_window", args);
  IntegrationHarnessWithAllow::expect_confirmation_required(
      result, "risk_ack_required");
}

TEST_F(DisplayRenderSuite, DeleteDisplayWindowConfirmMissingWindowId) {
  JsonValue result = call("delete_display_window", with_confirm(empty_args()));
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: window_id");
}

TEST_F(DisplayRenderSuite, DeleteDisplayWindowConfirmMainWindowRefused) {
  JsonValue args = empty_args();
  args["window_id"] = JsonValue(0);
  JsonValue result = call("delete_display_window", with_confirm(args));
  IntegrationHarnessWithAllow::expect_error_exact(
      result,
      "window_id 0 is the editor main window and cannot be deleted \u2014 "
      "position: delete_display_window \u2014 expected: the window_id "
      "returned by create_display_window \u2014 action: sub-windows created "
      "with create_display_window have a non-zero id; the editor main "
      "window (id 0) is never deleted by this tool");
}

TEST_F(DisplayRenderSuite, RenderEnvironmentMissingAction) {
  JsonValue result = call("render_environment", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: action");
}

TEST_F(DisplayRenderSuite, RenderInstanceMissingAction) {
  JsonValue result = call("render_instance", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: action");
}

TEST_F(DisplayRenderSuite, RenderViewportMissingAction) {
  JsonValue result = call("render_viewport", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: action");
}

TEST_F(DisplayRenderSuite, RenderCameraMissingAction) {
  JsonValue result = call("render_camera", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: action");
}

TEST_F(DisplayRenderSuite, RenderCameraPerspectiveMissingCameraRid) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("perspective");
  JsonValue result = call("render_camera", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: camera_rid");
}

TEST_F(DisplayRenderSuite, RenderCanvasItemMissingAction) {
  JsonValue result = call("render_canvas_item", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: action");
}

TEST_F(DisplayRenderSuite, RenderCanvasItemAddRectMissingCanvasItemRid) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("add_rect");
  JsonValue result = call("render_canvas_item", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: canvas_item_rid");
}

TEST_F(DisplayRenderSuite, RenderCanvasItemAddRectMissingRect) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("add_rect");
  args["canvas_item_rid"] = JsonValue(5);
  JsonValue result = call("render_canvas_item", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: rect");
}

TEST_F(DisplayRenderSuite, RenderCanvasItemAddRectMissingColor) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("add_rect");
  args["canvas_item_rid"] = JsonValue(5);
  args["rect"] = JsonValue(JsonValue::object_tag);
  JsonValue result = call("render_canvas_item", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: color");
}

TEST_F(DisplayRenderSuite, RenderLightMissingAction) {
  JsonValue result = call("render_light", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: action");
}

TEST_F(DisplayRenderSuite, RenderLightSetParamMissingLightRid) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("set_param");
  JsonValue result = call("render_light", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: light_rid");
}

TEST_F(DisplayRenderSuite, RenderLightSetParamMissingParam) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("set_param");
  args["light_rid"] = JsonValue(6);
  JsonValue result = call("render_light", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: param");
}

TEST_F(DisplayRenderSuite, RenderParticlesMissingAction) {
  JsonValue result = call("render_particles", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: action");
}

TEST_F(DisplayRenderSuite, RenderParticlesSetEmittingMissingParticlesRid) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("set_emitting");
  JsonValue result = call("render_particles", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: particles_rid");
}

TEST_F(DisplayRenderSuite, RenderMaterialMissingAction) {
  JsonValue result = call("render_material", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: action");
}

TEST_F(DisplayRenderSuite, RenderMaterialSetParamMissingMaterialRid) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("set_param");
  JsonValue result = call("render_material", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: material_rid");
}

TEST_F(DisplayRenderSuite, RenderMaterialSetParamMissingParameter) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("set_param");
  args["material_rid"] = JsonValue(3);
  JsonValue result = call("render_material", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: parameter");
}

TEST_F(DisplayRenderSuite, RenderShaderMissingAction) {
  JsonValue result = call("render_shader", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: action");
}

TEST_F(DisplayRenderSuite, RenderShaderSetCodeMissingShaderRid) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("set_code");
  JsonValue result = call("render_shader", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: shader_rid");
}

TEST_F(DisplayRenderSuite, RenderShaderSetCodeMissingCode) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("set_code");
  args["shader_rid"] = JsonValue(4);
  JsonValue result = call("render_shader", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: code");
}

TEST_F(DisplayRenderSuite, RenderSkyMissingAction) {
  JsonValue result = call("render_sky", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: action");
}

TEST_F(DisplayRenderSuite, RenderSkySetMaterialMissingSkyRid) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("set_material");
  JsonValue result = call("render_sky", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: sky_rid");
}

TEST_F(DisplayRenderSuite, RenderFogVolumeMissingAction) {
  JsonValue result = call("render_fog_volume", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: action");
}

TEST_F(DisplayRenderSuite, RenderFogVolumeSetShapeMissingFogRid) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("set_shape");
  JsonValue result = call("render_fog_volume", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: fog_rid");
}

TEST_F(DisplayRenderSuite, RenderDecalMissingAction) {
  JsonValue result = call("render_decal", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: action");
}

TEST_F(DisplayRenderSuite, RenderReflectionProbeMissingAction) {
  JsonValue result = call("render_reflection_probe", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: action");
}

TEST_F(DisplayRenderSuite, RenderMeshMissingAction) {
  JsonValue result = call("render_mesh", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: action");
}

TEST_F(DisplayRenderSuite, RenderMeshAddSurfaceMissingMeshRid) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("add_surface");
  JsonValue result = call("render_mesh", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: mesh_rid");
}

TEST_F(DisplayRenderSuite, RenderTextureMissingAction) {
  JsonValue result = call("render_texture", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: action");
}

TEST_F(DisplayRenderSuite, RenderTextureCreateFromImageMissingImagePath) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("create_from_image");
  JsonValue result = call("render_texture", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: image_path");
}

TEST_F(DisplayRenderSuite, RenderInspectMissingAction) {
  JsonValue result = call("render_inspect", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: action");
}

TEST_F(DisplayRenderSuite, FreeRenderRidRequiresConfirm) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(5);
  JsonValue result = call("free_render_rid", args);
  IntegrationHarnessWithAllow::expect_confirmation_required(
      result, "risk_ack_required");
}

TEST_F(DisplayRenderSuite, FreeRenderRidConfirmMissingRid) {
  JsonValue result = call("free_render_rid", with_confirm(empty_args()));
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: rid");
}


TEST_F(DisplayRenderSuite, SetRenderScenarioEnvironmentMissingScenarioRid) {
  JsonValue result = call("set_render_scenario_environment", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: scenario_rid");
}

TEST_F(DisplayRenderSuite, SetRenderScenarioEnvironmentMissingEnvironmentRid) {
  JsonValue args = empty_args();
  args["scenario_rid"] = JsonValue(3);
  JsonValue result = call("set_render_scenario_environment", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: environment_rid");
}

TEST_F(DisplayRenderSuite, GetRenderCanvasItemRidMissingPath) {
  JsonValue result = call("get_render_canvas_item_rid", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: path");
}

TEST_F(DisplayRenderSuite, FindRenderNodeFromRidMissingRid) {
  JsonValue result = call("find_render_node_from_rid", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: rid");
}

TEST_F(DisplayRenderSuite, CreateRenderShaderCodeWrongType) {
  JsonValue args = empty_args();
  args["code"] = JsonValue(5);
  JsonValue result = call("create_render_shader", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "invalid parameter: code must be a string");
}

TEST_F(DisplayRenderSuite, RestartParticlesMissingPath) {
  JsonValue result = call("restart_particles", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: path");
}

TEST_F(DisplayRenderSuite, SetParticlesParamsMissingPath) {
  JsonValue result = call("set_particles_params", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: path");
}

TEST_F(DisplayRenderSuite, SetParticlesParamsEmittingWrongType) {
  JsonValue args = empty_args();
  args["path"] = JsonValue("Level1/Sparks");
  args["emitting"] = JsonValue("yes");
  JsonValue result = call("set_particles_params", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "invalid parameter: emitting must be a boolean");
}

TEST_F(DisplayRenderSuite, GetParticlesStateMissingPath) {
  JsonValue result = call("get_particles_state", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: path");
}

} // namespace
