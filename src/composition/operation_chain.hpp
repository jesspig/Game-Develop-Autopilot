#ifndef GDA_COMPOSITION_OPERATION_CHAIN_HPP
#define GDA_COMPOSITION_OPERATION_CHAIN_HPP

#include <cstddef>
#include <string>
#include <vector>

namespace game_develop_autopilot {
namespace composition {

class OperationChain {
 public:
  static constexpr std::size_t kLimit = 32;

  bool append(const std::string &name) {
    if (entries_.size() >= kLimit)
      return false;
    entries_.push_back(name);
    return true;
  }

  bool empty() const { return entries_.empty(); }
  std::size_t size() const { return entries_.size(); }
  const std::vector<std::string> &entries() const { return entries_; }

 private:
  std::vector<std::string> entries_;
};

} // namespace composition
} // namespace game_develop_autopilot

#endif
