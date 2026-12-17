#include <gtest/gtest.h>

#include "util/json_value.hpp"

#include <string>

#include "integration/harness.hpp"

namespace {

using gda_integration::IntegrationHarnessWithAllow;
using JsonValue = game_develop_autopilot::util::JsonValue;

class AnimationSpriteSuite : public IntegrationHarnessWithAllow {
 public:
  AnimationSpriteSuite() : IntegrationHarnessWithAllow("write") {}
};

TEST_F(AnimationSpriteSuite, CreateSceneAnimationPlayerMissingParentPath) {
  JsonValue result = call("create_scene_animation_player", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: parent_path");
}

TEST_F(AnimationSpriteSuite, CreateAnimationMissingPlayerPath) {
  JsonValue result = call("create_animation", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: player_path");
}

TEST_F(AnimationSpriteSuite, CreateAnimationMissingName) {
  JsonValue args = empty_args();
  args["player_path"] = JsonValue("AnimationPlayer");
  JsonValue result = call("create_animation", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: name");
}

TEST_F(AnimationSpriteSuite, CreateAnimationLengthNotPositive) {
  JsonValue args = empty_args();
  args["player_path"] = JsonValue("AnimationPlayer");
  args["name"] = JsonValue("walk");
  args["length_sec"] = JsonValue(0);
  JsonValue result = call("create_animation", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "length_sec must be > 0 (got 0.000000)");
}

TEST_F(AnimationSpriteSuite, CreateAnimationLoopModeOutOfRange) {
  JsonValue args = empty_args();
  args["player_path"] = JsonValue("AnimationPlayer");
  args["name"] = JsonValue("walk");
  args["loop_mode"] = JsonValue(5);
  JsonValue result = call("create_animation", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result,
      "loop_mode must be 0 (none), 1 (linear) or 2 (pingpong), got 5");
}

TEST_F(AnimationSpriteSuite, RemoveAnimationRequiresConfirm) {
  JsonValue args = empty_args();
  args["player_path"] = JsonValue("AnimationPlayer");
  args["name"] = JsonValue("walk");
  JsonValue result = call("remove_animation", args);
  IntegrationHarnessWithAllow::expect_confirmation_required(
      result, "risk_ack_required");
}

TEST_F(AnimationSpriteSuite, RemoveAnimationConfirmMissingPlayerPath) {
  JsonValue result = call("remove_animation", with_confirm(empty_args()));
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: player_path");
}

TEST_F(AnimationSpriteSuite, GetAnimationListMissingPlayerPath) {
  JsonValue result = call("get_animation_list", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: player_path");
}

TEST_F(AnimationSpriteSuite, CreateAnimationTrackMissingPlayerPath) {
  JsonValue result = call("create_animation_track", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: player_path");
}

TEST_F(AnimationSpriteSuite, CreateAnimationTrackValueMissingProperty) {
  JsonValue args = empty_args();
  args["player_path"] = JsonValue("AnimationPlayer");
  args["anim_name"] = JsonValue("walk");
  args["track_type"] = JsonValue("value");
  args["node_path"] = JsonValue("Sprite2D");
  JsonValue result = call("create_animation_track", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result,
      "value tracks require 'property' (e.g. \"position:x\", \"modulate\") \u2014 "
      "the track path becomes <node_path>:<property>");
}

TEST_F(AnimationSpriteSuite, CreateAnimationTrackUnsupportedType) {
  JsonValue args = empty_args();
  args["player_path"] = JsonValue("AnimationPlayer");
  args["anim_name"] = JsonValue("walk");
  args["track_type"] = JsonValue("bogus");
  args["node_path"] = JsonValue("Sprite2D");
  args["property"] = JsonValue("position:x");
  JsonValue result = call("create_animation_track", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "unsupported track_type: bogus \u2014 use \"value\" or \"method\"");
}

TEST_F(AnimationSpriteSuite, InsertAnimationKeyframeMissingPlayerPath) {
  JsonValue result = call("insert_animation_keyframe", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: player_path");
}

TEST_F(AnimationSpriteSuite, InsertAnimationKeyframeNegativeTime) {
  JsonValue args = empty_args();
  args["player_path"] = JsonValue("AnimationPlayer");
  args["anim_name"] = JsonValue("walk");
  args["track_index"] = JsonValue(0);
  args["time"] = JsonValue(-1);
  args["value"] = JsonValue(1);
  JsonValue result = call("insert_animation_keyframe", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result,
      "missing or invalid parameter: time (seconds since animation "
      "start, must be >= 0)");
}

TEST_F(AnimationSpriteSuite, RemoveAnimationTrackRequiresConfirm) {
  JsonValue args = empty_args();
  args["player_path"] = JsonValue("AnimationPlayer");
  args["anim_name"] = JsonValue("walk");
  args["track_index"] = JsonValue(0);
  JsonValue result = call("remove_animation_track", args);
  IntegrationHarnessWithAllow::expect_confirmation_required(
      result, "risk_ack_required");
}

TEST_F(AnimationSpriteSuite, RemoveAnimationTrackConfirmMissingPlayerPath) {
  JsonValue result =
      call("remove_animation_track", with_confirm(empty_args()));
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: player_path");
}

TEST_F(AnimationSpriteSuite, SetAnimationTrackBundleMissingPlayerPath) {
  JsonValue result = call("set_animation_track_bundle", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: player_path");
}

TEST_F(AnimationSpriteSuite, SetAnimationTrackBundleEmptyKeys) {
  JsonValue args = empty_args();
  args["player_path"] = JsonValue("AnimationPlayer");
  args["anim_name"] = JsonValue("walk");
  args["track_type"] = JsonValue("method");
  args["node_path"] = JsonValue("Sprite2D");
  args["keys"] = JsonValue(JsonValue::array_tag);
  JsonValue result = call("set_animation_track_bundle", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "keys must contain 1-256 entries (got 0)");
}

TEST_F(AnimationSpriteSuite, SetAnimationTrackBundleUnsupportedType) {
  JsonValue args = empty_args();
  args["player_path"] = JsonValue("AnimationPlayer");
  args["anim_name"] = JsonValue("walk");
  args["track_type"] = JsonValue("bogus");
  args["node_path"] = JsonValue("Sprite2D");
  JsonValue keys(JsonValue::array_tag);
  JsonValue key(JsonValue::object_tag);
  key["time"] = JsonValue(0);
  key["value"] = JsonValue(1);
  keys.PushBack(key);
  args["keys"] = keys;
  JsonValue result = call("set_animation_track_bundle", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "unsupported track_type: bogus \u2014 use \"value\" or \"method\"");
}

TEST_F(AnimationSpriteSuite, AnimationRuntimeMissingAction) {
  JsonValue result = call("animation_runtime", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result,
      "missing required parameter: action (one of: play, pause, stop, "
      "seek, play_backwards, set_speed, queue, current, get_parameter, "
      "set_parameter)");
}

TEST_F(AnimationSpriteSuite, AnimationRuntimePlayMissingPlayerPath) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("play");
  JsonValue result = call("animation_runtime", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: player_path");
}

TEST_F(AnimationSpriteSuite, AnimationTreeMissingAction) {
  JsonValue result = call("animation_tree", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result,
      "missing required parameter: action (one of: create, inspect, "
      "add_node, remove_node, rename_node, connect, remove_transition, "
      "set_transition)");
}

TEST_F(AnimationSpriteSuite, AnimationTreeCreateMissingParentPath) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("create");
  JsonValue result = call("animation_tree", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: parent_path");
}

TEST_F(AnimationSpriteSuite, UpdateSpriteframesMissingName) {
  JsonValue result = call("update_spriteframes", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: name");
}

TEST_F(AnimationSpriteSuite, UpdateSpriteframesMissingAction) {
  JsonValue args = empty_args();
  args["name"] = JsonValue("hero_walk");
  JsonValue result = call("update_spriteframes", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: action");
}

TEST_F(AnimationSpriteSuite, UpdateSpriteframesAddAnimationMissingAnimation) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("add_animation");
  args["name"] = JsonValue("hero_walk");
  JsonValue result = call("update_spriteframes", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: animation");
}

TEST_F(AnimationSpriteSuite, UpdateSpriteframesAddAnimationUnknownResource) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("add_animation");
  args["name"] = JsonValue("hero_walk");
  args["animation"] = JsonValue("walk");
  JsonValue result = call("update_spriteframes", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result,
      "memory resource not found: hero_walk (create it with "
      "create_spriteframes first)");
}

TEST_F(AnimationSpriteSuite, UpdateSpriteframesAddFrameMissingTexture) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("add_frame");
  args["name"] = JsonValue("hero_walk");
  args["animation"] = JsonValue("walk");
  JsonValue result = call("update_spriteframes", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: texture");
}

TEST_F(AnimationSpriteSuite, UpdateSpriteframesAddFrameHframesNotPositive) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("add_frame");
  args["name"] = JsonValue("hero_walk");
  args["animation"] = JsonValue("walk");
  args["texture"] = JsonValue("res://frame.png");
  args["hframes"] = JsonValue(0);
  JsonValue result = call("update_spriteframes", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "invalid parameter: hframes must be a positive integer");
}

TEST_F(AnimationSpriteSuite, UpdateSpriteframesAddFrameGridTooLarge) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("add_frame");
  args["name"] = JsonValue("hero_walk");
  args["animation"] = JsonValue("walk");
  args["texture"] = JsonValue("res://frame.png");
  args["hframes"] = JsonValue(200);
  args["vframes"] = JsonValue(100);
  JsonValue result = call("update_spriteframes", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result,
      "invalid parameters: hframes*vframes exceeds the grid limit");
}

} // namespace
