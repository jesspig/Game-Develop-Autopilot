#ifndef GDA_CAPTURE_RETENTION_HPP
#define GDA_CAPTURE_RETENTION_HPP

#include <cstddef>
#include <string>

namespace game_develop_autopilot {
namespace capture_retention {

inline std::string normalized_directory_key(const std::string &path) {
  std::string key;
  key.reserve(path.size());
  for (char c : path) {
    if (c == '\\')
      c = '/';
    if (c == '/' && !key.empty() && key.back() == '/')
      continue;
    key.push_back(c);
  }
  while (key.size() > 1 && key.back() == '/')
    key.pop_back();
  return key;
}

inline bool has_parent_segment(const std::string &key) {
  std::size_t start = 0;
  while (start < key.size()) {
    const std::size_t end = key.find('/', start);
    const std::size_t length =
        end == std::string::npos ? key.size() - start : end - start;
    if (length == 2 && key[start] == '.' && key[start + 1] == '.')
      return true;
    if (end == std::string::npos)
      break;
    start = end + 1;
  }
  return false;
}

inline std::string comparable_directory_key(const std::string &key) {
#ifdef _WIN32
  std::string out = key;
  for (char &c : out) {
    if (c >= 'A' && c <= 'Z')
      c = static_cast<char>(c - 'A' + 'a');
  }
  return out;
#else
  return key;
#endif
}

inline bool prune_allowed(const std::string &directory,
                          const std::string &captures_root) {
  if (directory.empty() || captures_root.empty())
    return false;
  const std::string dir = normalized_directory_key(directory);
  const std::string root = normalized_directory_key(captures_root);
  if (has_parent_segment(dir) || has_parent_segment(root))
    return false;
  const std::string left = comparable_directory_key(dir);
  const std::string right = comparable_directory_key(root);
  if (left == right)
    return true;
  return left.size() > right.size() &&
         left.compare(0, right.size(), right) == 0 && left[right.size()] == '/';
}

}
}

#endif
