#pragma once

#include <exception>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace game_develop_autopilot {

class TeardownSteps {
 public:
  using Step = std::pair<std::string, std::function<void()>>;
  using Reporter = std::function<void(const std::string &, const std::string &)>;

  explicit TeardownSteps(Reporter reporter) : reporter_(std::move(reporter)) {}

  void run_all(const std::vector<Step> &steps) {
    for (const auto &step : steps) {
      try {
        step.second();
      } catch (const std::exception &e) {
        reporter_(step.first, e.what());
      } catch (...) {
        reporter_(step.first, "unknown exception");
      }
    }
  }

 private:
  Reporter reporter_;
};

} // namespace game_develop_autopilot
