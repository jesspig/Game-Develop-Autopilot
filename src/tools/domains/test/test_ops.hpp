#ifndef GDA_TEST_OPS_HPP
#define GDA_TEST_OPS_HPP

#include "util/json_value.hpp"

namespace game_develop_autopilot {
namespace test_ops {

game_develop_autopilot::util::JsonValue handle_run_gdscript_tests(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_run_gdscript_test_files(const game_develop_autopilot::util::JsonValue &args);

} // namespace test_ops
} // namespace game_develop_autopilot
#endif
