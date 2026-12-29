#include "core/observability/editor_output_log.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <iterator>
#include <random>
#include <system_error>
#include <utility>

#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

#include <version.hpp>

#include "core/observability/log_rotation.hpp"
#include "core/path_util.hpp"
#include "util/json_value.hpp"

namespace game_develop_autopilot {

namespace {

using Json = util::JsonValue;

std::int64_t output_now_ms() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

std::int64_t output_pid() {
#ifdef _WIN32
  return static_cast<std::int64_t>(_getpid());
#else
  return static_cast<std::int64_t>(getpid());
#endif
}

std::string output_utc(std::int64_t ts_ms) {
  const std::time_t seconds = static_cast<std::time_t>(ts_ms / 1000);
  std::tm tm{};
#ifdef _WIN32
  gmtime_s(&tm, &seconds);
#else
  gmtime_r(&seconds, &tm);
#endif
  const int millis = static_cast<int>(ts_ms % 1000 + 1000) % 1000;
  char buf[40];
  std::snprintf(buf, sizeof(buf), "%04d-%02d-%02dT%02d:%02d:%02d.%03dZ", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec, millis);
  return std::string(buf);
}

std::string output_stamp(std::int64_t ts_ms) {
  const std::time_t seconds = static_cast<std::time_t>(ts_ms / 1000);
  std::tm tm{};
#ifdef _WIN32
  localtime_s(&tm, &seconds);
#else
  localtime_r(&seconds, &tm);
#endif
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%04d%02d%02d-%02d%02d%02d", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
  return std::string(buf);
}

std::string output_random_hex() {
  static std::mutex mutex;
  static std::random_device device;
  static std::uint64_t counter = 0;
  std::lock_guard<std::mutex> lock(mutex);
  std::uint64_t value = (static_cast<std::uint64_t>(device()) << 32) ^ device();
  value ^= ++counter * 0x9e3779b97f4a7c15ULL;
  char buf[17];
  std::snprintf(buf, sizeof(buf), "%016llx", static_cast<unsigned long long>(value));
  return std::string(buf, 16);
}

std::string read_tail_file(const std::string &path, std::size_t max_bytes) {
  std::ifstream in(std::filesystem::u8path(path), std::ios::binary);
  if (!in) return std::string();
  in.seekg(0, std::ios::end);
  const std::streamoff size = in.tellg();
  if (size <= 0) return std::string();
  std::streamoff offset = 0;
  if (max_bytes > 0 && static_cast<std::size_t>(size) > max_bytes) offset = size - static_cast<std::streamoff>(max_bytes);
  in.seekg(offset, std::ios::beg);
  std::string out(static_cast<std::size_t>(size - offset), '\0');
  in.read(&out[0], static_cast<std::streamsize>(out.size()));
  out.resize(static_cast<std::size_t>(in.gcount()));
  return out;
}

Json read_meta(const std::string &path) {
  std::ifstream in(std::filesystem::u8path(path), std::ios::binary);
  if (!in) return Json(Json::object_tag);
  std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  try {
    Json parsed = Json::Parse(text);
    if (parsed.IsObject()) return parsed;
  } catch (...) {
  }
  return Json(Json::object_tag);
}

} // namespace

struct EditorOutputLog::Impl {
  mutable std::mutex mutex;
  std::string project_root;
  std::string log_root;
  std::string segments_root;
  std::string segment_id;
  std::string segment_dir;
  std::string output_path;
  std::int64_t started_ms = 0;
  std::uint64_t bytes = 0;
  bool active = false;
  bool writer_failed = false;
  std::ofstream out;
  void write_meta(bool complete);
  void close_segment_locked(const std::string &reason, std::int64_t ended_ms);
  bool open_segment_locked(const std::string &reason);
};

void EditorOutputLog::Impl::write_meta(bool complete) {
  if (segment_dir.empty()) return;
  Json meta(Json::object_tag);
  meta["schema_version"] = 1;
  meta["kind"] = "gda.editor_output.segment";
  meta["source"] = "editor_output";
  meta["segment_id"] = segment_id;
  meta["project_root"] = project_root;
  meta["gda_version"] = GDA_VERSION;
  meta["pid"] = output_pid();
  meta["output_file"] = "output.log";
  meta["started_at_ms"] = started_ms;
  meta["started_at"] = output_utc(started_ms);
  meta["bytes"] = static_cast<std::int64_t>(bytes);
  meta["complete"] = complete;
  if (writer_failed) meta["writer_failed"] = true;
  if (!write_file_atomically(join_path(segment_dir, "meta.json"), meta.Dump(2))) {
    writer_failed = true;
  }
}

void EditorOutputLog::Impl::close_segment_locked(const std::string &reason, std::int64_t ended_ms) {
  bool stream_ok = true;
  if (out.is_open()) {
    out.flush();
    if (!out.good()) stream_ok = false;
    out.close();
    if (!out.good()) stream_ok = false;
  }
  if (!stream_ok) {
    writer_failed = true;
  }
  if (segment_id.empty()) return;
  Json meta = read_meta(join_path(segment_dir, "meta.json"));
  meta["ended_at_ms"] = ended_ms;
  meta["ended_at"] = output_utc(ended_ms);
  meta["end_reason"] = reason;
  meta["bytes"] = static_cast<std::int64_t>(bytes);
  meta["complete"] = !writer_failed;
  if (writer_failed) meta["writer_failed"] = true;
  if (!write_file_atomically(join_path(segment_dir, "meta.json"), meta.Dump(2))) {
    writer_failed = true;
  }
}

bool EditorOutputLog::Impl::open_segment_locked(const std::string &reason) {
  const std::int64_t now = output_now_ms();
  std::error_code ec;
  std::filesystem::create_directories(to_fs_path(segments_root), ec);
  if (ec || !std::filesystem::is_directory(to_fs_path(segments_root), ec) || ec) {
    return false;
  }
  const std::string id = output_stamp(now) + "-editor-output-" + std::to_string(output_pid()) + "-" + output_random_hex();
  const std::string dir = join_path(segments_root, id);
  std::filesystem::create_directories(to_fs_path(dir), ec);
  if (ec) return false;
  const std::string path = join_path(dir, "output.log");
  out.clear();
  out.open(std::filesystem::u8path(path), std::ios::app | std::ios::binary);
  if (!out.is_open()) {
    writer_failed = true;
    return false;
  }
  writer_failed = false;
  segment_id = id;
  segment_dir = dir;
  output_path = path;
  started_ms = now;
  bytes = 0;
  Json meta(Json::object_tag);
  meta["schema_version"] = 1;
  meta["kind"] = "gda.editor_output.segment";
  meta["source"] = "editor_output";
  meta["segment_id"] = id;
  meta["project_root"] = project_root;
  meta["gda_version"] = GDA_VERSION;
  meta["pid"] = output_pid();
  meta["output_file"] = "output.log";
  meta["started_at_ms"] = now;
  meta["started_at"] = output_utc(now);
  meta["start_reason"] = reason;
  meta["bytes"] = 0;
  meta["complete"] = false;
  Json pointer(Json::object_tag);
  pointer["schema_version"] = 1;
  pointer["kind"] = "gda.editor_output.latest";
  pointer["segment_id"] = id;
  pointer["started_at_ms"] = now;
  pointer["path"] = std::string("segments/") + id;
  pointer["output"] = std::string("segments/") + id + "/output.log";
  if (!write_file_atomically(join_path(log_root, "latest.json"), pointer.Dump(2))) {
    writer_failed = true;
  }
  if (writer_failed) {
    meta["writer_failed"] = true;
  }
  if (!write_file_atomically(join_path(dir, "meta.json"), meta.Dump(2))) {
    writer_failed = true;
  }
  log_rotation::prune_segments(segments_root, dir);
  return true;
}

EditorOutputLog::EditorOutputLog() : impl_(std::make_unique<Impl>()) {}

EditorOutputLog::~EditorOutputLog() { shutdown(); }

EditorOutputLog &EditorOutputLog::instance() {
  static EditorOutputLog log;
  return log;
}

bool EditorOutputLog::initialize(const std::string &project_root) {
  Impl &d = *impl_;
  std::lock_guard<std::mutex> lock(d.mutex);
  if (d.active) return true;
  const std::string normalized = trim_path_trailing_separators(project_root);
  if (normalized.empty()) return false;
  d.project_root = normalized;
  d.log_root = join_path(join_path(normalized, ".gda"), "logs/editor-output");
  d.segments_root = join_path(d.log_root, "segments");
  std::error_code ec;
  std::filesystem::create_directories(to_fs_path(d.segments_root), ec);
  if (ec) return false;
  if (!d.open_segment_locked("editor.start")) return false;
  d.active = true;
  return true;
}

void EditorOutputLog::shutdown() {
  Impl &d = *impl_;
  std::lock_guard<std::mutex> lock(d.mutex);
  if (!d.active) return;
  d.close_segment_locked("editor.exit", output_now_ms());
  d.active = false;
}

bool EditorOutputLog::active() const {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  return impl_->active;
}

std::string EditorOutputLog::segment_id() const {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  return impl_->segment_id;
}

std::string EditorOutputLog::segment_dir() const {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  return impl_->segment_dir;
}

std::string EditorOutputLog::output_path() const {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  return impl_->output_path;
}

std::string EditorOutputLog::log_root() const {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  return impl_->log_root;
}

void EditorOutputLog::append(const std::string &text, bool is_error) {
  (void)is_error;
  Impl &d = *impl_;
  std::lock_guard<std::mutex> lock(d.mutex);
  if (!d.active || !d.out.is_open()) return;
  d.out.write(text.data(), static_cast<std::streamsize>(text.size()));
  const bool added_newline = text.empty() || text.back() != '\n';
  if (added_newline) d.out.put('\n');
  d.out.flush();
  if (!d.out.good()) {
    d.writer_failed = true;
  } else {
    d.bytes += text.size() + (added_newline ? 1u : 0u);
  }
}

void EditorOutputLog::begin_segment(const std::string &reason) {
  Impl &d = *impl_;
  std::lock_guard<std::mutex> lock(d.mutex);
  if (!d.active) return;
  d.close_segment_locked(reason, output_now_ms());
  if (!d.open_segment_locked(reason)) {
    d.segment_id.clear();
    d.segment_dir.clear();
    d.output_path.clear();
    d.active = false;
  }
}

std::vector<EditorOutputSegment> EditorOutputLog::list_segments() const {
  Impl &d = *impl_;
  std::lock_guard<std::mutex> lock(d.mutex);
  std::vector<EditorOutputSegment> out;
  if (d.segments_root.empty()) return out;
  std::error_code ec;
  std::filesystem::directory_iterator it(to_fs_path(d.segments_root), ec);
  if (ec) return out;
  for (const auto &entry : it) {
    std::error_code entry_ec;
    if (!entry.is_directory(entry_ec) || entry_ec) continue;
    const std::string id = entry.path().filename().u8string();
    const std::string dir = join_path(d.segments_root, id);
    const Json meta = read_meta(join_path(dir, "meta.json"));
    EditorOutputSegment segment;
    segment.segment_id = id;
    const Json *started = meta.Find("started_at");
    if (started && started->IsString()) segment.started_at = started->GetString();
    const Json *ended = meta.Find("ended_at");
    if (ended && ended->IsString()) segment.ended_at = ended->GetString();
    const Json *reason = meta.Find("end_reason");
    if (reason && reason->IsString()) segment.end_reason = reason->GetString();
    const Json *complete = meta.Find("complete");
    segment.complete = complete && complete->IsBool() && complete->GetBool();
    const Json *size = meta.Find("bytes");
    if (size && size->IsInt()) segment.bytes = static_cast<std::uint64_t>(size->GetInt());
    segment.path = join_path(dir, "output.log");
    out.push_back(std::move(segment));
  }
  std::sort(out.begin(), out.end(), [](const EditorOutputSegment &a, const EditorOutputSegment &b) { return a.segment_id < b.segment_id; });
  return out;
}

std::string EditorOutputLog::read_segment(const std::string &segment_id, std::size_t max_bytes) const {
  Impl &d = *impl_;
  std::string path;
  {
    std::lock_guard<std::mutex> lock(d.mutex);
    if (d.segments_root.empty()) return std::string();
    if (segment_id.find('/') != std::string::npos || segment_id.find('\\') != std::string::npos || segment_id.find("..") != std::string::npos) return std::string();
    path = join_path(join_path(d.segments_root, segment_id), "output.log");
  }
  return read_tail_file(path, max_bytes);
}

std::string EditorOutputLog::read_current(std::size_t max_bytes) const {
  std::string path;
  {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    path = impl_->output_path;
  }
  return path.empty() ? std::string() : read_tail_file(path, max_bytes);
}

} // namespace game_develop_autopilot
