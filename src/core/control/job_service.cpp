#include "core/control/job_service.hpp"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "core/protocol/gcp_envelope.hpp"

namespace gda {
namespace control {
namespace {

constexpr std::size_t kMaxTasks = 4096;

std::string job_flatten(const std::string &text) {
  std::string out;
  out.reserve(text.size());
  for (char c : text) {
    if (c == '\t' || c == '\n' || c == '\r' || c == '|') {
      out.push_back(' ');
      continue;
    }
    out.push_back(c);
  }
  return out;
}

std::vector<std::string> job_split_fields(const std::string &line) {
  std::vector<std::string> out;
  std::size_t start = 0;
  while (start <= line.size()) {
    const std::size_t end = line.find('\t', start);
    if (end == std::string::npos) {
      out.push_back(line.substr(start));
      break;
    }
    out.push_back(line.substr(start, end - start));
    start = end + 1;
  }
  return out;
}

template <typename T> bool job_parse_int(const std::string &text, T &out) {
  if (text.empty()) {
    return false;
  }
  const char *begin = text.data();
  const char *end = begin + text.size();
  const std::from_chars_result result = std::from_chars(begin, end, out);
  return result.ec == std::errc() && result.ptr == end;
}

} // namespace

JobService::JobService(std::int64_t default_ttl_ms)
    : default_ttl_ms_(default_ttl_ms) {}

std::string JobService::make_task_id() {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  ++task_counter_;
  return "task-" + std::to_string(task_counter_);
}

TaskRecord *JobService::mutable_find(const TaskKey &key) const {
  const std::map<std::string, TaskRecord>::iterator found =
      tasks_.find(key.task_id);
  if (found == tasks_.end()) {
    return nullptr;
  }
  if (found->second.key.instance_id != key.instance_id ||
      found->second.key.generation != key.generation) {
    return nullptr;
  }
  return &found->second;
}

const TaskRecord *JobService::const_find(const TaskKey &key) const {
  const std::map<std::string, TaskRecord>::const_iterator found =
      tasks_.find(key.task_id);
  if (found == tasks_.end()) {
    return nullptr;
  }
  if (found->second.key.instance_id != key.instance_id ||
      found->second.key.generation != key.generation) {
    return nullptr;
  }
  return &found->second;
}

TaskRecord JobService::create(const std::string &instance_id,
                              std::int64_t generation,
                              const std::string &task_id, std::int64_t ttl_ms,
                              std::int64_t now_ms, const TaskOwner &owner) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  TaskRecord record;
  record.key.instance_id = instance_id;
  record.key.generation = generation;
  record.key.task_id = task_id.empty() ? make_task_id() : task_id;
  record.owner = owner;
  record.state = gcp::TaskState::pending;
  record.cancel_stage = gcp::CancelStage::requested;
  record.created_at_ms = now_ms;
  record.updated_at_ms = now_ms;
  record.ttl_ms = ttl_ms > 0 ? ttl_ms : default_ttl_ms_;
  if (tasks_.size() >= kMaxTasks &&
      tasks_.find(record.key.task_id) == tasks_.end()) {
    std::map<std::string, TaskRecord>::iterator victim = tasks_.end();
    for (std::map<std::string, TaskRecord>::iterator it = tasks_.begin();
         it != tasks_.end(); ++it) {
      if (victim == tasks_.end() ||
          (gcp::is_terminal_task(it->second.state) &&
           !gcp::is_terminal_task(victim->second.state)) ||
          (gcp::is_terminal_task(it->second.state) ==
               gcp::is_terminal_task(victim->second.state) &&
           it->second.updated_at_ms < victim->second.updated_at_ms)) {
        victim = it;
      }
    }
    if (victim != tasks_.end()) {
      cancel_bound_execution(victim->second.key, victim->second,
                             victim->second.updated_at_ms);
      tasks_.erase(victim);
    }
  }
  release_execution(record.key.task_id);
  tasks_[record.key.task_id] = record;
  return record;
}

TaskRecord JobService::create(
    const std::string &instance_id, std::int64_t generation,
    const std::string &task_id, std::int64_t ttl_ms, std::int64_t now_ms,
    const std::string &kind, std::int64_t request_id,
    const std::string &detail, std::int64_t deadline_ms,
    const TaskOwner &owner) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  TaskRecord record = create(instance_id, generation, task_id, ttl_ms, now_ms, owner);
  record.kind = kind;
  record.request_id = request_id;
  record.detail = detail;
  if (deadline_ms > 0 && now_ms > 0) {
    const std::int64_t max = std::numeric_limits<std::int64_t>::max();
    record.deadline_ms = deadline_ms <= max - now_ms ? now_ms + deadline_ms : max;
  } else {
    record.deadline_ms = 0;
  }
  tasks_[record.key.task_id] = record;
  return record;
}

bool JobService::exists(const TaskKey &key) const {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  return const_find(key) != nullptr;
}

bool JobService::is_owner(const TaskRecord &record,
                          const TaskOwner &viewer) const {
  const TaskOwner &held = record.owner;
  if (held.connection_id == 0 && held.client_run_id.empty() &&
      held.client_project.empty() && held.request_id.empty()) {
    return true;
  }
  if (!held.client_project.empty() || !viewer.client_project.empty()) {
    return !held.client_project.empty() &&
           held.client_project == viewer.client_project;
  }
  return held.connection_id == viewer.connection_id &&
         held.client_run_id == viewer.client_run_id;
}

bool JobService::is_owner(const TaskKey &key,
                          const TaskOwner &viewer) const {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  const TaskRecord *found = const_find(key);
  return found != nullptr && is_owner(*found, viewer);
}

bool JobService::bind_request(const TaskKey &key, std::int64_t request_id) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  TaskRecord *record = mutable_find(key);
  if (record == nullptr) {
    return false;
  }
  record->request_id = request_id;
  return true;
}

std::optional<TaskRecord>
JobService::find_by_request(std::int64_t request_id) const {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  if (request_id == 0) {
    return std::nullopt;
  }
  for (const std::pair<const std::string, TaskRecord> &item : tasks_) {
    if (item.second.request_id == request_id) {
      return item.second;
    }
  }
  return std::nullopt;
}

void JobService::release_execution(const std::string &task_id) const {
  execution_queues_.erase(task_id);
}

void JobService::cancel_bound_execution(const TaskKey &key,
                                        const TaskRecord &record,
                                        std::int64_t now_ms) const {
  const auto queue = execution_queues_.find(key.task_id);
  if (queue != execution_queues_.end() && queue->second != nullptr) {
    const auto execution = record.execution.lock();
    if (execution) {
      queue->second->cancel(*execution);
    }
  }
  request_cancel(key, now_ms);
  release_execution(key.task_id);
}

bool JobService::erase(const TaskKey &key) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  if (const_find(key) == nullptr) {
    return false;
  }
  release_execution(key.task_id);
  return tasks_.erase(key.task_id) != 0;
}

bool JobService::cancel_by_request(std::int64_t request_id,
                                   std::int64_t now_ms) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  const std::optional<TaskRecord> record = find_by_request(request_id);
  if (!record.has_value()) {
    return false;
  }
  return request_cancel(record->key, now_ms);
}

std::optional<TaskRecord> JobService::get(const TaskKey &key,
                                          std::int64_t now_ms) const {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  if (now_ms > 0) {
    expire(now_ms);
  }
  const TaskRecord *found = const_find(key);
  if (found == nullptr) {
    return std::nullopt;
  }
  return *found;
}

bool JobService::advance(const TaskKey &key, gcp::TaskState to,
                         std::int64_t now_ms) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  TaskRecord *record = mutable_find(key);
  if (record == nullptr || !gcp::can_transition(record->state, to)) {
    return false;
  }
  record->state = to;
  record->updated_at_ms = now_ms;
  return true;
}

bool JobService::set_progress(const TaskKey &key, int progress,
                              const std::string &message,
                              std::int64_t now_ms) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  TaskRecord *record = mutable_find(key);
  if (record == nullptr || gcp::is_terminal_task(record->state)) {
    return false;
  }
  record->progress = std::max(0, std::min(100, progress));
  record->progress_message = message;
  record->updated_at_ms = now_ms;
  return true;
}

bool JobService::set_result(const TaskKey &key, const std::string &result,
                            std::int64_t now_ms) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  TaskRecord *record = mutable_find(key);
  if (record == nullptr || gcp::is_terminal_task(record->state)) {
    return false;
  }
  if (record->state == gcp::TaskState::pending ||
      record->state == gcp::TaskState::blocked) {
    record->state = gcp::TaskState::running;
  }
  if (!gcp::can_transition(record->state, gcp::TaskState::succeeded)) {
    return false;
  }
  record->state = gcp::TaskState::succeeded;
  record->result = result;
  record->progress = 100;
  record->updated_at_ms = now_ms;
  return true;
}

bool JobService::fail(const TaskKey &key, gcp::ErrorCode code,
                      const std::string &message, std::int64_t now_ms) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  TaskRecord *record = mutable_find(key);
  if (record == nullptr || !gcp::can_transition(record->state,
                                                gcp::TaskState::failed)) {
    return false;
  }
  record->state = gcp::TaskState::failed;
  record->error = code;
  record->error_message = message;
  record->updated_at_ms = now_ms;
  return true;
}

bool JobService::bind_execution(
    const TaskKey &key, game_develop_autopilot::CommandQueue &queue,
    const std::shared_ptr<game_develop_autopilot::CommandQueue::Execution> &execution) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  auto *record = mutable_find(key);
  if (!record || !execution || record->state != gcp::TaskState::pending ||
      !record->execution.expired()) {
    return false;
  }
  record->execution = execution;
  execution_queues_[record->key.task_id] = &queue;
  return true;
}

bool JobService::stop_execution(const TaskKey &key, std::int64_t now_ms) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  auto *record = mutable_find(key);
  if (!record ||
      !gcp::can_transition(record->state, gcp::TaskState::cancelling)) {
    return false;
  }
  const auto queue = execution_queues_.find(record->key.task_id);
  if (queue == execution_queues_.end() || queue->second == nullptr) {
    return false;
  }
  const auto execution = record->execution.lock();
  if (!execution || !queue->second->cancel(*execution)) {
    return false;
  }
  return request_cancel(key, now_ms) &&
         advance_cancel(key, gcp::CancelStage::acknowledged, now_ms) &&
         advance_cancel(key, gcp::CancelStage::draining, now_ms) &&
         advance_cancel(key, gcp::CancelStage::completed, now_ms);
}

bool JobService::request_cancel(const TaskKey &key, std::int64_t now_ms) const {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  TaskRecord *record = mutable_find(key);
  if (record == nullptr || gcp::is_terminal_task(record->state)) {
    return false;
  }
  if (record->state == gcp::TaskState::cancelling) {
    return true;
  }
  if (!gcp::can_transition(record->state, gcp::TaskState::cancelling)) {
    return false;
  }
  record->state = gcp::TaskState::cancelling;
  record->cancel_stage = gcp::CancelStage::requested;
  record->updated_at_ms = now_ms;
  return true;
}

bool JobService::advance_cancel(const TaskKey &key, gcp::CancelStage stage,
                                std::int64_t now_ms) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  TaskRecord *record = mutable_find(key);
  if (record == nullptr || record->state != gcp::TaskState::cancelling) {
    return false;
  }
  if (!gcp::can_advance(record->cancel_stage, stage)) {
    return false;
  }
  record->cancel_stage = stage;
  record->updated_at_ms = now_ms;
  if (stage == gcp::CancelStage::completed) {
    record->state = gcp::TaskState::cancelled;
  }
  return true;
}

std::size_t JobService::expire(std::int64_t now_ms) const {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  std::size_t removed = 0;
  for (std::map<std::string, TaskRecord>::iterator it = tasks_.begin();
       it != tasks_.end();) {
    const TaskRecord &record = it->second;
    const bool ttl_expired =
        record.ttl_ms > 0 && gcp::is_terminal_task(record.state) &&
        record.updated_at_ms <=
            std::numeric_limits<std::int64_t>::max() - record.ttl_ms &&
        record.updated_at_ms + record.ttl_ms <= now_ms;
    if ((record.deadline_ms > 0 && now_ms > record.deadline_ms) ||
        ttl_expired) {
      cancel_bound_execution(record.key, record, now_ms);
      it = tasks_.erase(it);
      ++removed;
      continue;
    }
    ++it;
  }
  return removed;
}

std::vector<TaskRecord> JobService::list(const std::string &instance_id,
                                          std::int64_t generation,
                                          std::int64_t now_ms) const {
  return list(instance_id, generation, now_ms, nullptr);
}

std::vector<TaskRecord> JobService::list(const std::string &instance_id,
                                         std::int64_t generation,
                                         std::int64_t now_ms,
                                         const TaskOwner *viewer) const {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  if (now_ms > 0) {
    expire(now_ms);
  }
  std::vector<TaskRecord> out;
  for (const std::pair<const std::string, TaskRecord> &item : tasks_) {
    if (item.second.key.instance_id != instance_id ||
        item.second.key.generation != generation) {
      continue;
    }
    if (viewer != nullptr && !is_owner(item.second, *viewer)) {
      continue;
    }
    out.push_back(item.second);
  }
  return out;
}

void JobService::set_generation(const std::string &instance_id,
                                std::int64_t generation) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  generations_[instance_id] = generation;
}

std::int64_t JobService::generation(const std::string &instance_id) const {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  const std::map<std::string, std::int64_t>::const_iterator found =
      generations_.find(instance_id);
  return found == generations_.end() ? 0 : found->second;
}

std::size_t JobService::size() const {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  return tasks_.size();
}

std::string JobService::snapshot() const {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  std::string out;
  for (const std::pair<const std::string, TaskRecord> &item : tasks_) {
    const TaskRecord &record = item.second;
    std::ostringstream line;
    line << job_flatten(record.key.instance_id) << '\t' << record.key.generation
         << '\t' << job_flatten(record.key.task_id) << '\t'
         << static_cast<int>(record.state) << '\t' << record.progress << '\t'
         << job_flatten(record.progress_message) << '\t' << job_flatten(record.result)
         << '\t' << static_cast<int>(record.error) << '\t'
         << job_flatten(record.error_message) << '\t'
         << static_cast<int>(record.cancel_stage) << '\t'
         << record.created_at_ms << '\t' << record.updated_at_ms << '\t'
         << record.ttl_ms << '\t' << job_flatten(record.kind) << '\t'
         << record.request_id << '\t' << job_flatten(record.detail)
         << '\t' << record.deadline_ms << '\t'
         << record.owner.connection_id << '\t'
         << job_flatten(record.owner.client_run_id) << '\t'
         << job_flatten(record.owner.client_project) << '\t'
         << job_flatten(record.owner.request_id);
    out += line.str();
    out.push_back('\n');
  }
  return out;
}

bool JobService::restore(const std::string &text) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  std::map<std::string, TaskRecord> restored;
  std::size_t start = 0;
  while (start < text.size()) {
    const std::size_t end = text.find('\n', start);
    const std::string line =
        end == std::string::npos ? text.substr(start)
                                 : text.substr(start, end - start);
    const std::vector<std::string> fields = job_split_fields(line);
    if (fields.size() != 13u && fields.size() != 17u &&
        fields.size() != 21u) {
      return false;
    }
    TaskRecord record;
    int state = 0;
    int error = 0;
    int cancel_stage = 0;
    if (fields[2].empty() ||
        !job_parse_int(fields[1], record.key.generation) ||
        !job_parse_int(fields[3], state) ||
        !job_parse_int(fields[4], record.progress) ||
        !job_parse_int(fields[7], error) ||
        !job_parse_int(fields[9], cancel_stage) ||
        !job_parse_int(fields[10], record.created_at_ms) ||
        !job_parse_int(fields[11], record.updated_at_ms) ||
        !job_parse_int(fields[12], record.ttl_ms) ||
        (fields.size() >= 17u &&
         (!job_parse_int(fields[14], record.request_id) ||
          !job_parse_int(fields[16], record.deadline_ms))) ||
        (fields.size() == 21u &&
         !job_parse_int(fields[17], record.owner.connection_id))) {
      return false;
    }
    record.key.instance_id = fields[0];
    record.key.task_id = fields[2];
    record.state = static_cast<gcp::TaskState>(state);
    record.progress_message = fields[5];
    record.result = fields[6];
    record.error = static_cast<gcp::ErrorCode>(error);
    record.error_message = fields[8];
    record.cancel_stage = static_cast<gcp::CancelStage>(cancel_stage);
    if (fields.size() >= 17u) {
      record.kind = fields[13];
      record.detail = fields[15];
    }
    if (fields.size() == 21u) {
      record.owner.client_run_id = fields[18];
      record.owner.client_project = fields[19];
      record.owner.request_id = fields[20];
    }
    if (record.progress < 0 || record.progress > 100 || record.ttl_ms < 0 ||
        record.created_at_ms < 0 || record.updated_at_ms < 0 ||
        record.request_id < 0 || record.deadline_ms < 0 ||
        state < static_cast<int>(gcp::TaskState::pending) ||
        state > static_cast<int>(gcp::TaskState::failed) ||
        (error != static_cast<int>(gcp::ErrorCode::none) &&
         gcp::error_from_numeric(error) == gcp::ErrorCode::none) ||
        cancel_stage < static_cast<int>(gcp::CancelStage::requested) ||
        cancel_stage > static_cast<int>(gcp::CancelStage::completed)) {
      return false;
    }
    const bool valid_cancel_pair =
        record.state == gcp::TaskState::cancelling
            ? cancel_stage < static_cast<int>(gcp::CancelStage::completed)
            : (record.state == gcp::TaskState::cancelled
                   ? cancel_stage == static_cast<int>(gcp::CancelStage::completed)
                   : cancel_stage == static_cast<int>(gcp::CancelStage::requested));
    if (!valid_cancel_pair) {
      return false;
    }
    if (restored.size() >= kMaxTasks &&
        restored.find(record.key.task_id) == restored.end()) {
      return false;
    }
    restored[record.key.task_id] = record;
    if (end == std::string::npos) {
      break;
    }
    start = end + 1;
  }
  tasks_ = restored;
  execution_queues_.clear();
  for (const std::pair<const std::string, TaskRecord> &item : tasks_) {
    const std::string &id = item.first;
    if (id.rfind("task-", 0) != 0 || id.size() == 5) {
      continue;
    }
    std::size_t suffix = 0;
    if (job_parse_int(id.substr(5), suffix) && suffix > task_counter_) {
      task_counter_ = suffix;
    }
  }
  return true;
}

void JobService::clear() {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  tasks_.clear();
  execution_queues_.clear();
  generations_.clear();
}

} // namespace control
} // namespace gda
