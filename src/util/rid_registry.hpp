#ifndef GDA_RID_REGISTRY_HPP
#define GDA_RID_REGISTRY_HPP

#include <cstdint>
#include <functional>
#include <string>
#include <typeinfo>

#include <godot_cpp/core/gdextension_interface_loader.hpp>
#include <godot_cpp/variant/rid.hpp>
#include "util/error_util.hpp"
#include "util/json_value.hpp"
#include <atomic>
#include <mutex>
#include <unordered_map>

namespace game_develop_autopilot {
namespace util {

inline int64_t rid_domain_salt(const char *domain_name) {
  const std::size_t hash = std::hash<std::string>{}(domain_name);
  return static_cast<int64_t>((hash & 0x7FFFULL) << 48);
}

inline int64_t rid_make_handle(int64_t salt, int64_t sequence) {
  return (salt & 0x7FFF000000000000LL) |
         (sequence & 0x0000FFFFFFFFFFFFLL);
}

class RidStore {
public:
  explicit RidStore(int64_t salt) : salt_(salt & 0x7FFF000000000000LL) {}

  int64_t store(const godot::RID &rid) {
    std::lock_guard<std::mutex> lock(mutex_);
    prune_invalid();
    const int64_t id = rid_make_handle(salt_, next_sequence_++);
    map[id] = rid;
    return id;
  }

  godot::RID get(int64_t id) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = map.find(id);
    if (it != map.end())
      return it->second;
    return godot::RID();
  }

  bool contains(int64_t id) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return map.find(id) != map.end();
  }

  bool erase(int64_t id) {
    std::lock_guard<std::mutex> lock(mutex_);
    return map.erase(id) > 0;
  }

private:
  void prune_invalid() {
    if (godot::gdextension_interface::global_get_singleton == nullptr) {
      return;
    }
    for (auto it = map.begin(); it != map.end();) {
      if (!it->second.is_valid()) {
        it = map.erase(it);
      } else {
        ++it;
      }
    }
  }

  mutable std::mutex mutex_;
  int64_t salt_;
  int64_t next_sequence_ = 1;
  std::unordered_map<int64_t, godot::RID> map;
};

template <typename Domain> inline RidStore &rid_store() {
  static RidStore store(rid_domain_salt(typeid(Domain).name()));
  return store;
}

inline std::string unresolved_rid_hint(const char *key) {
  return std::string("missing or invalid required parameter: ") + key +
         " — pass the GDA RID store handle returned by an earlier tool result "
         "(for example physics_query intersect_ray space_rid or "
         "get_physics_2d_space_direct_state space_rid), not an engine raw RID "
         "id from engine_raw_rid or a physics query hit rid";
}

inline game_develop_autopilot::util::JsonValue rid_required_error(const char *key) {
  return util::error_json(unresolved_rid_hint(key));
}

inline bool rid_handle_is_int(const game_develop_autopilot::util::JsonValue &args,
                              const char *key) {
  const auto *it = args.Find(key);
  return it != nullptr && it->IsInt();
}

template <typename Domain>
inline godot::RID resolve_rid(const game_develop_autopilot::util::JsonValue &args, const char *key) {
  if (!rid_handle_is_int(args, key))
    return godot::RID();
  return rid_store<Domain>().get(args.Find(key)->GetInt());
}

} // namespace util
} // namespace game_develop_autopilot

#endif
