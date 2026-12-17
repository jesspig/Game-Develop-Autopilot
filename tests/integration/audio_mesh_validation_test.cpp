#include <gtest/gtest.h>

#include "util/json_value.hpp"

#include <string>

#include "integration/harness.hpp"

namespace {

using gda_integration::IntegrationHarnessWithAllow;
using JsonValue = game_develop_autopilot::util::JsonValue;

class AudioMeshSuite : public IntegrationHarnessWithAllow {
 public:
  AudioMeshSuite() : IntegrationHarnessWithAllow("write") {}
};

TEST_F(AudioMeshSuite, AudioBusMissingAction) {
  expect_error_exact(call("audio_bus", empty_args()), "missing required parameter: action");
}
TEST_F(AudioMeshSuite, AudioBusUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("audio_bus", args), "unknown parameter: bogus_param");
}
TEST_F(AudioMeshSuite, AudioPlayerMissingNodePath) {
  expect_error_exact(call("audio_player", empty_args()), "missing required parameter: node_path");
}
TEST_F(AudioMeshSuite, AudioPlayerNodePathWrongType) {
  JsonValue args = empty_args();
  args["node_path"] = JsonValue(1);
  expect_error_exact(call("audio_player", args), "invalid parameter: node_path must be a string");
}
TEST_F(AudioMeshSuite, AudioPlayerUnknownParam) {
  JsonValue args = empty_args();
  args["node_path"] = JsonValue("x");
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("audio_player", args), "unknown parameter: bogus_param");
}
TEST_F(AudioMeshSuite, AudioPlayerMissingAction) {
  JsonValue args = empty_args();
  args["node_path"] = JsonValue("x");
  expect_error_exact(call("audio_player", args), "missing required parameter: action");
}
TEST_F(AudioMeshSuite, AudioDeviceMissingAction) {
  expect_error_exact(call("audio_device", empty_args()), "missing required parameter: action");
}
TEST_F(AudioMeshSuite, AudioDeviceUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("audio_device", args), "unknown parameter: bogus_param");
}
TEST_F(AudioMeshSuite, AudioCaptureMissingAction) {
  expect_error_exact(call("audio_capture", empty_args()), "missing required parameter: action");
}
TEST_F(AudioMeshSuite, AudioCaptureUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("audio_capture", args), "unknown parameter: bogus_param");
}
TEST_F(AudioMeshSuite, RemoveAudioBusEffectRequiresConfirm) {
  expect_confirmation_required(call("remove_audio_bus_effect", empty_args()), "risk_ack_required");
}
TEST_F(AudioMeshSuite, RemoveAudioBusEffectMissingBusIndexWithConfirm) {
  expect_error_exact(call("remove_audio_bus_effect", with_confirm(empty_args())), "missing required parameter: bus_index");
}
TEST_F(AudioMeshSuite, RemoveAudioBusEffectMissingEffectIndexWithConfirm) {
  JsonValue args = empty_args();
  args["bus_index"] = JsonValue(1);
  expect_error_exact(call("remove_audio_bus_effect", with_confirm(args)), "missing required parameter: effect_index");
}
TEST_F(AudioMeshSuite, RemoveAudioBusEffectBusIndexWrongTypeWithConfirm) {
  JsonValue args = empty_args();
  args = with_confirm(args);
  args["bus_index"] = JsonValue("x");
  expect_error_exact(call("remove_audio_bus_effect", args), "invalid parameter: bus_index must be an integer");
}
TEST_F(AudioMeshSuite, RemoveAudioBusEffectUnknownParamWithConfirm) {
  JsonValue args = empty_args();
  args = with_confirm(args);
  args["bus_index"] = JsonValue(1);
  args["effect_index"] = JsonValue(1);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("remove_audio_bus_effect", args), "unknown parameter: bogus_param");
}
TEST_F(AudioMeshSuite, MeshSurfaceMissingAction) {
  expect_error_exact(call("mesh_surface", empty_args()), "missing required parameter: action");
}
TEST_F(AudioMeshSuite, MeshSurfaceUnknownAction) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("bogus_action");
  expect_error_exact(call("mesh_surface", args), "invalid parameter: action must be one of surface_begin|add_vertex|add_triangle_fan|set_uv|set_normal|set_color|set_material|commit");
}
TEST_F(AudioMeshSuite, MeshSurfaceUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("mesh_surface", args), "unknown parameter: bogus_param");
}
TEST_F(AudioMeshSuite, MeshInspectMissingAction) {
  expect_error_exact(call("mesh_inspect", empty_args()), "missing required parameter: action");
}
TEST_F(AudioMeshSuite, MeshInspectUnknownAction) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("bogus_action");
  expect_error_exact(call("mesh_inspect", args), "invalid parameter: action must be one of inspect|surface_arrays|faces|create_trimesh_shape|create_convex_shape|csg_bake|free");
}
TEST_F(AudioMeshSuite, MeshInspectUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("mesh_inspect", args), "unknown parameter: bogus_param");
}
TEST_F(AudioMeshSuite, MultimeshMissingAction) {
  expect_error_exact(call("multimesh", empty_args()), "missing required parameter: action");
}
TEST_F(AudioMeshSuite, MultimeshUnknownAction) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("bogus_action");
  expect_error_exact(call("multimesh", args), "invalid parameter: action must be one of create|set_transforms|set_colors|set_buffer|info");
}
TEST_F(AudioMeshSuite, MultimeshUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("multimesh", args), "unknown parameter: bogus_param");
}
TEST_F(AudioMeshSuite, MultimeshInstanceMissingNodePath) {
  expect_error_exact(call("multimesh_instance", empty_args()), "missing required parameter: node_path");
}
TEST_F(AudioMeshSuite, MultimeshInstanceMissingMultimesh) {
  JsonValue args = empty_args();
  args["node_path"] = JsonValue("x");
  expect_error_exact(call("multimesh_instance", args), "missing required parameter: multimesh");
}
TEST_F(AudioMeshSuite, MultimeshInstanceNodePathWrongType) {
  JsonValue args = empty_args();
  args["node_path"] = JsonValue(1);
  expect_error_exact(call("multimesh_instance", args), "invalid parameter: node_path must be a string");
}
TEST_F(AudioMeshSuite, MultimeshInstanceUnknownParam) {
  JsonValue args = empty_args();
  args["node_path"] = JsonValue("x");
  args["multimesh"] = JsonValue(JsonValue::object_tag);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("multimesh_instance", args), "unknown parameter: bogus_param");
}
TEST_F(AudioMeshSuite, MultimeshInstanceMissingAction) {
  JsonValue args = empty_args();
  args["node_path"] = JsonValue("x");
  args["multimesh"] = JsonValue(JsonValue::object_tag);
  expect_error_exact(call("multimesh_instance", args), "missing required parameter: action");
}
}
