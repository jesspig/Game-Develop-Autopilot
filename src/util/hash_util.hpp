#ifndef GDA_HASH_UTIL_HPP
#define GDA_HASH_UTIL_HPP

#include <cstdint>
#include <string>

namespace game_develop_autopilot {
namespace util {

inline constexpr uint64_t kFnvOffsetBasis = 14695981039346656037ULL;
inline constexpr uint64_t kFnvPrime = 1099511628211ULL;

inline void fnv1a64_update(uint64_t &hash, const char *data, size_t size) {
  for (size_t i = 0; i < size; ++i) {
    hash ^= static_cast<uint64_t>(static_cast<unsigned char>(data[i]));
    hash *= kFnvPrime;
  }
}

inline uint64_t fnv1a64(const std::string &bytes) {
  uint64_t hash = kFnvOffsetBasis;
  fnv1a64_update(hash, bytes.data(), bytes.size());
  return hash;
}

inline uint64_t fnv1a64_chars(const char *data, size_t size) {
  uint64_t hash = kFnvOffsetBasis;
  fnv1a64_update(hash, data, size);
  return hash;
}

inline std::string fnv1a64_hex_from_hash(uint64_t hash) {
  static const char digits[] = "0123456789abcdef";
  std::string out(16, '0');
  for (int i = 15; i >= 0; --i) {
    out[static_cast<size_t>(i)] = digits[hash & 0xFULL];
    hash >>= 4;
  }
  return out;
}

inline std::string fnv1a64_hex(const std::string &bytes) {
  return fnv1a64_hex_from_hash(fnv1a64(bytes));
}


} // namespace util
} // namespace game_develop_autopilot

#endif
