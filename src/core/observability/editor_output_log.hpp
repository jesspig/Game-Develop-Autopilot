#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace game_develop_autopilot {

struct EditorOutputSegment {
  std::string segment_id;
  std::string started_at;
  std::string ended_at;
  std::string end_reason;
  std::string path;
  std::uint64_t bytes = 0;
  bool complete = false;
};

class EditorOutputLog {
public:
  static EditorOutputLog &instance();
  EditorOutputLog(const EditorOutputLog &) = delete;
  EditorOutputLog &operator=(const EditorOutputLog &) = delete;

  bool initialize(const std::string &project_root);
  void shutdown();
  bool active() const;
  std::string segment_id() const;
  std::string segment_dir() const;
  std::string output_path() const;
  std::string log_root() const;

  void append(const std::string &text, bool is_error);
  void begin_segment(const std::string &reason);

  std::vector<EditorOutputSegment> list_segments() const;
  std::string read_segment(const std::string &segment_id, std::size_t max_bytes = 0) const;
  std::string read_current(std::size_t max_bytes = 0) const;

private:
  EditorOutputLog();
  ~EditorOutputLog();
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

} // namespace game_develop_autopilot
