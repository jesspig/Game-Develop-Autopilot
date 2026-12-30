#ifndef GDA_RUNTIME_RESPONSE_BINDING_HPP
#define GDA_RUNTIME_RESPONSE_BINDING_HPP

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>

namespace game_develop_autopilot {
namespace runtime {
namespace response_binding {

inline constexpr std::size_t kDefaultMaxResponseBindings = 512;
inline constexpr std::size_t kMaxResponseBindingOpBytes = 128;

struct Binding {
  std::string op;
  bool is_cancel = false;
};

class Registry {
 public:
  explicit Registry(std::size_t limit = kDefaultMaxResponseBindings)
      : limit_(limit) {}

  bool record(int64_t request_id, const std::string &op, bool is_cancel) {
    if (request_id <= 0)
      return true;
    if (op.size() > kMaxResponseBindingOpBytes)
      return false;
    auto it = bindings_.find(request_id);
    if (it != bindings_.end()) {
      it->second = Binding{op, is_cancel};
      return true;
    }
    if (bindings_.size() >= limit_)
      return false;
    bindings_.emplace(request_id, Binding{op, is_cancel});
    return true;
  }

  Binding *find(int64_t request_id) {
    auto it = bindings_.find(request_id);
    return it == bindings_.end() ? nullptr : &it->second;
  }

  const Binding *find(int64_t request_id) const {
    auto it = bindings_.find(request_id);
    return it == bindings_.end() ? nullptr : &it->second;
  }

  bool erase(int64_t request_id) {
    return bindings_.erase(request_id) != 0;
  }

  std::size_t size() const { return bindings_.size(); }
  std::size_t limit() const { return limit_; }

 private:
  std::size_t limit_;
  std::unordered_map<int64_t, Binding> bindings_;
};

} // namespace response_binding
} // namespace runtime
} // namespace game_develop_autopilot

#endif
