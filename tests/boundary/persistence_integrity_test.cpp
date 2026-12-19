#include "util/persistence_integrity.hpp"
#include "core/storage/instance_registry.hpp"
#include "support/test_temp.hpp"

#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>

using game_develop_autopilot::persistence::is_false_confirmation;
using game_develop_autopilot::persistence::persistence_state;
using game_develop_autopilot::persistence::PersistenceState;

TEST(PersistenceIntegrityTest, MemoryOnlyIsAFalseConfirmation) {
  const auto applied = persistence_state(true, true);
  EXPECT_EQ(applied, PersistenceState::kPersisted);
  EXPECT_FALSE(is_false_confirmation(applied));

  const auto memory_only = persistence_state(true, false);
  EXPECT_EQ(memory_only, PersistenceState::kMemoryOnly);
  EXPECT_TRUE(is_false_confirmation(memory_only));

  const auto not_applied = persistence_state(false, true);
  EXPECT_EQ(not_applied, PersistenceState::kNotApplied);
  EXPECT_FALSE(is_false_confirmation(not_applied));
}

TEST(PersistenceIntegrityTest, InstanceFileWriteIsPersistedInsideProjectOnly) {
  const std::filesystem::path base =
      gda_test::test_temp_root() / "gda_instance_persistence_test";
  const std::filesystem::path home = base / "user-home";
  std::error_code ec;
  std::filesystem::remove_all(base, ec);
  const std::filesystem::path project = base / "Demo";
  std::filesystem::create_directories(project / ".gda" / "instances", ec);
  std::filesystem::create_directories(home, ec);
  ASSERT_FALSE(ec);
  {
    std::ofstream marker(project / ".gda" / "install.json", std::ios::binary);
    marker << "{\"schema_version\":1,\"scope\":\"project\",\"version\":\"dev\"}";
  }
#ifdef _WIN32
  _putenv_s("GDA_HOME", home.u8string().c_str());
#else
  setenv("GDA_HOME", home.u8string().c_str(), 1);
#endif

  game_develop_autopilot::InstanceRecord record;
  record.instance_id = "persisted-instance";
  record.pid = 4242;
  record.project_path = project.u8string();
  record.endpoints.ipc.present = true;
  record.endpoints.ipc.kind = "unix";
  record.endpoints.ipc.path = "C:/gda/run/persisted.sock";
  record.gda_home = (project / ".gda").u8string();
  record.started_at = 1700000000;
  record.version = "0.4.1";
  ASSERT_TRUE(game_develop_autopilot::InstanceRegistry::write(record));

  const bool written = !game_develop_autopilot::ProjectStore::instance_file_paths(
      record.project_path).empty();
  EXPECT_EQ(persistence_state(true, written), PersistenceState::kPersisted);
  EXPECT_TRUE(std::filesystem::exists(project / ".gda" / "instances"));
  EXPECT_FALSE(std::filesystem::exists(home / ".game-develop-autopilot"));

#ifdef _WIN32
  _putenv_s("GDA_HOME", "");
#else
  unsetenv("GDA_HOME");
#endif
  std::filesystem::remove_all(base, ec);
}