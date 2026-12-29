#include "core/storage/instance_registry.hpp"

#include <exception>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#ifndef _WIN32
#include <sys/stat.h>
#else
#define WIN32_LEAN_AND_MEAN
#include <aclapi.h>
#include <windows.h>
#undef GetObject
#ifdef CONNECT_DEFERRED
#undef CONNECT_DEFERRED
#endif
#endif

#include "core/observability/operation_log.hpp"
#include "core/path_util.hpp"
#include "core/storage/project_store.hpp"

namespace game_develop_autopilot {

namespace {

constexpr const char *kRegistryJsonSuffix = ".json";

std::string registry_instance_file_name(const std::string &instance_id) {
  if (instance_id.empty() || instance_id.size() > 128 ||
      instance_id == "." || instance_id == ".." ||
      sanitize_path_component(instance_id) != instance_id) {
    return std::string();
  }
  for (unsigned char c : instance_id) {
    if (c < 0x20 || c == 0x7F) {
      return std::string();
    }
  }
  return instance_id + kRegistryJsonSuffix;
}

#ifdef _WIN32
bool restrict_file_to_owner(const std::string &path) {
  const std::filesystem::path fs_path = to_fs_path(path);
  const std::wstring wide_path = fs_path.wstring();
  HANDLE token = nullptr;
  if (!::OpenProcessToken(::GetCurrentProcess(), TOKEN_QUERY, &token)) {
    return false;
  }
  DWORD needed = 0;
  ::GetTokenInformation(token, ::TokenUser, nullptr, 0, &needed);
  std::vector<BYTE> buffer(needed);
  bool ok = needed > 0 &&
            ::GetTokenInformation(token, ::TokenUser, buffer.data(), needed, &needed) != 0;
  PSID sid = nullptr;
  if (ok) {
    sid = reinterpret_cast<TOKEN_USER *>(buffer.data())->User.Sid;
  }
  ::CloseHandle(token);
  if (!ok || sid == nullptr) {
    return false;
  }
  EXPLICIT_ACCESS_W access{};
  access.grfAccessPermissions = GENERIC_ALL;
  access.grfAccessMode = SET_ACCESS;
  access.grfInheritance = NO_INHERITANCE;
  access.Trustee.TrusteeForm = TRUSTEE_IS_SID;
  access.Trustee.TrusteeType = TRUSTEE_IS_USER;
  access.Trustee.ptstrName = reinterpret_cast<LPWSTR>(sid);
  PACL acl = nullptr;
  if (::SetEntriesInAclW(1, &access, nullptr, &acl) != ERROR_SUCCESS) {
    return false;
  }
  const DWORD result = ::SetNamedSecurityInfoW(
      const_cast<LPWSTR>(wide_path.c_str()), SE_FILE_OBJECT,
      DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION, nullptr,
      nullptr, acl, nullptr);
  ::LocalFree(acl);
  return result == ERROR_SUCCESS;
}
#endif
bool write_registry_file(const std::string &path, const std::string &content) {
  if (!write_file_atomically(path, content, true)) {
    OperationLog::instance().log(LogSeverity::Error, OperationCategory::System,
                              "Instance registry write failed: " + path);
    return false;
  }
#ifdef _WIN32
  const bool hardened = restrict_file_to_owner(path);
#else
  const bool hardened =
      ::chmod(to_fs_path(path).c_str(), S_IRUSR | S_IWUSR) == 0;
#endif
  if (!hardened) {
    OperationLog::instance().log(
        LogSeverity::Error, OperationCategory::System,
        "Instance registry permission hardening failed; removing file: " + path);
    std::error_code remove_ec;
    std::filesystem::remove(to_fs_path(path), remove_ec);
    if (remove_ec) {
      OperationLog::instance().log(
          LogSeverity::Error, OperationCategory::System,
          "Instance registry permission hardening cleanup failed: " + path);
    }
    return false;
  }
  return true;
}

bool read_legacy_fields(const game_develop_autopilot::util::JsonValue &doc,
                        int &port) {
  const game_develop_autopilot::util::JsonValue *legacy_port = doc.Find("port");
  if (legacy_port != nullptr && legacy_port->IsInt()) {
    port = static_cast<int>(legacy_port->GetInt());
  }
  const game_develop_autopilot::util::JsonValue *legacy_source = doc.Find("port_source");
  if (legacy_source != nullptr && !legacy_source->IsString()) {
    return false;
  }
  return true;
}

bool read_registry_file(const std::string &path, std::string &content) {
  std::ifstream in(to_fs_path(path), std::ios::binary);
  if (!in) {
    return false;
  }
  std::ostringstream buffer;
  buffer << in.rdbuf();
  content = buffer.str();
  return true;
}

game_develop_autopilot::util::JsonValue registry_ipc_endpoint_to_json(const IpcEndpointEntry &entry) {
  game_develop_autopilot::util::JsonValue::Object doc;
  doc["kind"] = entry.kind;
  if (!entry.path.empty()) {
    doc["path"] = entry.path;
  }
  if (!entry.name.empty()) {
    doc["name"] = entry.name;
  }
  if (!entry.host.empty()) {
    doc["host"] = entry.host;
  }
  if (entry.port > 0) {
    doc["port"] = static_cast<int64_t>(entry.port);
  }
  doc["token"] = entry.token;
  doc["protocol"] = entry.protocol;
  doc["framing"] = entry.framing;
  doc["auth"] = entry.auth;
  doc["version"] = static_cast<int64_t>(entry.version);
  if (entry.dev != 0) {
    doc["dev"] = static_cast<int64_t>(entry.dev);
  }
  if (entry.ino != 0) {
    doc["ino"] = static_cast<int64_t>(entry.ino);
  }
  if (entry.pid > 0) {
    doc["pid"] = static_cast<int64_t>(entry.pid);
  }
  if (entry.created_at > 0) {
    doc["created_at"] = static_cast<int64_t>(entry.created_at);
  }
  return game_develop_autopilot::util::JsonValue(std::move(doc));
}

bool read_registry_ipc_endpoint(const game_develop_autopilot::util::JsonValue &doc,
                                IpcEndpointEntry &out) {
  const game_develop_autopilot::util::JsonValue *kind = doc.Find("kind");
  const game_develop_autopilot::util::JsonValue *path = doc.Find("path");
  const game_develop_autopilot::util::JsonValue *name = doc.Find("name");
  const game_develop_autopilot::util::JsonValue *host = doc.Find("host");
  const game_develop_autopilot::util::JsonValue *port = doc.Find("port");
  const game_develop_autopilot::util::JsonValue *token = doc.Find("token");
  const game_develop_autopilot::util::JsonValue *protocol = doc.Find("protocol");
  const game_develop_autopilot::util::JsonValue *framing = doc.Find("framing");
  const game_develop_autopilot::util::JsonValue *auth = doc.Find("auth");
  const game_develop_autopilot::util::JsonValue *version = doc.Find("version");
  const game_develop_autopilot::util::JsonValue *dev = doc.Find("dev");
  const game_develop_autopilot::util::JsonValue *ino = doc.Find("ino");
  const game_develop_autopilot::util::JsonValue *owner_pid = doc.Find("pid");
  const game_develop_autopilot::util::JsonValue *created_at = doc.Find("created_at");
  const std::string kind_text =
      kind != nullptr && kind->IsString() ? kind->GetString() : "unix";
  if (kind_text == "unix") {
    if (path == nullptr || !path->IsString() || path->GetString().empty()) {
      return false;
    }
    out.path = path->GetString();
  } else if (kind_text == "tcp" || kind_text == "pipe") {
    if (kind_text == "tcp") {
      if (host == nullptr || !host->IsString() || port == nullptr ||
          !port->IsInt() || port->GetInt() <= 0 || port->GetInt() > 65535) {
        return false;
      }
      out.host = host->GetString();
      out.port = static_cast<int>(port->GetInt());
    } else {
      if (name == nullptr || !name->IsString() || name->GetString().empty()) {
        return false;
      }
      out.name = name->GetString();
    }
  } else {
    return false;
  }
  out.kind = kind_text;
  out.token = token != nullptr && token->IsString() ? token->GetString() : "";
  out.protocol = protocol != nullptr && protocol->IsString()
                     ? protocol->GetString()
                     : "gcp-native";
  out.framing = framing != nullptr && framing->IsString()
                    ? framing->GetString()
                    : "length-prefixed-json";
  out.auth = auth != nullptr && auth->IsString() ? auth->GetString() : "token";
  out.version = version != nullptr && version->IsInt()
                    ? static_cast<int>(version->GetInt())
                    : 1;
  if (dev != nullptr && dev->IsInt() && dev->GetInt() >= 0) {
    out.dev = static_cast<std::uint64_t>(dev->GetInt());
  }
  if (ino != nullptr && ino->IsInt() && ino->GetInt() >= 0) {
    out.ino = static_cast<std::uint64_t>(ino->GetInt());
  }
  if (owner_pid != nullptr && owner_pid->IsInt()) {
    out.pid = static_cast<int>(owner_pid->GetInt());
  }
  if (created_at != nullptr && created_at->IsInt()) {
    out.created_at = created_at->GetInt();
  }
  out.present = true;
  return true;
}

} // namespace

game_develop_autopilot::util::JsonValue record_to_json(const InstanceRecord &record) {
  game_develop_autopilot::util::JsonValue::Object endpoints;
  if (record.endpoints.ipc.present) {
    endpoints["ipc"] = registry_ipc_endpoint_to_json(record.endpoints.ipc);
  }

  game_develop_autopilot::util::JsonValue::Object doc;
  doc["instance_id"] = record.instance_id;
  doc["pid"] = static_cast<int64_t>(record.pid);
  doc["project_path"] = record.project_path;
  doc["endpoints"] = game_develop_autopilot::util::JsonValue(std::move(endpoints));
  doc["gda_home"] = record.gda_home;
  doc["started_at"] = static_cast<int64_t>(record.started_at);
  doc["version"] = record.version;
  return game_develop_autopilot::util::JsonValue(std::move(doc));
}

bool record_from_json(const game_develop_autopilot::util::JsonValue &doc, InstanceRecord &out) {
  if (!doc.IsObject()) {
    return false;
  }
  const game_develop_autopilot::util::JsonValue *instance_id = doc.Find("instance_id");
  const game_develop_autopilot::util::JsonValue *pid = doc.Find("pid");
  const game_develop_autopilot::util::JsonValue *project_path = doc.Find("project_path");
  const game_develop_autopilot::util::JsonValue *endpoints = doc.Find("endpoints");
  const game_develop_autopilot::util::JsonValue *gda_home = doc.Find("gda_home");
  const game_develop_autopilot::util::JsonValue *started_at = doc.Find("started_at");
  const game_develop_autopilot::util::JsonValue *version = doc.Find("version");
  int legacy_port = 0;
  if (instance_id == nullptr || !instance_id->IsString()) {
    return false;
  }
  if (!read_legacy_fields(doc, legacy_port)) {
    return false;
  }
  if (pid == nullptr || !pid->IsInt()) {
    return false;
  }
  if (project_path == nullptr || !project_path->IsString()) {
    return false;
  }
  if (endpoints == nullptr || !endpoints->IsObject()) {
    return false;
  }
  if (gda_home == nullptr || !gda_home->IsString()) {
    return false;
  }
  if (started_at == nullptr || !started_at->IsInt()) {
    return false;
  }
  if (version == nullptr || !version->IsString()) {
    return false;
  }
  InstanceRecord parsed;
  parsed.instance_id = instance_id->GetString();
  parsed.port = legacy_port;
  parsed.pid = static_cast<int>(pid->GetInt());
  parsed.project_path = project_path->GetString();
  parsed.gda_home = gda_home->GetString();
  parsed.started_at = started_at->GetInt();
  parsed.version = version->GetString();
  const game_develop_autopilot::util::JsonValue *ipc_endpoint = endpoints->Find("ipc");
  if (ipc_endpoint == nullptr || !ipc_endpoint->IsObject()) {
    return false;
  }
  if (!read_registry_ipc_endpoint(*ipc_endpoint, parsed.endpoints.ipc)) {
    return false;
  }
  out = std::move(parsed);
  return true;
}

bool record_from_json_text(const std::string &json_text, InstanceRecord &out) {
  game_develop_autopilot::util::JsonValue doc;
  try {
    doc = game_develop_autopilot::util::JsonValue::Parse(json_text);
  } catch (const std::exception &) {
    return false;
  } catch (...) {
    return false;
  }
  return record_from_json(doc, out);
}

bool InstanceRegistry::write(const InstanceRecord &record) {
  const std::string dir = ProjectStore::instance_dir(record.project_path);
  if (dir.empty()) {
    OperationLog::instance().log(LogSeverity::Error, OperationCategory::System,
                               "Instance registry write rejected: project "
                               "storage path unavailable; reinstall the plugin");
    return false;
  }
  if (record.instance_id.empty()) {
    OperationLog::instance().log(LogSeverity::Error, OperationCategory::System,
                               "Instance registry write rejected: empty "
                               "instance id");
    return false;
  }
  std::error_code ec;
  std::filesystem::create_directories(to_fs_path(dir), ec);
  if (ec) {
    OperationLog::instance().log(
        LogSeverity::Error, OperationCategory::System,
        "Instance registry directory creation failed: " + dir);
    return false;
  }
  const std::string file_name = registry_instance_file_name(record.instance_id);
  if (file_name.empty()) {
    OperationLog::instance().log(LogSeverity::Error, OperationCategory::System,
                               "Instance registry write rejected: unsafe instance id");
    return false;
  }
  const std::string path = join_path(dir, file_name);
  if (!write_registry_file(path, record_to_json(record).Dump(2))) {
    return false;
  }
  return true;
}

bool InstanceRegistry::remove(const std::string &instance_id, const std::string &project_path) {
  if (instance_id.empty()) {
    return false;
  }
  const std::string root = ProjectStore::root_dir_for_project(project_path);
  if (root.empty()) {
    return false;
  }
  const std::string file_name = registry_instance_file_name(instance_id);
  if (file_name.empty()) {
    return false;
  }
  bool removed = false;
  for (const std::string &path : ProjectStore::instance_file_paths(project_path)) {
    if (path_basename(path) != file_name) {
      continue;
    }
    std::error_code ec;
    if (std::filesystem::remove(to_fs_path(path), ec) && !ec) {
      removed = true;
    }
  }
  if (!removed) {
    return false;
  }
  return true;
}

std::vector<InstanceRecord> InstanceRegistry::list_all(const std::string &project_path) {
  std::vector<InstanceRecord> records;
  const std::string root = ProjectStore::root_dir_for_project(project_path);
  if (root.empty()) {
    return records;
  }
  for (const std::string &path : ProjectStore::instance_file_paths(project_path)) {
    std::string content;
    if (!read_registry_file(path, content)) {
      OperationLog::instance().log(LogSeverity::Warning, OperationCategory::System,
                                 "Instance registry entry unreadable: " + path);
      continue;
    }
    InstanceRecord record;
    if (!record_from_json_text(content, record)) {
      OperationLog::instance().log(LogSeverity::Warning, OperationCategory::System,
                                 "Instance registry entry malformed: " + path);
      continue;
    }
    records.push_back(std::move(record));
  }
  return records;
}

} // namespace game_develop_autopilot
