#ifndef GDA_INTEGRATION_HARNESS_HPP
#define GDA_INTEGRATION_HARNESS_HPP

#include <gtest/gtest.h>

#include "util/json_value.hpp"
#include <cstdlib>
#include <string>

#include "core/command_queue.hpp"
#include "tools/base/dispatch.hpp"
#include "tools/base/register_all.hpp"
#include "tools/base/runtime_ops.hpp"
#include "tools/base/tool_catalog.hpp"
#include "tools/base/tool_registry.hpp"
#include "util/bm25_index.hpp"

namespace gda_integration {

class IntegrationHarness : public ::testing::Test {
 public:
  game_develop_autopilot::CommandQueue queue;
  game_develop_autopilot::ToolCatalog catalog;
  game_develop_autopilot::Bm25Index index;

  void SetUp() override {
    static game_develop_autopilot::SurfacePtr cached_surface;
    static bool built = false;
    if (!built) {
      const auto registry = game_develop_autopilot::install_tool_handlers(queue, 9527);
      game_develop_autopilot::refresh_derived(registry, catalog, index);
      cached_surface = game_develop_autopilot::acquire_tool_surface();
      built = true;
    } else {
      game_develop_autopilot::publish_tool_surface(cached_surface);
    }
    queue.drain();
    game_develop_autopilot::runtime_ops::set_editor_queue(&queue);
  }

  void TearDown() override {
    game_develop_autopilot::runtime_ops::set_editor_queue(nullptr);
    game_develop_autopilot::dispatch::clear_handlers();
    game_develop_autopilot::clear_active_registry();
  }

  game_develop_autopilot::util::JsonValue call(const std::string &name, const game_develop_autopilot::util::JsonValue &args) {
    return game_develop_autopilot::dispatch::call_handler(name, args);
  }

  static game_develop_autopilot::util::JsonValue empty_args() {
    return game_develop_autopilot::util::JsonValue(game_develop_autopilot::util::JsonValue::object_tag);
  }

  static void expect_error_exact(const game_develop_autopilot::util::JsonValue &result,
                                 const std::string &expected) {
    const auto *error = result.Find("error");
    ASSERT_NE(error, nullptr) << result.Dump();
    ASSERT_TRUE(error->IsString()) << result.Dump();
    EXPECT_EQ(error->GetString(), expected);
  }

  static void expect_error_code(const game_develop_autopilot::util::JsonValue &result,
                                const std::string &code) {
    const auto *actual = result.Find("code");
    ASSERT_NE(actual, nullptr) << result.Dump();
    ASSERT_TRUE(actual->IsString()) << result.Dump();
    EXPECT_EQ(actual->GetString(), code);
  }

  static void expect_confirmation_required(const game_develop_autopilot::util::JsonValue &result,
                                           const std::string &code = "confirmation_required") {
    expect_error_code(result, code);
    const auto *error = result.Find("error");
    ASSERT_NE(error, nullptr) << result.Dump();
    ASSERT_TRUE(error->IsString()) << result.Dump();
    EXPECT_FALSE(error->GetString().empty());
  }

  static game_develop_autopilot::util::JsonValue with_confirm(game_develop_autopilot::util::JsonValue args) {
    args["confirm"] = game_develop_autopilot::util::JsonValue(true);
    return args;
  }
};

class IntegrationHarnessWithAllow : public IntegrationHarness {
 public:
  explicit IntegrationHarnessWithAllow(const char *allow_value)
      : allow_value_(allow_value) {}

  void SetUp() override {
    const char *previous = std::getenv(kEnvAllow);
    had_previous_ = previous != nullptr;
    if (had_previous_)
      previous_ = previous;
#ifdef _WIN32
    _putenv_s(kEnvAllow, allow_value_);
#else
    setenv(kEnvAllow, allow_value_, 1);
#endif
    IntegrationHarness::SetUp();
  }

  void TearDown() override {
#ifdef _WIN32
    _putenv_s(kEnvAllow, had_previous_ ? previous_.c_str() : "");
#else
    if (had_previous_)
      setenv(kEnvAllow, previous_.c_str(), 1);
    else
      unsetenv(kEnvAllow);
#endif
    IntegrationHarness::TearDown();
  }

 private:
  static constexpr const char *kEnvAllow = "GDA_ALLOW";
  const char *allow_value_;
  bool had_previous_ = false;
  std::string previous_;
};

} // namespace gda_integration

#endif
