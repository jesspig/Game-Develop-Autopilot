#include "core/export_guard.hpp"
#include "support/source_tree.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <string>

using game_develop_autopilot::ExportState;

namespace {

std::string source(const char *path) {
  return gda_test::read_source(path);
}

} // namespace

TEST(ExportGuardHardeningTest, NestedScopesStayActiveUntilEveryEnd) {
  ExportState state;
  auto outer = std::make_unique<ExportState::Scope>(state);
  EXPECT_TRUE(state.exporting());
  auto inner = std::make_unique<ExportState::Scope>(state);
  inner.reset();
  EXPECT_TRUE(state.exporting());
  outer.reset();
  EXPECT_FALSE(state.exporting());
}

TEST(ExportGuardHardeningTest, BeginPushesScopeAndDestructorRemovesLock) {
  const std::string impl = source("src/core/export_guard.cpp");
  const std::string header = source("src/core/export_guard.hpp");
  EXPECT_NE(impl.find("void remove_export_lock()"), std::string::npos);
  EXPECT_NE(impl.find("bool write_export_lock()"), std::string::npos);
  const std::size_t begin = impl.find("void ExportGuard::_export_begin");
  const std::size_t end = impl.find("void ExportGuard::_export_end");
  const std::size_t dtor = impl.find("ExportGuard::~ExportGuard");
  ASSERT_NE(begin, std::string::npos);
  ASSERT_NE(end, std::string::npos);
  ASSERT_NE(dtor, std::string::npos);
  const std::string begin_body = impl.substr(begin, end - begin);
  const std::string dtor_body = impl.substr(dtor, impl.find("godot::String ExportGuard::_get_name") - dtor);
  EXPECT_EQ(begin_body.find("export_scopes_.clear()"), std::string::npos);
  EXPECT_NE(begin_body.find("export_scopes_.push_back"), std::string::npos);
  EXPECT_NE(begin_body.find("write_export_lock()"), std::string::npos);
  EXPECT_NE(dtor_body.find("remove_export_lock()"), std::string::npos);
  EXPECT_EQ(header.find("export_scopes_.clear()"), std::string::npos);
}

TEST(GameMonitorHardeningTest, DirEnumerationAndFlushResultsAreChecked) {
  const std::string impl = source("src/core/observability/game_monitor.cpp");
  EXPECT_NE(impl.find("list_dir_end()"), std::string::npos);
  EXPECT_NE(impl.find("if (!file_->store_string("), std::string::npos);
  EXPECT_NE(impl.find("entries.size() - i) >= limit_files"), std::string::npos);
  EXPECT_EQ(impl.find("entries.size() - i) > limit_files"), std::string::npos);
}
