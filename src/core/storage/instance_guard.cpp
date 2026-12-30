#include "core/storage/instance_guard.hpp"

#include <cctype>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "core/storage/instance_registry.hpp"
#include "core/path_util.hpp"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <afunix.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <netinet/in.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#endif

namespace game_develop_autopilot {

namespace {

constexpr const char *kMultiInstanceEnvName = "GDA_ALLOW_MULTI_INSTANCE";

enum class PortProbe { kFree, kOccupied, kUnknown };

#ifdef _WIN32
using SocketHandle = SOCKET;

constexpr SocketHandle kInvalidSocket = INVALID_SOCKET;
constexpr int kAddressInUseError = WSAEADDRINUSE;

void close_socket(SocketHandle handle) { closesocket(handle); }

int last_socket_error() { return WSAGetLastError(); }

bool start_socket_library() {
  WSADATA data;
  return WSAStartup(MAKEWORD(2, 2), &data) == 0;
}

void stop_socket_library() { WSACleanup(); }
#else
using SocketHandle = int;

constexpr SocketHandle kInvalidSocket = -1;
constexpr int kAddressInUseError = EADDRINUSE;

void close_socket(SocketHandle handle) { ::close(handle); }

int last_socket_error() { return errno; }

bool start_socket_library() { return true; }

void stop_socket_library() {}
#endif

std::string normalize_project_path(const std::string &path) {
  return trim_path_trailing_separators(path);
}

#ifdef _WIN32
bool equals_ignore_case(const std::string &left, const std::string &right) {
  if (left == right) {
    return true;
  }
  const std::wstring wide_left = std::filesystem::u8path(left).wstring();
  const std::wstring wide_right = std::filesystem::u8path(right).wstring();
  if (wide_left.size() != wide_right.size()) {
    return false;
  }
  return ::CompareStringOrdinal(wide_left.c_str(),
                                static_cast<int>(wide_left.size()),
                                wide_right.c_str(),
                                static_cast<int>(wide_right.size()), TRUE) ==
         CSTR_EQUAL;
}
#endif

bool host_is_ipv6_loopback(const std::string &host) {
  return host == "::1" || host == "[::1]";
}

PortProbe probe_bind_v4(int port) {
  const SocketHandle handle = socket(AF_INET, SOCK_STREAM, 0);
  if (handle == kInvalidSocket) {
    return PortProbe::kUnknown;
  }
  sockaddr_in address;
  std::memset(&address, 0, sizeof(address));
  address.sin_family = AF_INET;
  address.sin_port = htons(static_cast<uint16_t>(port));
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
#ifndef _WIN32
  const int reuse = 1;
  setsockopt(handle, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
#endif
  const int result =
      bind(handle, reinterpret_cast<sockaddr *>(&address), sizeof(address));
  const int error = result == 0 ? 0 : last_socket_error();
  close_socket(handle);
  if (result == 0) {
    return PortProbe::kFree;
  }
  if (error == kAddressInUseError) {
    return PortProbe::kOccupied;
  }
  return PortProbe::kUnknown;
}

PortProbe probe_bind_v6(int port) {
  const SocketHandle handle = socket(AF_INET6, SOCK_STREAM, 0);
  if (handle == kInvalidSocket) {
    return PortProbe::kUnknown;
  }
  sockaddr_in6 address;
  std::memset(&address, 0, sizeof(address));
  address.sin6_family = AF_INET6;
  address.sin6_port = htons(static_cast<uint16_t>(port));
  address.sin6_addr = in6addr_loopback;
#ifdef _WIN32
  const BOOL reuse = TRUE;
  setsockopt(handle, SOL_SOCKET, SO_REUSEADDR,
             reinterpret_cast<const char *>(&reuse), sizeof(reuse));
#else
  const int reuse = 1;
  setsockopt(handle, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
#endif
  const int result =
      bind(handle, reinterpret_cast<sockaddr *>(&address), sizeof(address));
  const int error = result == 0 ? 0 : last_socket_error();
  close_socket(handle);
  if (result == 0) {
    return PortProbe::kFree;
  }
  if (error == kAddressInUseError) {
    return PortProbe::kOccupied;
  }
  return PortProbe::kUnknown;
}

bool connect_unix_path(const std::string &path) {
#ifndef _WIN32
  if (path.empty() || path.size() >= sizeof(sockaddr_un::sun_path)) {
    return false;
  }
  const SocketHandle handle = socket(AF_UNIX, SOCK_STREAM, 0);
  if (handle == kInvalidSocket) {
    return false;
  }
  sockaddr_un address;
  std::memset(&address, 0, sizeof(address));
  address.sun_family = AF_UNIX;
  std::memcpy(address.sun_path, path.c_str(), path.size());
  address.sun_path[path.size()] = '\0';
  const int result =
      ::connect(handle, reinterpret_cast<sockaddr *>(&address), sizeof(address));
  close_socket(handle);
  return result == 0;
#else
  (void)path;
  return false;
#endif
}

bool connect_tcp_loopback(int port) {
  if (port <= 0 || port > 65535) {
    return false;
  }
  const SocketHandle handle = socket(AF_INET, SOCK_STREAM, 0);
  if (handle == kInvalidSocket) {
    return false;
  }
  sockaddr_in address;
  std::memset(&address, 0, sizeof(address));
  address.sin_family = AF_INET;
  address.sin_port = htons(static_cast<uint16_t>(port));
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  const int result =
      ::connect(handle, reinterpret_cast<sockaddr *>(&address), sizeof(address));
  close_socket(handle);
  return result == 0;
}

} // namespace

bool ipc_endpoint_is_reachable(const IpcEndpointEntry &endpoint) {
  if (!endpoint.present) {
    return false;
  }
  if (!start_socket_library()) {
    return false;
  }
  bool reachable = false;
  if (endpoint.kind == "unix") {
    reachable = connect_unix_path(endpoint.path);
  } else if (endpoint.kind == "tcp") {
    reachable = connect_tcp_loopback(endpoint.port);
  }
  stop_socket_library();
  return reachable;
}

bool process_is_alive(int pid) {
  if (pid <= 0) {
    return false;
  }
#ifdef _WIN32
  HANDLE handle =
      OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE,
                  static_cast<DWORD>(pid));
  if (handle == nullptr) {
    return GetLastError() == ERROR_ACCESS_DENIED;
  }
  const DWORD wait_result = WaitForSingleObject(handle, 0);
  CloseHandle(handle);
  return wait_result == WAIT_TIMEOUT;
#else
  if (kill(static_cast<pid_t>(pid), 0) == 0) {
    return true;
  }
  return errno == EPERM;
#endif
}

bool port_is_in_use(int port, const std::string &host) {
  if (port <= 0 || port > 65535) {
    return false;
  }
  if (!start_socket_library()) {
    return false;
  }
  const PortProbe probe = host_is_ipv6_loopback(host)
                              ? probe_bind_v6(port)
                              : probe_bind_v4(port);
#ifdef _WIN32
  const bool reachable = probe == PortProbe::kOccupied &&
                         connect_tcp_loopback(port);
#else
  const bool reachable = probe == PortProbe::kOccupied;
#endif
  stop_socket_library();
  return reachable;
}

bool InstanceGuard::multi_instance_allowed() {
  return false;
}

std::string InstanceGuard::multi_instance_env_name() {
  return std::string(kMultiInstanceEnvName);
}

bool InstanceGuard::same_project(const std::string &left,
                                 const std::string &right) {
  if (left.empty() || right.empty()) {
    return false;
  }
  const std::string normalized_left = normalize_project_path(left);
  const std::string normalized_right = normalize_project_path(right);
  if (normalized_left.empty() || normalized_right.empty()) {
    return false;
  }
#ifdef _WIN32
  return equals_ignore_case(normalized_left, normalized_right);
#else
  return normalized_left == normalized_right;
#endif
}

InstanceConflict
InstanceGuard::evaluate(const std::vector<InstanceCandidate> &candidates,
                         const std::string &current_project_path) {
  InstanceConflict result;
  for (const InstanceCandidate &candidate : candidates) {
    if (!same_project(candidate.project_path, current_project_path)) {
      continue;
    }
    if (!candidate.process_alive) {
      continue;
    }
    if (!candidate.ipc_reachable) {
      continue;
    }
    result.conflict = true;
    result.candidate = candidate;
    return result;
  }
  return result;
}

InstanceConflict InstanceGuard::detect(const std::string &current_project_path,
                                       int current_pid) {
  std::vector<InstanceCandidate> candidates;
  for (const InstanceRecord &record : InstanceRegistry::list_all(current_project_path)) {
    if (current_pid > 0 && record.pid == current_pid) {
      continue;
    }
    if (!same_project(record.project_path, current_project_path)) {
      continue;
    }
    InstanceCandidate candidate;
    candidate.instance_id = record.instance_id;
    candidate.project_path = record.project_path;
    candidate.pid = record.pid;
    candidate.port = record.port;
    candidate.host = record.endpoints.ipc.host;
    candidate.process_alive = process_is_alive(record.pid);
    candidate.port_in_use =
        candidate.process_alive &&
        port_is_in_use(record.port, candidate.host);
    candidate.ipc_reachable =
        candidate.process_alive &&
        ipc_endpoint_is_reachable(record.endpoints.ipc);
    candidates.push_back(candidate);
  }
  return evaluate(candidates, current_project_path);
}

std::string InstanceGuard::conflict_message(const InstanceConflict &conflict) {
  return "another Game Develop Autopilot instance is already running for this project (pid " +
         std::to_string(conflict.candidate.pid) +
         "); its native IPC endpoint is reachable, so a second instance on the "
         "same project is refused because Godot loads the plugin through a "
         "shared temporary copy and the editor can die without any message; "
         "close the other editor for this project; same-project multi-instance "
         "is not supported (" + kMultiInstanceEnvName +
         " is no longer honored)";
}

} // namespace game_develop_autopilot