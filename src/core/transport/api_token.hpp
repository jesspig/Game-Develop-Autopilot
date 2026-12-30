#ifndef GDA_API_TOKEN_HPP
#define GDA_API_TOKEN_HPP

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

namespace game_develop_autopilot {
namespace api_token {

constexpr size_t kTokenBytes = 32;

using RandomBytesFn = std::function<bool(uint8_t *, size_t)>;

RandomBytesFn random_bytes_slot();
void register_random_bytes(RandomBytesFn provider);
bool random_bytes(uint8_t *buffer, size_t size);

std::string to_hex(const uint8_t *bytes, size_t size);
std::string generate_token();
bool constant_time_equals(const std::string &expected,
                          const std::string &provided);

} // namespace api_token
} // namespace game_develop_autopilot

#endif
