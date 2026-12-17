#ifndef GDA_DOC_OPS_HPP
#define GDA_DOC_OPS_HPP

#include "util/json_value.hpp"

namespace game_develop_autopilot {
namespace doc_ops {

game_develop_autopilot::util::JsonValue handle_get_class(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_search(const game_develop_autopilot::util::JsonValue &args);

} // namespace doc_ops
} // namespace game_develop_autopilot
#endif
