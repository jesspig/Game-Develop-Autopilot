#include <gtest/gtest.h>

#include "util/json_value.hpp"

#include <string>

#include "integration/harness.hpp"

namespace {

using gda_integration::IntegrationHarnessWithAllow;
using JsonValue = game_develop_autopilot::util::JsonValue;

class PhysicsNavSuite : public IntegrationHarnessWithAllow {
 public:
  PhysicsNavSuite() : IntegrationHarnessWithAllow("write") {}
};

TEST_F(PhysicsNavSuite, GetPhysics2dSpaceDirectStateMissingSpaceRid) {
  expect_error_exact(call("get_physics_2d_space_direct_state", empty_args()), "missing required parameter: space_rid");
}
TEST_F(PhysicsNavSuite, GetPhysics2dSpaceDirectStateSpaceRidWrongType) {
  JsonValue args = empty_args();
  args["space_rid"] = JsonValue("x");
  expect_error_exact(call("get_physics_2d_space_direct_state", args), "invalid parameter: space_rid must be an integer");
}
TEST_F(PhysicsNavSuite, GetPhysics2dSpaceDirectStateUnknownParam) {
  JsonValue args = empty_args();
  args["space_rid"] = JsonValue(1);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("get_physics_2d_space_direct_state", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, PhysicsQueryMissingDimension) {
  expect_error_exact(call("physics_query", empty_args()), "missing required parameter: dimension");
}
TEST_F(PhysicsNavSuite, PhysicsQueryMissingMode) {
  JsonValue args = empty_args();
  args["dimension"] = JsonValue(1);
  expect_error_exact(call("physics_query", args), "missing required parameter: mode");
}
TEST_F(PhysicsNavSuite, PhysicsQueryDimensionWrongType) {
  JsonValue args = empty_args();
  args["dimension"] = JsonValue("x");
  expect_error_exact(call("physics_query", args), "invalid parameter: dimension must be an integer");
}
TEST_F(PhysicsNavSuite, PhysicsQueryUnknownParam) {
  JsonValue args = empty_args();
  args["dimension"] = JsonValue(1);
  args["mode"] = JsonValue("x");
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("physics_query", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, SetPhysics2dBodyModeMissingRid) {
  expect_error_exact(call("set_physics_2d_body_mode", empty_args()), "missing required parameter: rid");
}
TEST_F(PhysicsNavSuite, SetPhysics2dBodyModeMissingMode) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  expect_error_exact(call("set_physics_2d_body_mode", args), "missing required parameter: mode");
}
TEST_F(PhysicsNavSuite, SetPhysics2dBodyModeRidWrongType) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue("x");
  expect_error_exact(call("set_physics_2d_body_mode", args), "invalid parameter: rid must be an integer");
}
TEST_F(PhysicsNavSuite, SetPhysics2dBodyModeUnknownParam) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["mode"] = JsonValue(1);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("set_physics_2d_body_mode", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, ApplyPhysics2dBodyForceMissingRid) {
  expect_error_exact(call("apply_physics_2d_body_force", empty_args()), "missing required parameter: rid");
}
TEST_F(PhysicsNavSuite, ApplyPhysics2dBodyForceMissingForce) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  expect_error_exact(call("apply_physics_2d_body_force", args), "missing required parameter: force");
}
TEST_F(PhysicsNavSuite, ApplyPhysics2dBodyForceRidWrongType) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue("x");
  expect_error_exact(call("apply_physics_2d_body_force", args), "invalid parameter: rid must be an integer");
}
TEST_F(PhysicsNavSuite, ApplyPhysics2dBodyForceUnknownParam) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["force"] = JsonValue(JsonValue::object_tag);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("apply_physics_2d_body_force", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, ApplyPhysics2dBodyImpulseMissingRid) {
  expect_error_exact(call("apply_physics_2d_body_impulse", empty_args()), "missing required parameter: rid");
}
TEST_F(PhysicsNavSuite, ApplyPhysics2dBodyImpulseMissingImpulse) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  expect_error_exact(call("apply_physics_2d_body_impulse", args), "missing required parameter: impulse");
}
TEST_F(PhysicsNavSuite, ApplyPhysics2dBodyImpulseRidWrongType) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue("x");
  expect_error_exact(call("apply_physics_2d_body_impulse", args), "invalid parameter: rid must be an integer");
}
TEST_F(PhysicsNavSuite, ApplyPhysics2dBodyImpulseUnknownParam) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["impulse"] = JsonValue(JsonValue::object_tag);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("apply_physics_2d_body_impulse", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, SetPhysics2dBodyStateMissingRid) {
  expect_error_exact(call("set_physics_2d_body_state", empty_args()), "missing required parameter: rid");
}
TEST_F(PhysicsNavSuite, SetPhysics2dBodyStateMissingState) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  expect_error_exact(call("set_physics_2d_body_state", args), "missing required parameter: state");
}
TEST_F(PhysicsNavSuite, SetPhysics2dBodyStateMissingValue) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["state"] = JsonValue(1);
  expect_error_exact(call("set_physics_2d_body_state", args), "missing required parameter: value");
}
TEST_F(PhysicsNavSuite, SetPhysics2dBodyStateRidWrongType) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue("x");
  expect_error_exact(call("set_physics_2d_body_state", args), "invalid parameter: rid must be an integer");
}
TEST_F(PhysicsNavSuite, SetPhysics2dBodyStateUnknownParam) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["state"] = JsonValue(1);
  args["value"] = JsonValue(1);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("set_physics_2d_body_state", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, GetPhysics2dBodyStateMissingRid) {
  expect_error_exact(call("get_physics_2d_body_state", empty_args()), "missing required parameter: rid");
}
TEST_F(PhysicsNavSuite, GetPhysics2dBodyStateMissingState) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  expect_error_exact(call("get_physics_2d_body_state", args), "missing required parameter: state");
}
TEST_F(PhysicsNavSuite, GetPhysics2dBodyStateRidWrongType) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue("x");
  expect_error_exact(call("get_physics_2d_body_state", args), "invalid parameter: rid must be an integer");
}
TEST_F(PhysicsNavSuite, GetPhysics2dBodyStateUnknownParam) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["state"] = JsonValue(1);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("get_physics_2d_body_state", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, CreatePhysics2dJointMissingType) {
  expect_error_exact(call("create_physics_2d_joint", empty_args()), "missing required parameter: type");
}
TEST_F(PhysicsNavSuite, CreatePhysics2dJointTypeWrongType) {
  JsonValue args = empty_args();
  args["type"] = JsonValue(1);
  expect_error_exact(call("create_physics_2d_joint", args), "invalid parameter: type must be a string");
}
TEST_F(PhysicsNavSuite, CreatePhysics2dJointUnknownParam) {
  JsonValue args = empty_args();
  args["type"] = JsonValue("x");
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("create_physics_2d_joint", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, SetPhysics2dAreaMonitorableMissingRid) {
  expect_error_exact(call("set_physics_2d_area_monitorable", empty_args()), "missing required parameter: rid");
}
TEST_F(PhysicsNavSuite, SetPhysics2dAreaMonitorableMissingMonitorable) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  expect_error_exact(call("set_physics_2d_area_monitorable", args), "missing required parameter: monitorable");
}
TEST_F(PhysicsNavSuite, SetPhysics2dAreaMonitorableRidWrongType) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue("x");
  expect_error_exact(call("set_physics_2d_area_monitorable", args), "invalid parameter: rid must be an integer");
}
TEST_F(PhysicsNavSuite, SetPhysics2dAreaMonitorableUnknownParam) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["monitorable"] = JsonValue(true);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("set_physics_2d_area_monitorable", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, SetPhysics2dShapeDataMissingRid) {
  expect_error_exact(call("set_physics_2d_shape_data", empty_args()), "missing required parameter: rid");
}
TEST_F(PhysicsNavSuite, SetPhysics2dShapeDataMissingData) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  expect_error_exact(call("set_physics_2d_shape_data", args), "missing required parameter: data");
}
TEST_F(PhysicsNavSuite, SetPhysics2dShapeDataRidWrongType) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue("x");
  expect_error_exact(call("set_physics_2d_shape_data", args), "invalid parameter: rid must be an integer");
}
TEST_F(PhysicsNavSuite, SetPhysics2dShapeDataUnknownParam) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["data"] = JsonValue(JsonValue::object_tag);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("set_physics_2d_shape_data", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, GetPhysics3dSpaceDirectStateMissingSpaceRid) {
  expect_error_exact(call("get_physics_3d_space_direct_state", empty_args()), "missing required parameter: space_rid");
}
TEST_F(PhysicsNavSuite, GetPhysics3dSpaceDirectStateSpaceRidWrongType) {
  JsonValue args = empty_args();
  args["space_rid"] = JsonValue("x");
  expect_error_exact(call("get_physics_3d_space_direct_state", args), "invalid parameter: space_rid must be an integer");
}
TEST_F(PhysicsNavSuite, GetPhysics3dSpaceDirectStateUnknownParam) {
  JsonValue args = empty_args();
  args["space_rid"] = JsonValue(1);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("get_physics_3d_space_direct_state", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, SetPhysics3dBodyModeMissingRid) {
  expect_error_exact(call("set_physics_3d_body_mode", empty_args()), "missing required parameter: rid");
}
TEST_F(PhysicsNavSuite, SetPhysics3dBodyModeMissingMode) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  expect_error_exact(call("set_physics_3d_body_mode", args), "missing required parameter: mode");
}
TEST_F(PhysicsNavSuite, SetPhysics3dBodyModeRidWrongType) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue("x");
  expect_error_exact(call("set_physics_3d_body_mode", args), "invalid parameter: rid must be an integer");
}
TEST_F(PhysicsNavSuite, SetPhysics3dBodyModeUnknownParam) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["mode"] = JsonValue(1);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("set_physics_3d_body_mode", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, ApplyPhysics3dBodyForceMissingRid) {
  expect_error_exact(call("apply_physics_3d_body_force", empty_args()), "missing required parameter: rid");
}
TEST_F(PhysicsNavSuite, ApplyPhysics3dBodyForceMissingForce) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  expect_error_exact(call("apply_physics_3d_body_force", args), "missing required parameter: force");
}
TEST_F(PhysicsNavSuite, ApplyPhysics3dBodyForceRidWrongType) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue("x");
  expect_error_exact(call("apply_physics_3d_body_force", args), "invalid parameter: rid must be an integer");
}
TEST_F(PhysicsNavSuite, ApplyPhysics3dBodyForceUnknownParam) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["force"] = JsonValue(JsonValue::object_tag);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("apply_physics_3d_body_force", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, ApplyPhysics3dBodyImpulseMissingRid) {
  expect_error_exact(call("apply_physics_3d_body_impulse", empty_args()), "missing required parameter: rid");
}
TEST_F(PhysicsNavSuite, ApplyPhysics3dBodyImpulseMissingImpulse) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  expect_error_exact(call("apply_physics_3d_body_impulse", args), "missing required parameter: impulse");
}
TEST_F(PhysicsNavSuite, ApplyPhysics3dBodyImpulseRidWrongType) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue("x");
  expect_error_exact(call("apply_physics_3d_body_impulse", args), "invalid parameter: rid must be an integer");
}
TEST_F(PhysicsNavSuite, ApplyPhysics3dBodyImpulseUnknownParam) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["impulse"] = JsonValue(JsonValue::object_tag);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("apply_physics_3d_body_impulse", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, SetPhysics3dBodyStateMissingRid) {
  expect_error_exact(call("set_physics_3d_body_state", empty_args()), "missing required parameter: rid");
}
TEST_F(PhysicsNavSuite, SetPhysics3dBodyStateMissingState) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  expect_error_exact(call("set_physics_3d_body_state", args), "missing required parameter: state");
}
TEST_F(PhysicsNavSuite, SetPhysics3dBodyStateMissingValue) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["state"] = JsonValue(1);
  expect_error_exact(call("set_physics_3d_body_state", args), "missing required parameter: value");
}
TEST_F(PhysicsNavSuite, SetPhysics3dBodyStateRidWrongType) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue("x");
  expect_error_exact(call("set_physics_3d_body_state", args), "invalid parameter: rid must be an integer");
}
TEST_F(PhysicsNavSuite, SetPhysics3dBodyStateUnknownParam) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["state"] = JsonValue(1);
  args["value"] = JsonValue(1);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("set_physics_3d_body_state", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, GetPhysics3dBodyStateMissingRid) {
  expect_error_exact(call("get_physics_3d_body_state", empty_args()), "missing required parameter: rid");
}
TEST_F(PhysicsNavSuite, GetPhysics3dBodyStateMissingState) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  expect_error_exact(call("get_physics_3d_body_state", args), "missing required parameter: state");
}
TEST_F(PhysicsNavSuite, GetPhysics3dBodyStateRidWrongType) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue("x");
  expect_error_exact(call("get_physics_3d_body_state", args), "invalid parameter: rid must be an integer");
}
TEST_F(PhysicsNavSuite, GetPhysics3dBodyStateUnknownParam) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["state"] = JsonValue(1);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("get_physics_3d_body_state", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, CreatePhysics3dJointMissingType) {
  expect_error_exact(call("create_physics_3d_joint", empty_args()), "missing required parameter: type");
}
TEST_F(PhysicsNavSuite, CreatePhysics3dJointMissingBodyARid) {
  JsonValue args = empty_args();
  args["type"] = JsonValue("x");
  expect_error_exact(call("create_physics_3d_joint", args), "missing required parameter: body_a_rid");
}
TEST_F(PhysicsNavSuite, CreatePhysics3dJointTypeWrongType) {
  JsonValue args = empty_args();
  args["type"] = JsonValue(1);
  expect_error_exact(call("create_physics_3d_joint", args), "invalid parameter: type must be a string");
}
TEST_F(PhysicsNavSuite, CreatePhysics3dJointUnknownParam) {
  JsonValue args = empty_args();
  args["type"] = JsonValue("x");
  args["body_a_rid"] = JsonValue(1);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("create_physics_3d_joint", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, SetPhysics3dAreaMonitorableMissingRid) {
  expect_error_exact(call("set_physics_3d_area_monitorable", empty_args()), "missing required parameter: rid");
}
TEST_F(PhysicsNavSuite, SetPhysics3dAreaMonitorableMissingMonitorable) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  expect_error_exact(call("set_physics_3d_area_monitorable", args), "missing required parameter: monitorable");
}
TEST_F(PhysicsNavSuite, SetPhysics3dAreaMonitorableRidWrongType) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue("x");
  expect_error_exact(call("set_physics_3d_area_monitorable", args), "invalid parameter: rid must be an integer");
}
TEST_F(PhysicsNavSuite, SetPhysics3dAreaMonitorableUnknownParam) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["monitorable"] = JsonValue(true);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("set_physics_3d_area_monitorable", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, ApplyPhysics3dBodyTorqueMissingRid) {
  expect_error_exact(call("apply_physics_3d_body_torque", empty_args()), "missing required parameter: rid");
}
TEST_F(PhysicsNavSuite, ApplyPhysics3dBodyTorqueMissingTorque) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  expect_error_exact(call("apply_physics_3d_body_torque", args), "missing required parameter: torque");
}
TEST_F(PhysicsNavSuite, ApplyPhysics3dBodyTorqueRidWrongType) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue("x");
  expect_error_exact(call("apply_physics_3d_body_torque", args), "invalid parameter: rid must be an integer");
}
TEST_F(PhysicsNavSuite, ApplyPhysics3dBodyTorqueUnknownParam) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["torque"] = JsonValue(JsonValue::object_tag);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("apply_physics_3d_body_torque", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, SetPhysics3dBodyAxisLockMissingRid) {
  expect_error_exact(call("set_physics_3d_body_axis_lock", empty_args()), "missing required parameter: rid");
}
TEST_F(PhysicsNavSuite, SetPhysics3dBodyAxisLockMissingAxis) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  expect_error_exact(call("set_physics_3d_body_axis_lock", args), "missing required parameter: axis");
}
TEST_F(PhysicsNavSuite, SetPhysics3dBodyAxisLockMissingLock) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["axis"] = JsonValue(1);
  expect_error_exact(call("set_physics_3d_body_axis_lock", args), "missing required parameter: lock");
}
TEST_F(PhysicsNavSuite, SetPhysics3dBodyAxisLockRidWrongType) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue("x");
  expect_error_exact(call("set_physics_3d_body_axis_lock", args), "invalid parameter: rid must be an integer");
}
TEST_F(PhysicsNavSuite, SetPhysics3dBodyAxisLockUnknownParam) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["axis"] = JsonValue(1);
  args["lock"] = JsonValue(true);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("set_physics_3d_body_axis_lock", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, AddPhysics3dBodyCollisionExceptionMissingRid) {
  expect_error_exact(call("add_physics_3d_body_collision_exception", empty_args()), "missing required parameter: rid");
}
TEST_F(PhysicsNavSuite, AddPhysics3dBodyCollisionExceptionMissingExceptedBodyRid) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  expect_error_exact(call("add_physics_3d_body_collision_exception", args), "missing required parameter: excepted_body_rid");
}
TEST_F(PhysicsNavSuite, AddPhysics3dBodyCollisionExceptionRidWrongType) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue("x");
  expect_error_exact(call("add_physics_3d_body_collision_exception", args), "invalid parameter: rid must be an integer");
}
TEST_F(PhysicsNavSuite, AddPhysics3dBodyCollisionExceptionUnknownParam) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["excepted_body_rid"] = JsonValue(1);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("add_physics_3d_body_collision_exception", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, RemovePhysics3dBodyCollisionExceptionMissingRid) {
  expect_error_exact(call("remove_physics_3d_body_collision_exception", empty_args()), "missing required parameter: rid");
}
TEST_F(PhysicsNavSuite, RemovePhysics3dBodyCollisionExceptionMissingExceptedBodyRid) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  expect_error_exact(call("remove_physics_3d_body_collision_exception", args), "missing required parameter: excepted_body_rid");
}
TEST_F(PhysicsNavSuite, RemovePhysics3dBodyCollisionExceptionRidWrongType) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue("x");
  expect_error_exact(call("remove_physics_3d_body_collision_exception", args), "invalid parameter: rid must be an integer");
}
TEST_F(PhysicsNavSuite, RemovePhysics3dBodyCollisionExceptionUnknownParam) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["excepted_body_rid"] = JsonValue(1);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("remove_physics_3d_body_collision_exception", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, SetPhysics3dJointParamMissingRid) {
  expect_error_exact(call("set_physics_3d_joint_param", empty_args()), "missing required parameter: rid");
}
TEST_F(PhysicsNavSuite, SetPhysics3dJointParamRidWrongType) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue("x");
  expect_error_exact(call("set_physics_3d_joint_param", args), "invalid parameter: rid must be an integer");
}
TEST_F(PhysicsNavSuite, SetPhysics3dJointParamUnknownParam) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("set_physics_3d_joint_param", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, SetPhysics3dAreaSpaceMissingRid) {
  expect_error_exact(call("set_physics_3d_area_space", empty_args()), "missing required parameter: rid");
}
TEST_F(PhysicsNavSuite, SetPhysics3dAreaSpaceMissingSpaceRid) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  expect_error_exact(call("set_physics_3d_area_space", args), "missing required parameter: space_rid");
}
TEST_F(PhysicsNavSuite, SetPhysics3dAreaSpaceRidWrongType) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue("x");
  expect_error_exact(call("set_physics_3d_area_space", args), "invalid parameter: rid must be an integer");
}
TEST_F(PhysicsNavSuite, SetPhysics3dAreaSpaceUnknownParam) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["space_rid"] = JsonValue(1);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("set_physics_3d_area_space", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, SetPhysics3dSpaceSolverIterationsMissingRid) {
  expect_error_exact(call("set_physics_3d_space_solver_iterations", empty_args()), "missing required parameter: rid");
}
TEST_F(PhysicsNavSuite, SetPhysics3dSpaceSolverIterationsRidWrongType) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue("x");
  expect_error_exact(call("set_physics_3d_space_solver_iterations", args), "invalid parameter: rid must be an integer");
}
TEST_F(PhysicsNavSuite, SetPhysics3dSpaceSolverIterationsUnknownParam) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("set_physics_3d_space_solver_iterations", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, SetPhysics3dSpaceSolverParamsMissingRid) {
  expect_error_exact(call("set_physics_3d_space_solver_params", empty_args()), "missing required parameter: rid");
}
TEST_F(PhysicsNavSuite, SetPhysics3dSpaceSolverParamsRidWrongType) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue("x");
  expect_error_exact(call("set_physics_3d_space_solver_params", args), "invalid parameter: rid must be an integer");
}
TEST_F(PhysicsNavSuite, SetPhysics3dSpaceSolverParamsUnknownParam) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("set_physics_3d_space_solver_params", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, SetPhysics3dSoftBodyMeshMissingRid) {
  expect_error_exact(call("set_physics_3d_soft_body_mesh", empty_args()), "missing required parameter: rid");
}
TEST_F(PhysicsNavSuite, SetPhysics3dSoftBodyMeshMissingMeshRid) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  expect_error_exact(call("set_physics_3d_soft_body_mesh", args), "missing required parameter: mesh_rid");
}
TEST_F(PhysicsNavSuite, SetPhysics3dSoftBodyMeshRidWrongType) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue("x");
  expect_error_exact(call("set_physics_3d_soft_body_mesh", args), "invalid parameter: rid must be an integer");
}
TEST_F(PhysicsNavSuite, SetPhysics3dSoftBodyMeshUnknownParam) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["mesh_rid"] = JsonValue(1);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("set_physics_3d_soft_body_mesh", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, SetPhysics3dShapeDataMissingRid) {
  expect_error_exact(call("set_physics_3d_shape_data", empty_args()), "missing required parameter: rid");
}
TEST_F(PhysicsNavSuite, SetPhysics3dShapeDataMissingData) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  expect_error_exact(call("set_physics_3d_shape_data", args), "missing required parameter: data");
}
TEST_F(PhysicsNavSuite, SetPhysics3dShapeDataRidWrongType) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue("x");
  expect_error_exact(call("set_physics_3d_shape_data", args), "invalid parameter: rid must be an integer");
}
TEST_F(PhysicsNavSuite, SetPhysics3dShapeDataUnknownParam) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["data"] = JsonValue(JsonValue::object_tag);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("set_physics_3d_shape_data", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, AddPhysics3dBodyShapeMissingRid) {
  expect_error_exact(call("add_physics_3d_body_shape", empty_args()), "missing required parameter: rid");
}
TEST_F(PhysicsNavSuite, AddPhysics3dBodyShapeMissingShapeRid) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  expect_error_exact(call("add_physics_3d_body_shape", args), "missing required parameter: shape_rid");
}
TEST_F(PhysicsNavSuite, AddPhysics3dBodyShapeRidWrongType) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue("x");
  expect_error_exact(call("add_physics_3d_body_shape", args), "invalid parameter: rid must be an integer");
}
TEST_F(PhysicsNavSuite, AddPhysics3dBodyShapeUnknownParam) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["shape_rid"] = JsonValue(1);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("add_physics_3d_body_shape", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, SetPhysics3dBodyParamMissingRid) {
  expect_error_exact(call("set_physics_3d_body_param", empty_args()), "missing required parameter: rid");
}
TEST_F(PhysicsNavSuite, SetPhysics3dBodyParamMissingParam) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  expect_error_exact(call("set_physics_3d_body_param", args), "missing required parameter: param");
}
TEST_F(PhysicsNavSuite, SetPhysics3dBodyParamMissingValue) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["param"] = JsonValue(1);
  expect_error_exact(call("set_physics_3d_body_param", args), "missing required parameter: value");
}
TEST_F(PhysicsNavSuite, SetPhysics3dBodyParamRidWrongType) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue("x");
  expect_error_exact(call("set_physics_3d_body_param", args), "invalid parameter: rid must be an integer");
}
TEST_F(PhysicsNavSuite, SetPhysics3dBodyParamUnknownParam) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["param"] = JsonValue(1);
  args["value"] = JsonValue(1);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("set_physics_3d_body_param", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, SetPhysics3dAreaParamMissingRid) {
  expect_error_exact(call("set_physics_3d_area_param", empty_args()), "missing required parameter: rid");
}
TEST_F(PhysicsNavSuite, SetPhysics3dAreaParamMissingParam) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  expect_error_exact(call("set_physics_3d_area_param", args), "missing required parameter: param");
}
TEST_F(PhysicsNavSuite, SetPhysics3dAreaParamMissingValue) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["param"] = JsonValue(1);
  expect_error_exact(call("set_physics_3d_area_param", args), "missing required parameter: value");
}
TEST_F(PhysicsNavSuite, SetPhysics3dAreaParamRidWrongType) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue("x");
  expect_error_exact(call("set_physics_3d_area_param", args), "invalid parameter: rid must be an integer");
}
TEST_F(PhysicsNavSuite, SetPhysics3dAreaParamUnknownParam) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["param"] = JsonValue(1);
  args["value"] = JsonValue(1);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("set_physics_3d_area_param", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, SetPhysics3dSpaceParamMissingSpaceRid) {
  expect_error_exact(call("set_physics_3d_space_param", empty_args()), "missing required parameter: space_rid");
}
TEST_F(PhysicsNavSuite, SetPhysics3dSpaceParamMissingParam) {
  JsonValue args = empty_args();
  args["space_rid"] = JsonValue(1);
  expect_error_exact(call("set_physics_3d_space_param", args), "missing required parameter: param");
}
TEST_F(PhysicsNavSuite, SetPhysics3dSpaceParamMissingValue) {
  JsonValue args = empty_args();
  args["space_rid"] = JsonValue(1);
  args["param"] = JsonValue(1);
  expect_error_exact(call("set_physics_3d_space_param", args), "missing required parameter: value");
}
TEST_F(PhysicsNavSuite, SetPhysics3dSpaceParamSpaceRidWrongType) {
  JsonValue args = empty_args();
  args["space_rid"] = JsonValue("x");
  expect_error_exact(call("set_physics_3d_space_param", args), "invalid parameter: space_rid must be an integer");
}
TEST_F(PhysicsNavSuite, SetPhysics3dSpaceParamUnknownParam) {
  JsonValue args = empty_args();
  args["space_rid"] = JsonValue(1);
  args["param"] = JsonValue(1);
  args["value"] = JsonValue(1);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("set_physics_3d_space_param", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, SetPhysics3dAreaTransformMissingRid) {
  expect_error_exact(call("set_physics_3d_area_transform", empty_args()), "missing required parameter: rid");
}
TEST_F(PhysicsNavSuite, SetPhysics3dAreaTransformMissingTransform) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  expect_error_exact(call("set_physics_3d_area_transform", args), "missing required parameter: transform");
}
TEST_F(PhysicsNavSuite, SetPhysics3dAreaTransformRidWrongType) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue("x");
  expect_error_exact(call("set_physics_3d_area_transform", args), "invalid parameter: rid must be an integer");
}
TEST_F(PhysicsNavSuite, SetPhysics3dAreaTransformUnknownParam) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["transform"] = JsonValue(JsonValue::object_tag);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("set_physics_3d_area_transform", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, SetPhysics3dBodyTransformMissingRid) {
  expect_error_exact(call("set_physics_3d_body_transform", empty_args()), "missing required parameter: rid");
}
TEST_F(PhysicsNavSuite, SetPhysics3dBodyTransformMissingTransform) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  expect_error_exact(call("set_physics_3d_body_transform", args), "missing required parameter: transform");
}
TEST_F(PhysicsNavSuite, SetPhysics3dBodyTransformRidWrongType) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue("x");
  expect_error_exact(call("set_physics_3d_body_transform", args), "invalid parameter: rid must be an integer");
}
TEST_F(PhysicsNavSuite, SetPhysics3dBodyTransformUnknownParam) {
  JsonValue args = empty_args();
  args["rid"] = JsonValue(1);
  args["transform"] = JsonValue(JsonValue::object_tag);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("set_physics_3d_body_transform", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, GetPhysicsNodeRidMissingPath) {
  expect_error_exact(call("get_physics_node_rid", empty_args()), "missing required parameter: path");
}
TEST_F(PhysicsNavSuite, GetPhysicsNodeRidPathWrongType) {
  JsonValue args = empty_args();
  args["path"] = JsonValue(1);
  expect_error_exact(call("get_physics_node_rid", args), "invalid parameter: path must be a string");
}
TEST_F(PhysicsNavSuite, GetPhysicsNodeRidUnknownParam) {
  JsonValue args = empty_args();
  args["path"] = JsonValue("x");
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("get_physics_node_rid", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, GetDebugObjectInfoMissingObjectId) {
  expect_error_exact(call("get_debug_object_info", empty_args()), "missing required parameter: object_id");
}
TEST_F(PhysicsNavSuite, GetDebugObjectInfoObjectIdWrongType) {
  JsonValue args = empty_args();
  args["object_id"] = JsonValue("x");
  expect_error_exact(call("get_debug_object_info", args), "invalid parameter: object_id must be an integer");
}
TEST_F(PhysicsNavSuite, GetDebugObjectInfoUnknownParam) {
  JsonValue args = empty_args();
  args["object_id"] = JsonValue(1);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("get_debug_object_info", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, SetPhysicsBodyBundleMissingDimension) {
  expect_error_exact(call("set_physics_body_bundle", empty_args()), "missing required parameter: dimension");
}
TEST_F(PhysicsNavSuite, SetPhysicsBodyBundleMissingBodyType) {
  JsonValue args = empty_args();
  args["dimension"] = JsonValue("x");
  expect_error_exact(call("set_physics_body_bundle", args), "missing required parameter: body_type");
}
TEST_F(PhysicsNavSuite, SetPhysicsBodyBundleMissingShape) {
  JsonValue args = empty_args();
  args["dimension"] = JsonValue("x");
  args["body_type"] = JsonValue("x");
  expect_error_exact(call("set_physics_body_bundle", args), "missing required parameter: shape");
}
TEST_F(PhysicsNavSuite, SetPhysicsBodyBundleDimensionWrongType) {
  JsonValue args = empty_args();
  args["dimension"] = JsonValue(1);
  expect_error_exact(call("set_physics_body_bundle", args), "invalid parameter: dimension must be a string");
}
TEST_F(PhysicsNavSuite, SetPhysicsBodyBundleUnknownParam) {
  JsonValue args = empty_args();
  args["dimension"] = JsonValue("x");
  args["body_type"] = JsonValue("x");
  args["shape"] = JsonValue(JsonValue::object_tag);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("set_physics_body_bundle", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, CreateCollisionShapeMissingDim) {
  expect_error_exact(call("create_collision_shape", empty_args()), "missing required parameter: dim");
}
TEST_F(PhysicsNavSuite, CreateCollisionShapeMissingShape) {
  JsonValue args = empty_args();
  args["dim"] = JsonValue("x");
  expect_error_exact(call("create_collision_shape", args), "missing required parameter: shape");
}
TEST_F(PhysicsNavSuite, CreateCollisionShapeMissingParams) {
  JsonValue args = empty_args();
  args["dim"] = JsonValue("x");
  args["shape"] = JsonValue("x");
  expect_error_exact(call("create_collision_shape", args), "missing required parameter: params");
}
TEST_F(PhysicsNavSuite, CreateCollisionShapeDimWrongType) {
  JsonValue args = empty_args();
  args["dim"] = JsonValue(1);
  expect_error_exact(call("create_collision_shape", args), "invalid parameter: dim must be a string");
}
TEST_F(PhysicsNavSuite, CreateCollisionShapeUnknownParam) {
  JsonValue args = empty_args();
  args["dim"] = JsonValue("x");
  args["shape"] = JsonValue("x");
  args["params"] = JsonValue(JsonValue::object_tag);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("create_collision_shape", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, AssignCollisionShapeMissingNodePath) {
  expect_error_exact(call("assign_collision_shape", empty_args()), "missing required parameter: node_path");
}
TEST_F(PhysicsNavSuite, AssignCollisionShapeMissingShapeRef) {
  JsonValue args = empty_args();
  args["node_path"] = JsonValue("x");
  expect_error_exact(call("assign_collision_shape", args), "missing required parameter: shape_ref");
}
TEST_F(PhysicsNavSuite, AssignCollisionShapeNodePathWrongType) {
  JsonValue args = empty_args();
  args["node_path"] = JsonValue(1);
  expect_error_exact(call("assign_collision_shape", args), "invalid parameter: node_path must be a string");
}
TEST_F(PhysicsNavSuite, AssignCollisionShapeUnknownParam) {
  JsonValue args = empty_args();
  args["node_path"] = JsonValue("x");
  args["shape_ref"] = JsonValue(JsonValue::object_tag);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("assign_collision_shape", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, CreateNav2dRegionMissingMapRid) {
  expect_error_exact(call("create_nav_2d_region", empty_args()), "missing required parameter: map_rid");
}
TEST_F(PhysicsNavSuite, CreateNav2dRegionMapRidWrongType) {
  JsonValue args = empty_args();
  args["map_rid"] = JsonValue("x");
  expect_error_exact(call("create_nav_2d_region", args), "invalid parameter: map_rid must be an integer");
}
TEST_F(PhysicsNavSuite, CreateNav2dRegionUnknownParam) {
  JsonValue args = empty_args();
  args["map_rid"] = JsonValue(1);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("create_nav_2d_region", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, CreateNav2dAgentMissingMapRid) {
  expect_error_exact(call("create_nav_2d_agent", empty_args()), "missing required parameter: map_rid");
}
TEST_F(PhysicsNavSuite, CreateNav2dAgentMissingPosition) {
  JsonValue args = empty_args();
  args["map_rid"] = JsonValue(1);
  expect_error_exact(call("create_nav_2d_agent", args), "missing required parameter: position");
}
TEST_F(PhysicsNavSuite, CreateNav2dAgentMapRidWrongType) {
  JsonValue args = empty_args();
  args["map_rid"] = JsonValue("x");
  expect_error_exact(call("create_nav_2d_agent", args), "invalid parameter: map_rid must be an integer");
}
TEST_F(PhysicsNavSuite, CreateNav2dAgentUnknownParam) {
  JsonValue args = empty_args();
  args["map_rid"] = JsonValue(1);
  args["position"] = JsonValue(JsonValue::object_tag);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("create_nav_2d_agent", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, SetNav2dAgentVelocityMissingAgentRid) {
  expect_error_exact(call("set_nav_2d_agent_velocity", empty_args()), "missing required parameter: agent_rid");
}
TEST_F(PhysicsNavSuite, SetNav2dAgentVelocityMissingVelocity) {
  JsonValue args = empty_args();
  args["agent_rid"] = JsonValue(1);
  expect_error_exact(call("set_nav_2d_agent_velocity", args), "missing required parameter: velocity");
}
TEST_F(PhysicsNavSuite, SetNav2dAgentVelocityAgentRidWrongType) {
  JsonValue args = empty_args();
  args["agent_rid"] = JsonValue("x");
  expect_error_exact(call("set_nav_2d_agent_velocity", args), "invalid parameter: agent_rid must be an integer");
}
TEST_F(PhysicsNavSuite, SetNav2dAgentVelocityUnknownParam) {
  JsonValue args = empty_args();
  args["agent_rid"] = JsonValue(1);
  args["velocity"] = JsonValue(JsonValue::object_tag);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("set_nav_2d_agent_velocity", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, SetNav3dMapCellSizeMissingMapRid) {
  expect_error_exact(call("set_nav_3d_map_cell_size", empty_args()), "missing required parameter: map_rid");
}
TEST_F(PhysicsNavSuite, SetNav3dMapCellSizeMissingCellSize) {
  JsonValue args = empty_args();
  args["map_rid"] = JsonValue(1);
  expect_error_exact(call("set_nav_3d_map_cell_size", args), "missing required parameter: cell_size");
}
TEST_F(PhysicsNavSuite, SetNav3dMapCellSizeMapRidWrongType) {
  JsonValue args = empty_args();
  args["map_rid"] = JsonValue("x");
  expect_error_exact(call("set_nav_3d_map_cell_size", args), "invalid parameter: map_rid must be an integer");
}
TEST_F(PhysicsNavSuite, SetNav3dMapCellSizeUnknownParam) {
  JsonValue args = empty_args();
  args["map_rid"] = JsonValue(1);
  args["cell_size"] = JsonValue(1);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("set_nav_3d_map_cell_size", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, CreateNav3dRegionMissingMapRid) {
  expect_error_exact(call("create_nav_3d_region", empty_args()), "missing required parameter: map_rid");
}
TEST_F(PhysicsNavSuite, CreateNav3dRegionMapRidWrongType) {
  JsonValue args = empty_args();
  args["map_rid"] = JsonValue("x");
  expect_error_exact(call("create_nav_3d_region", args), "invalid parameter: map_rid must be an integer");
}
TEST_F(PhysicsNavSuite, CreateNav3dRegionUnknownParam) {
  JsonValue args = empty_args();
  args["map_rid"] = JsonValue(1);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("create_nav_3d_region", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, SetNav3dRegionNavigationMeshMissingRegionRid) {
  expect_error_exact(call("set_nav_3d_region_navigation_mesh", empty_args()), "missing required parameter: region_rid");
}
TEST_F(PhysicsNavSuite, SetNav3dRegionNavigationMeshMissingMeshPath) {
  JsonValue args = empty_args();
  args["region_rid"] = JsonValue(1);
  expect_error_exact(call("set_nav_3d_region_navigation_mesh", args), "missing required parameter: mesh_path");
}
TEST_F(PhysicsNavSuite, SetNav3dRegionNavigationMeshRegionRidWrongType) {
  JsonValue args = empty_args();
  args["region_rid"] = JsonValue("x");
  expect_error_exact(call("set_nav_3d_region_navigation_mesh", args), "invalid parameter: region_rid must be an integer");
}
TEST_F(PhysicsNavSuite, SetNav3dRegionNavigationMeshUnknownParam) {
  JsonValue args = empty_args();
  args["region_rid"] = JsonValue(1);
  args["mesh_path"] = JsonValue("x");
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("set_nav_3d_region_navigation_mesh", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, CreateNav3dAgentMissingMapRid) {
  expect_error_exact(call("create_nav_3d_agent", empty_args()), "missing required parameter: map_rid");
}
TEST_F(PhysicsNavSuite, CreateNav3dAgentMissingPosition) {
  JsonValue args = empty_args();
  args["map_rid"] = JsonValue(1);
  expect_error_exact(call("create_nav_3d_agent", args), "missing required parameter: position");
}
TEST_F(PhysicsNavSuite, CreateNav3dAgentMapRidWrongType) {
  JsonValue args = empty_args();
  args["map_rid"] = JsonValue("x");
  expect_error_exact(call("create_nav_3d_agent", args), "invalid parameter: map_rid must be an integer");
}
TEST_F(PhysicsNavSuite, CreateNav3dAgentUnknownParam) {
  JsonValue args = empty_args();
  args["map_rid"] = JsonValue(1);
  args["position"] = JsonValue(JsonValue::object_tag);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("create_nav_3d_agent", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, SetNav3dAgentVelocityMissingAgentRid) {
  expect_error_exact(call("set_nav_3d_agent_velocity", empty_args()), "missing required parameter: agent_rid");
}
TEST_F(PhysicsNavSuite, SetNav3dAgentVelocityMissingVelocity) {
  JsonValue args = empty_args();
  args["agent_rid"] = JsonValue(1);
  expect_error_exact(call("set_nav_3d_agent_velocity", args), "missing required parameter: velocity");
}
TEST_F(PhysicsNavSuite, SetNav3dAgentVelocityAgentRidWrongType) {
  JsonValue args = empty_args();
  args["agent_rid"] = JsonValue("x");
  expect_error_exact(call("set_nav_3d_agent_velocity", args), "invalid parameter: agent_rid must be an integer");
}
TEST_F(PhysicsNavSuite, SetNav3dAgentVelocityUnknownParam) {
  JsonValue args = empty_args();
  args["agent_rid"] = JsonValue(1);
  args["velocity"] = JsonValue(JsonValue::object_tag);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("set_nav_3d_agent_velocity", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, CreateNav3dObstacleMissingMapRid) {
  expect_error_exact(call("create_nav_3d_obstacle", empty_args()), "missing required parameter: map_rid");
}
TEST_F(PhysicsNavSuite, CreateNav3dObstacleMissingPosition) {
  JsonValue args = empty_args();
  args["map_rid"] = JsonValue(1);
  expect_error_exact(call("create_nav_3d_obstacle", args), "missing required parameter: position");
}
TEST_F(PhysicsNavSuite, CreateNav3dObstacleMapRidWrongType) {
  JsonValue args = empty_args();
  args["map_rid"] = JsonValue("x");
  expect_error_exact(call("create_nav_3d_obstacle", args), "invalid parameter: map_rid must be an integer");
}
TEST_F(PhysicsNavSuite, CreateNav3dObstacleUnknownParam) {
  JsonValue args = empty_args();
  args["map_rid"] = JsonValue(1);
  args["position"] = JsonValue(JsonValue::object_tag);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("create_nav_3d_obstacle", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, NavQueryMissingMode) {
  expect_error_exact(call("nav_query", empty_args()), "missing required parameter: mode");
}
TEST_F(PhysicsNavSuite, NavQueryMissingDimension) {
  JsonValue args = empty_args();
  args["mode"] = JsonValue("x");
  expect_error_exact(call("nav_query", args), "missing required parameter: dimension");
}
TEST_F(PhysicsNavSuite, NavQueryModeWrongType) {
  JsonValue args = empty_args();
  args["mode"] = JsonValue(1);
  expect_error_exact(call("nav_query", args), "invalid parameter: mode must be a string");
}
TEST_F(PhysicsNavSuite, NavQueryUnknownParam) {
  JsonValue args = empty_args();
  args["mode"] = JsonValue("x");
  args["dimension"] = JsonValue(1);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("nav_query", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, BakeNavigationMeshMissingNavmeshPath) {
  expect_error_exact(call("bake_navigation_mesh", empty_args()), "missing required parameter: navmesh_path");
}
TEST_F(PhysicsNavSuite, BakeNavigationMeshNavmeshPathWrongType) {
  JsonValue args = empty_args();
  args["navmesh_path"] = JsonValue(1);
  expect_error_exact(call("bake_navigation_mesh", args), "invalid parameter: navmesh_path must be a string");
}
TEST_F(PhysicsNavSuite, BakeNavigationMeshUnknownParam) {
  JsonValue args = empty_args();
  args["navmesh_path"] = JsonValue("x");
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("bake_navigation_mesh", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, CreateNav2dMapActiveWrongType) {
  JsonValue args = empty_args();
  args["active"] = JsonValue("x");
  expect_error_exact(call("create_nav_2d_map", args), "invalid parameter: active must be a boolean");
}
TEST_F(PhysicsNavSuite, CreateNav2dMapUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("create_nav_2d_map", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, CreateNav3dMapActiveWrongType) {
  JsonValue args = empty_args();
  args["active"] = JsonValue("x");
  expect_error_exact(call("create_nav_3d_map", args), "invalid parameter: active must be a boolean");
}
TEST_F(PhysicsNavSuite, CreateNav3dMapUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("create_nav_3d_map", args), "unknown parameter: bogus_param");
}
TEST_F(PhysicsNavSuite, AstarPathMissingAction) {
  expect_error_exact(call("astar_path", empty_args()), "missing required parameter: action");
}
TEST_F(PhysicsNavSuite, AstarPathMissingHandle) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("get_path");
  expect_error_exact(call("astar_path", args), "missing required parameter for action 'get_path': handle");
}
TEST_F(PhysicsNavSuite, AstarPathUnknownHandle) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("get_path");
  args["handle"] = JsonValue(999999);
  expect_error_exact(call("astar_path", args), "unknown astar handle 999999 — create one first with action=create");
}
TEST_F(PhysicsNavSuite, AstarPathUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("astar_path", args), "unknown parameter: bogus_param");
}
}
