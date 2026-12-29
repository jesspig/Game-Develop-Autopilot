#pragma once

#include <functional>
#include <utility>

namespace game_develop_autopilot::runtime::game_bridge {

template <typename Id, typename Node, typename Lookup, typename Cancel>
inline std::function<void()> make_id_cancel_handler(Id id, Lookup &&lookup,
                                                    Cancel &&cancel) {
  return [id, lookup = std::forward<Lookup>(lookup),
          cancel = std::forward<Cancel>(cancel)]() {
    Node *target = lookup(id);
    if (target) cancel(target);
  };
}

} // namespace game_develop_autopilot::runtime::game_bridge
