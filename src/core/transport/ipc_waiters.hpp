#ifndef GDA_IPC_WAITERS_HPP
#define GDA_IPC_WAITERS_HPP

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace game_develop_autopilot {

class IpcWaiterSet {
public:
  using CancellationToken = std::shared_ptr<std::atomic<bool>>;
  using Task = std::function<void(const CancellationToken &)>;
  using ExceptionHandler = std::function<void()>;

  IpcWaiterSet() = default;
  IpcWaiterSet(const IpcWaiterSet &) = delete;
  IpcWaiterSet &operator=(const IpcWaiterSet &) = delete;
  ~IpcWaiterSet() { join(); }

  void open();
  void set_exception_handler(ExceptionHandler handler);
  bool spawn(Task task, ExceptionHandler on_exception = ExceptionHandler());
  void cancel();
  void join();
  std::size_t size() const;

private:
  struct WorkItem {
    std::uint64_t id = 0;
    Task task;
    ExceptionHandler on_exception;
    CancellationToken cancelled;
  };

  void worker_loop();
  void start_workers_locked(std::unique_lock<std::mutex> &lock);
  static std::size_t default_worker_count();

  ExceptionHandler exception_handler_;
  mutable std::mutex mutex_;
  mutable std::condition_variable work_cv_;
  std::deque<WorkItem> queue_;
  std::unordered_map<std::uint64_t, CancellationToken> active_;
  std::vector<std::thread> workers_;
  std::uint64_t next_id_{1};
  bool accepting_{false};
  bool shutdown_{false};
};

inline std::size_t IpcWaiterSet::default_worker_count() {
  const unsigned hc = std::thread::hardware_concurrency();
  if (hc == 0) {
    return 8;
  }
  if (hc < 4) {
    return 4;
  }
  if (hc > 16) {
    return 16;
  }
  return hc;
}

inline void IpcWaiterSet::start_workers_locked(std::unique_lock<std::mutex> &lock) {
  if (!workers_.empty()) {
    return;
  }
  const std::size_t count = default_worker_count();
  workers_.reserve(count);
  try {
    for (std::size_t i = 0; i < count; ++i) {
      workers_.emplace_back([this]() { worker_loop(); });
    }
  } catch (...) {
    accepting_ = false;
    shutdown_ = true;
    work_cv_.notify_all();
    lock.unlock();
    for (std::thread &worker : workers_) {
      if (worker.joinable()) {
        worker.join();
      }
    }
    workers_.clear();
    throw;
  }
}

inline void IpcWaiterSet::worker_loop() {
  for (;;) {
    WorkItem item;
    {
      std::unique_lock<std::mutex> lock(mutex_);
      work_cv_.wait(lock, [this]() { return !queue_.empty() || shutdown_; });
      if (queue_.empty()) {
        return;
      }
      item = std::move(queue_.front());
      queue_.pop_front();
    }
    bool failed = true;
    try {
      item.task(item.cancelled);
      failed = false;
    } catch (...) {
    }
    if (failed) {
      ExceptionHandler handler;
      {
        std::lock_guard<std::mutex> lock(mutex_);
        handler = exception_handler_;
      }
      if (!handler) {
        handler = item.on_exception;
      }
      if (handler) {
        handler();
      }
    }
    {
      std::lock_guard<std::mutex> lock(mutex_);
      active_.erase(item.id);
    }
  }
}

inline void IpcWaiterSet::set_exception_handler(ExceptionHandler handler) {
  std::lock_guard<std::mutex> lock(mutex_);
  exception_handler_ = std::move(handler);
}

inline void IpcWaiterSet::open() {
  std::unique_lock<std::mutex> lock(mutex_);
  if (!active_.empty() || !queue_.empty()) {
    throw std::logic_error("cannot reopen IPC waiter set with active waiters");
  }
  accepting_ = true;
  shutdown_ = false;
  start_workers_locked(lock);
}

inline bool IpcWaiterSet::spawn(Task task, ExceptionHandler on_exception) {
  if (!task) {
    throw std::invalid_argument("IPC waiter task must not be empty");
  }
  bool queued = false;
  {
    std::unique_lock<std::mutex> lock(mutex_);
    if (!accepting_) {
      return false;
    }
    start_workers_locked(lock);
    const std::uint64_t id = next_id_++;
    CancellationToken cancelled = std::make_shared<std::atomic<bool>>(false);
    active_.emplace(id, cancelled);
    queue_.push_back(WorkItem{id, std::move(task), std::move(on_exception),
                             std::move(cancelled)});
    queued = true;
  }
  if (queued) {
    work_cv_.notify_one();
  }
  return queued;
}

inline void IpcWaiterSet::cancel() {
  std::lock_guard<std::mutex> lock(mutex_);
  accepting_ = false;
  for (auto &entry : active_) {
    entry.second->store(true, std::memory_order_release);
  }
}

inline void IpcWaiterSet::join() {
  std::vector<std::thread> workers;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    accepting_ = false;
    shutdown_ = true;
    workers.swap(workers_);
  }
  work_cv_.notify_all();
  for (std::thread &worker : workers) {
    if (worker.joinable()) {
      worker.join();
    }
  }
}

inline std::size_t IpcWaiterSet::size() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return active_.size();
}

} // namespace game_develop_autopilot

#endif
