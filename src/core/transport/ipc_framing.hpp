#ifndef GDA_IPC_FRAMING_HPP
#define GDA_IPC_FRAMING_HPP

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace game_develop_autopilot {
namespace ipc_framing {

constexpr std::size_t kMaxFrameBytes = 4 * 1024 * 1024;
constexpr std::size_t kMaxUnauthenticatedFrameBytes = 8192;
constexpr std::size_t kLengthPrefixBytes = 4;

inline constexpr std::size_t max_wire_buffer_bytes() {
  return kMaxFrameBytes + kLengthPrefixBytes;
}

std::pair<std::size_t, std::size_t> frame_limits();
std::size_t max_frame_bytes(bool authenticated);
bool load_frame_limits(std::size_t unauthenticated_bytes,
                       std::size_t authenticated_bytes,
                       std::string &error);

struct ExtractedFrames {
  std::vector<std::string> frames;
  std::string remainder;
  bool overflow{false};
};

ExtractedFrames extract_length_prefixed(
    const std::string &buffer,
    std::size_t max_frame_bytes = kMaxFrameBytes);

bool extract_next_frame(const std::string &buffer, std::size_t &offset,
                        std::size_t max_frame_bytes, std::string &frame);

bool framing_overflow_ahead(const std::string &buffer, std::size_t offset,
                            std::size_t max_frame_bytes);

bool framing_overflow_next(const std::string &buffer, std::size_t offset,
                           std::size_t max_frame_bytes);

std::string encode_length_prefixed(const std::string &payload);

} // namespace ipc_framing
} // namespace game_develop_autopilot

#endif
