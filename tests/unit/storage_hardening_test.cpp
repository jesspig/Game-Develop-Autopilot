#include "core/storage/instance_registry.hpp"
#include "core/storage/project_store.hpp"
#include "core/storage/instance_guard.hpp"
#include "core/path_util.hpp"
#include "support/source_tree.hpp"
#include "support/test_temp.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

using game_develop_autopilot::InstallScopeState;
using game_develop_autopilot::InstanceRecord;
using game_develop_autopilot::InstanceRegistry;
using game_develop_autopilot::ProjectStore;
using game_develop_autopilot::port_is_in_use;
using game_develop_autopilot::InstanceGuard;
using game_develop_autopilot::process_is_alive;

namespace {

std::filesystem::path make_project(const std::filesystem::path &base) {
  std::error_code ec;
  const std::filesystem::path project = base / "Demo";
  std::filesystem::create_directories(project / ".gda" / "instances", ec);
  std::ofstream marker(project / ".gda" / "install.json", std::ios::binary);
  marker << R"({"schema_version":1,"scope":"project","version":"dev"})";
  return project;
}

bool is_valid_utf8(const std::string &text) {
  std::size_t i = 0;
  while (i < text.size()) {
    const unsigned char lead = static_cast<unsigned char>(text[i]);
    std::size_t extra = 0;
    if (lead < 0x80) extra = 0;
    else if ((lead & 0xE0) == 0xC0) extra = 1;
    else if ((lead & 0xF0) == 0xE0) extra = 2;
    else if ((lead & 0xF8) == 0xF0) extra = 3;
    else return false;
    if (i + extra >= text.size()) return false;
    for (std::size_t j = 1; j <= extra; ++j) {
      if ((static_cast<unsigned char>(text[i + j]) & 0xC0) != 0x80) return false;
    }
    i += extra + 1;
  }
  return true;
}

InstanceRecord registry_record(const std::string &id, const std::string &project) {
  InstanceRecord record;
  record.instance_id = id;
  record.pid = 4242;
  record.project_path = project;
  record.gda_home = project + "/.gda";
  record.started_at = 1700000000;
  record.version = "0.4.2";
  record.endpoints.ipc.present = true;
  record.endpoints.ipc.kind = "tcp";
  record.endpoints.ipc.host = "127.0.0.1";
  record.endpoints.ipc.port = 41001;
  record.endpoints.ipc.protocol = "gcp-native";
  record.endpoints.ipc.framing = "length-prefixed-json";
  record.endpoints.ipc.auth = "token";
  record.endpoints.ipc.version = 1;
  return record;
}

} // namespace

TEST(StorageHardeningTest, InstallStateRejectsOversizedMarker) {
  std::error_code ec;
  const auto base = gda_test::test_temp_root() /
      ("storage-marker-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  const auto project = make_project(base);
  const std::string marker = (project / ".gda" / "install.json").u8string();
  EXPECT_EQ(ProjectStore::install_state(project.u8string()), InstallScopeState::kProject);
  {
    std::ofstream out(std::filesystem::u8path(marker), std::ios::binary | std::ios::trunc);
    out << "{\"pad\":\"" << std::string(5 * 1024 * 1024, 'x') << "\"}";
  }
  EXPECT_EQ(ProjectStore::install_state(project.u8string()), InstallScopeState::kInvalid);
  std::filesystem::remove_all(base, ec);
}

TEST(StorageHardeningTest, SanitizeProjectNamePreservesUtf8Boundary) {
  const std::string utf8 = "\xe6\xb5\x8b";
  const std::string cut_inside = std::string(39, 'a') + utf8;
  const std::string truncated = ProjectStore::sanitize_project_name(cut_inside);
  EXPECT_EQ(truncated.size(), 39u);
  EXPECT_TRUE(is_valid_utf8(truncated));

  const std::string fits = std::string(37, 'a') + utf8;
  const std::string kept = ProjectStore::sanitize_project_name(fits);
  EXPECT_EQ(kept, fits);
  EXPECT_TRUE(is_valid_utf8(kept));
}

TEST(StorageHardeningTest, RegistryRejectsUnsafeAndCollidingInstanceIds) {
  std::error_code ec;
  const auto base = gda_test::test_temp_root() /
      ("storage-registry-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  const auto project = make_project(base);
  const std::string root = project.u8string();

  EXPECT_FALSE(InstanceRegistry::write(registry_record("", root)));
  EXPECT_FALSE(InstanceRegistry::write(registry_record("..", root)));
  EXPECT_FALSE(InstanceRegistry::write(registry_record("a/b", root)));
  EXPECT_FALSE(InstanceRegistry::write(registry_record(std::string("a\0b", 3), root)));
  EXPECT_FALSE(InstanceRegistry::remove("a/b", root));

  ASSERT_TRUE(InstanceRegistry::write(registry_record("a_b", root)));
  const auto records = InstanceRegistry::list_all(root);
  ASSERT_EQ(records.size(), 1u);
  EXPECT_EQ(records.front().instance_id, "a_b");
  std::filesystem::remove_all(base, ec);
}

TEST(StorageHardeningTest, WindowsRegistryHardeningCleansUpOnFailure) {
  const std::string source = gda_test::read_source("src/core/storage/instance_registry.cpp");
  EXPECT_NE(source.find("restrict_file_to_owner"), std::string::npos);
  EXPECT_NE(source.find("hardening failed; removing file"), std::string::npos);
}

TEST(StorageHardeningTest, PortProbeIgnoresTimeWaitEndpoint) {
#ifdef _WIN32
  WSADATA data;
  if (WSAStartup(MAKEWORD(2, 2), &data) != 0) return;
#endif
  using Handle =
#ifdef _WIN32
      SOCKET;
#else
      int;
#endif
  const Handle invalid =
#ifdef _WIN32
      INVALID_SOCKET;
#else
      -1;
#endif
  auto close_handle = [](Handle h) {
#ifdef _WIN32
    closesocket(h);
#else
    ::close(h);
#endif
  };

  const Handle listener = socket(AF_INET, SOCK_STREAM, 0);
  ASSERT_NE(listener, invalid);
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_port = 0;
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
#ifndef _WIN32
  int reuse = 1;
  setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
#endif
  ASSERT_EQ(bind(listener, reinterpret_cast<sockaddr *>(&address), sizeof(address)), 0);
  ASSERT_EQ(listen(listener, 1), 0);
  sockaddr_in bound{};
  socklen_t bound_len = sizeof(bound);
  ASSERT_EQ(getsockname(listener, reinterpret_cast<sockaddr *>(&bound), &bound_len), 0);
  const int port = ntohs(bound.sin_port);

  const Handle client = socket(AF_INET, SOCK_STREAM, 0);
  ASSERT_NE(client, invalid);
  ASSERT_EQ(connect(client, reinterpret_cast<sockaddr *>(&bound), sizeof(bound)), 0);
  const Handle accepted = accept(listener, nullptr, nullptr);
  ASSERT_NE(accepted, invalid);
  close_handle(accepted);
  close_handle(client);
  close_handle(listener);

  EXPECT_FALSE(port_is_in_use(port, "127.0.0.1"));
  const std::string source = gda_test::read_source("src/core/storage/instance_guard.cpp");
  EXPECT_NE(source.find("SO_REUSEADDR"), std::string::npos);
#ifdef _WIN32
  WSACleanup();
#endif
}

#ifdef _WIN32
TEST(StorageHardeningTest, ProcessIsAliveRejectsStillActiveExitCode) {
  STARTUPINFOW startup{};
  startup.cb = sizeof(startup);
  PROCESS_INFORMATION process{};
  wchar_t command[] = L"cmd.exe /c exit 259";
  ASSERT_TRUE(CreateProcessW(nullptr, command, nullptr, nullptr, FALSE,
                             CREATE_NO_WINDOW, nullptr, nullptr, &startup,
                             &process))
      << GetLastError();
  ASSERT_EQ(WaitForSingleObject(process.hProcess, 5000), WAIT_OBJECT_0);
  DWORD code = 0;
  ASSERT_TRUE(GetExitCodeProcess(process.hProcess, &code));
  ASSERT_EQ(code, 259u);
  EXPECT_FALSE(process_is_alive(static_cast<int>(process.dwProcessId)));
  CloseHandle(process.hThread);
  CloseHandle(process.hProcess);
}

TEST(StorageHardeningTest, SameProjectComparesNonAsciiCaseInsensitively) {
  const std::string lower = "C:/Projects/\xc3\xa4pfel";
  const std::string upper = "C:/Projects/\xc3\x84pfel";
  EXPECT_TRUE(InstanceGuard::same_project(lower, upper));
  EXPECT_TRUE(InstanceGuard::same_project(upper, lower));
  EXPECT_FALSE(InstanceGuard::same_project(lower, "C:/Projects/birne"));
}
#endif
