#include "core/transport/ipc_framing.hpp"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <string>
#include <utility>

namespace game_develop_autopilot {
namespace ipc_framing {

namespace {

constexpr std::size_t kMinFrameBytes = 1024;
constexpr std::size_t kMaxFrameBytesLimit = 16 * 1024 * 1024;

std::atomic<std::uint64_t> g_limits_packed{
    (static_cast<std::uint64_t>(kMaxUnauthenticatedFrameBytes) << 32) |
    static_cast<std::uint64_t>(kMaxFrameBytes)};

std::pair<std::size_t, std::size_t> snapshot_frame_limits() {
  const std::uint64_t packed = g_limits_packed.load(std::memory_order_acquire);
  return {static_cast<std::size_t>(packed >> 32),
          static_cast<std::size_t>(packed & 0xFFFFFFFFu)};
}

bool parse_frame_limit(const char *name, std::size_t fallback,
                       std::size_t &out, std::string &error) {
  const char *raw = std::getenv(name);
  if (raw == nullptr || *raw == '\0') {
    out = fallback;
    return true;
  }
  std::size_t value = 0;
  for (const char *p = raw; *p != '\0'; ++p) {
    if (*p < '0' || *p > '9') {
      error = std::string(name) + " must be a decimal byte count";
      return false;
    }
    const std::size_t digit = static_cast<std::size_t>(*p - '0');
    if (value > (std::numeric_limits<std::size_t>::max() - digit) / 10) {
      error = std::string(name) + " is out of range";
      return false;
    }
    value = value * 10 + digit;
  }
  if (value < kMinFrameBytes || value > kMaxFrameBytesLimit) {
    error = std::string(name) + " must be between " +
            std::to_string(kMinFrameBytes) + " and " +
            std::to_string(kMaxFrameBytesLimit);
    return false;
  }
  out = value;
  return true;
}

} // namespace

std::pair<std::size_t, std::size_t> frame_limits() {
  return snapshot_frame_limits();
}

std::size_t max_frame_bytes(bool authenticated) {
  const std::pair<std::size_t, std::size_t> limits = snapshot_frame_limits();
  return authenticated ? limits.second : limits.first;
}

bool load_frame_limits(std::size_t unauthenticated_bytes,
                       std::size_t authenticated_bytes, std::string &error) {
  if (unauthenticated_bytes < kMinFrameBytes ||
      unauthenticated_bytes > kMaxFrameBytesLimit ||
      authenticated_bytes < kMinFrameBytes ||
      authenticated_bytes > kMaxFrameBytesLimit ||
      unauthenticated_bytes > authenticated_bytes) {
    error = "IPC frame limits must be between " +
            std::to_string(kMinFrameBytes) + " and " +
            std::to_string(kMaxFrameBytesLimit) +
            ", with the unauthenticated limit not exceeding the authenticated limit";
    return false;
  }
  std::size_t resolved_unauthenticated = unauthenticated_bytes;
  std::size_t resolved_authenticated = authenticated_bytes;
  if (!parse_frame_limit("GDA_IPC_UNAUTH_FRAME_BYTES", unauthenticated_bytes,
                         resolved_unauthenticated, error)) {
    return false;
  }
  if (!parse_frame_limit("GDA_IPC_AUTH_FRAME_BYTES", authenticated_bytes,
                         resolved_authenticated, error)) {
    return false;
  }
  if (resolved_unauthenticated > resolved_authenticated) {
    error = "GDA_IPC_UNAUTH_FRAME_BYTES must not exceed GDA_IPC_AUTH_FRAME_BYTES";
    return false;
  }
  const std::size_t handshake_ceiling =
      std::min<std::size_t>(64 * 1024, resolved_authenticated / 8);
  if (resolved_unauthenticated > handshake_ceiling) {
    error = "GDA_IPC_UNAUTH_FRAME_BYTES must stay below the authenticated frame limit";
    return false;
  }
  g_limits_packed.store(
      (static_cast<std::uint64_t>(resolved_unauthenticated) << 32) |
          static_cast<std::uint64_t>(resolved_authenticated),
      std::memory_order_release);
  return true;
}

ExtractedFrames extract_length_prefixed(const std::string &buffer,
                                        std::size_t max_frame_bytes) {
  ExtractedFrames result;
  std::size_t offset = 0;
  while (buffer.size() - offset >= 4) {
    const std::uint32_t size =
        (static_cast<std::uint32_t>(
             static_cast<unsigned char>(buffer[offset])) << 24) |
        (static_cast<std::uint32_t>(
             static_cast<unsigned char>(buffer[offset + 1])) << 16) |
        (static_cast<std::uint32_t>(
             static_cast<unsigned char>(buffer[offset + 2])) << 8) |
        static_cast<std::uint32_t>(
            static_cast<unsigned char>(buffer[offset + 3]));
    if (size > max_frame_bytes) {
      result.overflow = true;
      result.remainder.clear();
      return result;
    }
    if (buffer.size() - offset - 4 < size) {
      break;
    }
    result.frames.emplace_back(buffer, offset + 4, size);
    offset += 4 + size;
  }
  result.remainder = buffer.substr(offset);
  return result;
}


bool parse_frame_header(const std::string &buffer, std::size_t offset,
                        std::size_t &size_out) {
  if (offset > buffer.size() || buffer.size() - offset < 4) {
    return false;
  }
  size_out =
      (static_cast<std::size_t>(static_cast<unsigned char>(buffer[offset])) << 24) |
      (static_cast<std::size_t>(static_cast<unsigned char>(buffer[offset + 1])) << 16) |
      (static_cast<std::size_t>(static_cast<unsigned char>(buffer[offset + 2])) << 8) |
      static_cast<std::size_t>(static_cast<unsigned char>(buffer[offset + 3]));
  return true;
}

bool extract_next_frame(const std::string &buffer, std::size_t &offset,
                        std::size_t max_frame_bytes, std::string &frame) {
  std::size_t size = 0;
  if (!parse_frame_header(buffer, offset, size) || size > max_frame_bytes) {
    return false;
  }
  if (buffer.size() - offset - 4 < size) {
    return false;
  }
  frame.assign(buffer, offset + 4, size);
  offset += 4 + size;
  return true;
}

bool framing_overflow_ahead(const std::string &buffer, std::size_t offset,
                            std::size_t max_frame_bytes) {
  std::size_t cursor = offset;
  std::size_t size = 0;
  while (parse_frame_header(buffer, cursor, size)) {
    if (size > max_frame_bytes) {
      return true;
    }
    if (buffer.size() - cursor - 4 < size) {
      return false;
    }
    cursor += 4 + size;
  }
  return false;
}

bool framing_overflow_next(const std::string &buffer, std::size_t offset,
                           std::size_t max_frame_bytes) {
  std::size_t size = 0;
  if (!parse_frame_header(buffer, offset, size)) {
    return false;
  }
  return size > max_frame_bytes;
}

std::string encode_length_prefixed(const std::string &payload) {
  const std::uint32_t size = static_cast<std::uint32_t>(payload.size());
  std::string frame;
  frame.reserve(4 + payload.size());
  frame.push_back(static_cast<char>((size >> 24) & 0xFFu));
  frame.push_back(static_cast<char>((size >> 16) & 0xFFu));
  frame.push_back(static_cast<char>((size >> 8) & 0xFFu));
  frame.push_back(static_cast<char>(size & 0xFFu));
  frame.append(payload);
  return frame;
}

} // namespace ipc_framing
} // namespace game_develop_autopilot
