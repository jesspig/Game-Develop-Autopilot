#ifndef GDA_PATH_UTIL_HPP
#define GDA_PATH_UTIL_HPP

#include <atomic>
#include <cerrno>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#ifndef _WIN32
#include <fcntl.h>
#include <unistd.h>
#else
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <aclapi.h>
#include <fcntl.h>
#include <io.h>
#include <process.h>
#include <windows.h>
#ifdef GetObject
#undef GetObject
#endif
#endif
#include <filesystem>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

namespace game_develop_autopilot {

inline std::filesystem::path to_fs_path(const std::string &value) {
  return std::filesystem::u8path(value);
}

inline std::string normalize_path_separators(const std::string &path) {
#ifdef _WIN32
  std::string out = path;
  for (char &ch : out) {
    if (ch == '\\') {
      ch = '/';
    }
  }
  return out;
#else
  return path;
#endif
}

inline std::string trim_path_trailing_separators(const std::string &path) {
  std::string out = normalize_path_separators(path);
  while (out.size() > 1 && out.back() == '/') {
    out.pop_back();
  }
  return out;
}

inline bool is_filesystem_root(const std::string &path) {
  const std::string trimmed = trim_path_trailing_separators(path);
  if (trimmed.empty()) {
    return false;
  }
  if (trimmed == "/") {
    return true;
  }
  if (trimmed.size() == 2 && trimmed[1] == ':' &&
      std::isalpha(static_cast<unsigned char>(trimmed[0])) != 0) {
    return true;
  }
  return false;
}

inline std::string join_path(const std::string &base, const std::string &leaf) {
  if (base.empty()) {
    return leaf;
  }
  if (leaf.empty()) {
    return base;
  }
  std::string out = base;
  if (out.back() != '/') {
    out += '/';
  }
  out += leaf;
  return out;
}

inline std::string path_basename(const std::string &path) {
  const std::string trimmed = trim_path_trailing_separators(path);
  const std::size_t pos = trimmed.find_last_of('/');
  if (pos == std::string::npos) {
    return trimmed;
  }
  return trimmed.substr(pos + 1);
}

inline bool is_windows_drive_prefix(const std::string &path) {
  return path.size() == 2 && path[1] == ':' &&
         std::isalpha(static_cast<unsigned char>(path[0])) != 0;
}

inline std::string parent_dir(const std::string &path, int levels) {
  std::string current = trim_path_trailing_separators(path);
  for (int level = 0; level < levels; ++level) {
    if (is_windows_drive_prefix(current)) {
      return current + "/";
    }
    const std::size_t pos = current.find_last_of('/');
    if (pos == std::string::npos) {
      return std::string();
    }
    if (pos == 0) {
      return "/";
    }
    current = current.substr(0, pos);
    if (is_windows_drive_prefix(current)) {
      return current + "/";
    }
  }
  return current;
}

inline std::string sanitize_path_component(const std::string &value) {
  static const char kIllegal[] = "\\/:*?\"<>|";
  std::string out = value;
  for (char &ch : out) {
    for (const char *cursor = kIllegal; *cursor != '\0'; ++cursor) {
      if (ch == *cursor) {
        ch = '_';
        break;
      }
    }
  }
  return out;
}

inline std::string sibling_temp_path(const std::string &path,
                                     const std::string &suffix) {
  return path + suffix;
}

inline uint64_t temp_process_id() {
#ifdef _WIN32
  return static_cast<uint64_t>(_getpid());
#else
  return static_cast<uint64_t>(getpid());
#endif
}

inline std::string atomic_temp_path(const std::string &path, uint64_t serial) {
  static std::atomic<uint64_t> counter{0};
  const uint64_t n = serial != 0 ? serial : counter.fetch_add(1) + 1;
  return path + ".tmp-" + std::to_string(temp_process_id()) + "-" +
         std::to_string(n);
}

inline bool temp_path_exists_error(int error) {
#ifdef _WIN32
  return error == EEXIST || error == ERROR_FILE_EXISTS ||
         error == ERROR_ALREADY_EXISTS;
#else
  return error == EEXIST;
#endif
}

#ifdef _WIN32
inline FILE *open_temp_file(const std::filesystem::path &fs_temp,
                            bool owner_only, int &open_error) {
  if (!owner_only) {
    FILE *plain = ::_wfopen(fs_temp.c_str(), L"wbx");
    if (plain == nullptr) {
      open_error = errno;
    }
    return plain;
  }
  HANDLE token = nullptr;
  if (!::OpenProcessToken(::GetCurrentProcess(), TOKEN_QUERY, &token)) {
    open_error = static_cast<int>(::GetLastError());
    return nullptr;
  }
  DWORD needed = 0;
  ::GetTokenInformation(token, ::TokenUser, nullptr, 0, &needed);
  std::vector<BYTE> token_buffer(needed);
  bool ok = needed > 0 &&
            ::GetTokenInformation(token, ::TokenUser, token_buffer.data(),
                                  needed, &needed) != 0;
  std::vector<BYTE> sid_buffer;
  if (ok) {
    const PSID sid = reinterpret_cast<TOKEN_USER *>(token_buffer.data())->User.Sid;
    const DWORD sid_length = ::GetLengthSid(sid);
    sid_buffer.resize(sid_length);
    ok = sid_length > 0 && ::CopySid(sid_length, sid_buffer.data(), sid) != 0;
  }
  ::CloseHandle(token);
  if (!ok) {
    open_error = static_cast<int>(::GetLastError());
    return nullptr;
  }
  EXPLICIT_ACCESS_W access{};
  access.grfAccessPermissions = GENERIC_ALL;
  access.grfAccessMode = SET_ACCESS;
  access.grfInheritance = NO_INHERITANCE;
  access.Trustee.TrusteeForm = TRUSTEE_IS_SID;
  access.Trustee.TrusteeType = TRUSTEE_IS_USER;
  access.Trustee.ptstrName = reinterpret_cast<LPWSTR>(sid_buffer.data());
  PACL acl = nullptr;
  if (::SetEntriesInAclW(1, &access, nullptr, &acl) != ERROR_SUCCESS) {
    open_error = static_cast<int>(::GetLastError());
    return nullptr;
  }
  SECURITY_DESCRIPTOR descriptor;
  const bool descriptor_ok =
      ::InitializeSecurityDescriptor(&descriptor, SECURITY_DESCRIPTOR_REVISION) != 0 &&
      ::SetSecurityDescriptorDacl(&descriptor, TRUE, acl, FALSE) != 0;
  SECURITY_ATTRIBUTES attributes{};
  attributes.nLength = sizeof(attributes);
  attributes.lpSecurityDescriptor = descriptor_ok ? &descriptor : nullptr;
  attributes.bInheritHandle = FALSE;
  HANDLE handle =
      descriptor_ok
          ? ::CreateFileW(fs_temp.c_str(), GENERIC_WRITE, 0, &attributes,
                          CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr)
          : INVALID_HANDLE_VALUE;
  ::LocalFree(acl);
  if (handle == INVALID_HANDLE_VALUE) {
    open_error = static_cast<int>(::GetLastError());
    return nullptr;
  }
  const int fd = ::_open_osfhandle(reinterpret_cast<intptr_t>(handle),
                                   _O_WRONLY | _O_BINARY);
  if (fd < 0) {
    ::CloseHandle(handle);
    open_error = errno;
    return nullptr;
  }
  FILE *result = ::_fdopen(fd, "wb");
  if (result == nullptr) {
    open_error = errno;
    ::_close(fd);
    return nullptr;
  }
  return result;
}
#else
inline FILE *open_temp_file(const std::filesystem::path &fs_temp,
                            bool owner_only, int &open_error) {
  const int fd = ::open(fs_temp.c_str(), O_CREAT | O_EXCL | O_WRONLY,
                        owner_only ? 0600 : 0666);
  if (fd < 0) {
    open_error = errno;
    return nullptr;
  }
  FILE *handle = ::fdopen(fd, "w");
  if (handle == nullptr) {
    open_error = errno;
    ::close(fd);
    std::error_code cleanup_ec;
    std::filesystem::remove(fs_temp, cleanup_ec);
    return nullptr;
  }
  return handle;
}
#endif

inline bool write_file_atomically(const std::string &path,
                                  const std::string &content,
                                  bool owner_only = false) {
  if (path.empty()) {
    return false;
  }
  const std::filesystem::path fs_target = to_fs_path(path);
  std::string temp_path;
  std::filesystem::path fs_temp;
  FILE *handle = nullptr;
  for (int attempt = 0; attempt < 16; ++attempt) {
    temp_path = atomic_temp_path(path, 0);
    fs_temp = to_fs_path(temp_path);
    int open_error = 0;
    handle = open_temp_file(fs_temp, owner_only, open_error);
    if (handle != nullptr) {
      break;
    }
    if (!temp_path_exists_error(open_error)) {
      return false;
    }
  }
  if (handle == nullptr) {
    return false;
  }
  {
    const bool wrote = content.empty() ||
                       std::fwrite(content.data(), 1, content.size(), handle) ==
                           content.size();
#ifndef _WIN32
    if (wrote && (std::fflush(handle) != 0 || ::fsync(::fileno(handle)) != 0)) {
      std::fclose(handle);
      std::error_code sync_ec;
      std::filesystem::remove(fs_temp, sync_ec);
      return false;
    }
#else
    if (wrote && (std::fflush(handle) != 0 || ::_commit(::_fileno(handle)) != 0)) {
      std::fclose(handle);
      std::error_code sync_ec;
      std::filesystem::remove(fs_temp, sync_ec);
      return false;
    }
#endif
    const bool closed = std::fclose(handle) == 0;
    if (!wrote || !closed) {
      std::error_code cleanup_ec;
      std::filesystem::remove(fs_temp, cleanup_ec);
      return false;
    }
  }
  std::error_code ec;
  for (int attempt = 0; attempt < 32; ++attempt) {
    std::filesystem::rename(fs_temp, fs_target, ec);
    if (!ec) {
      return true;
    }
    std::this_thread::yield();
  }
  std::error_code cleanup_ec;
  std::filesystem::remove(fs_temp, cleanup_ec);
  return false;
}
} // namespace game_develop_autopilot

#endif