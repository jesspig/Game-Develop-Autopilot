#pragma once

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

namespace gda {
namespace control {

struct LedgerOwner {
  std::uint64_t connection_id = 0;
  std::string instance_id;
  std::int64_t generation = 0;

  bool operator<(const LedgerOwner &other) const {
    if (connection_id != other.connection_id) {
      return connection_id < other.connection_id;
    }
    if (instance_id != other.instance_id) {
      return instance_id < other.instance_id;
    }
    return generation < other.generation;
  }
};

struct LedgerSubscription {
  std::string id;
  LedgerOwner owner;
  std::string instance_id;
  std::string event_type;
  std::uint64_t cursor = 0;
  std::size_t delivered = 0;
  bool active = true;
};

class RequestLedger {
public:
  static constexpr std::size_t kRequestLimit = 4096;
  static constexpr std::size_t kSubscriptionLimit = 32;
  static constexpr std::int64_t kTtlMs = 300000;

  enum class Admission { accepted, duplicate, full };

  Admission reserve(const LedgerOwner &owner, const std::string &request_id,
                    std::int64_t now_ms) {
    if (request_id.empty()) {
      return Admission::full;
    }
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    sweep_expired(now_ms);
    const auto found = partitions_.find(owner);
    if (found != partitions_.end()) {
      Partition &partition = found->second;
      if (partition.inflight.count(request_id) ||
          partition.idempotent.count(request_id)) {
        return Admission::duplicate;
      }
      if (partition.inflight.size() >= kRequestLimit) {
        return Admission::full;
      }
      partition.inflight.emplace(request_id, now_ms);
      return Admission::accepted;
    }
    Partition created;
    created.inflight.emplace(request_id, now_ms);
    partitions_.emplace(owner, std::move(created));
    return Admission::accepted;
  }

  bool register_inflight(const LedgerOwner &owner,
                         const std::string &request_id,
                         std::int64_t now_ms) {
    return reserve(owner, request_id, now_ms) == Admission::accepted;
  }

  bool complete(const LedgerOwner &owner, const std::string &request_id,
                std::int64_t now_ms, bool written = true) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    const auto found = partitions_.find(owner);
    if (found == partitions_.end() || !found->second.inflight.erase(request_id)) {
      return false;
    }
    Partition &partition = found->second;
    if (written) {
      store_idempotent(partition, request_id, now_ms);
    } else if (partition.empty()) {
      partitions_.erase(found);
    }
    return true;
  }

  void mark_written(const LedgerOwner &owner, const std::string &request_id,
                    std::int64_t now_ms) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (request_id.empty()) {
      return;
    }
    Partition &partition = partitions_[owner];
    partition.inflight.erase(request_id);
    store_idempotent(partition, request_id, now_ms);
  }

  bool was_written(const LedgerOwner &owner, const std::string &request_id,
                   std::int64_t now_ms) const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    const std::map<LedgerOwner, Partition>::const_iterator found =
        partitions_.find(owner);
    if (found == partitions_.end()) {
      return false;
    }
    const auto record = found->second.idempotent.find(request_id);
    return record != found->second.idempotent.end() &&
           now_ms - record->second->second.now_ms < kTtlMs;
  }

  bool was_written_any(const std::string &request_id,
                       std::int64_t now_ms) const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    for (std::map<LedgerOwner, Partition>::const_iterator it =
             partitions_.begin();
         it != partitions_.end(); ++it) {
      if (was_written(it->first, request_id, now_ms)) {
        return true;
      }
    }
    return false;
  }

  std::int64_t record_error(const LedgerOwner &owner,
                            const std::string &request_id, std::int64_t now_ms = 0) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    auto &partition = partitions_[owner];
    partition.prune_errors(now_ms);
    auto &errors = partition.errors;
    auto found = errors.find(request_id);
    if (found != errors.end()) {
      partition.order.erase(found->second.position);
    } else if (errors.size() >= kRequestLimit) {
      partition.drop_oldest_error();
    }
    auto &entry = errors[request_id];
    entry.position = partition.order.emplace(now_ms, request_id);
    return ++entry.count;
  }

  std::int64_t consume_new_errors(const LedgerOwner &owner,
                                  const std::string &request_id, std::int64_t now_ms = 0) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    const auto found = partitions_.find(owner);
    if (found == partitions_.end()) {
      return 0;
    }
    Partition &partition = found->second;
    partition.prune_errors(now_ms);
    auto take = [&](const std::string &id) -> std::int64_t {
      const auto entry = partition.errors.find(id);
      if (entry == partition.errors.end()) {
        return 0;
      }
      const auto count = entry->second.count;
      partition.order.erase(entry->second.position);
      partition.errors.erase(entry);
      return count;
    };
    std::int64_t total = take("");
    if (!request_id.empty()) {
      total += take(request_id);
    }
    if (partition.empty()) {
      partitions_.erase(found);
    }
    return total;
  }

  void clear_errors(const LedgerOwner &owner) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    const std::map<LedgerOwner, Partition>::iterator found =
        partitions_.find(owner);
    if (found != partitions_.end()) {
      found->second.errors.clear();
      found->second.order.clear();
      if (found->second.empty()) {
        partitions_.erase(found);
      }
    }
  }

  bool subscribe(const LedgerOwner &owner,
                 const LedgerSubscription &subscription) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (subscription.id.empty()) {
      return false;
    }
    Partition &partition = partitions_[owner];
    if (partition.subscriptions.size() >= kSubscriptionLimit) {
      return false;
    }
    partition.subscriptions[subscription.id] = subscription;
    return true;
  }

  bool unsubscribe(const std::string &id) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    for (std::map<LedgerOwner, Partition>::iterator it = partitions_.begin();
         it != partitions_.end(); ++it) {
      const std::map<std::string, LedgerSubscription>::iterator found =
          it->second.subscriptions.find(id);
      if (found != it->second.subscriptions.end()) {
        it->second.subscriptions.erase(found);
        return true;
      }
    }
    return false;
  }

  template <typename Fn>
  bool with_subscription(const std::string &id, Fn &&fn) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    for (std::map<LedgerOwner, Partition>::iterator it = partitions_.begin();
         it != partitions_.end(); ++it) {
      const std::map<std::string, LedgerSubscription>::iterator found =
          it->second.subscriptions.find(id);
      if (found != it->second.subscriptions.end()) {
        fn(found->second);
        return true;
      }
    }
    return false;
  }

  template <typename Fn>
  bool with_subscription(const std::string &id, Fn &&fn) const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    for (std::map<LedgerOwner, Partition>::const_iterator it =
             partitions_.begin();
         it != partitions_.end(); ++it) {
      const std::map<std::string, LedgerSubscription>::const_iterator found =
          it->second.subscriptions.find(id);
      if (found != it->second.subscriptions.end()) {
        fn(found->second);
        return true;
      }
    }
    return false;
  }

  std::optional<LedgerSubscription> subscription(
      const std::string &id) const {
    std::optional<LedgerSubscription> result;
    with_subscription(id, [&](const LedgerSubscription &found) {
      result = found;
    });
    return result;
  }

  std::size_t inflight_count(const LedgerOwner &owner) const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    const std::map<LedgerOwner, Partition>::const_iterator found =
        partitions_.find(owner);
    return found == partitions_.end() ? 0 : found->second.inflight.size();
  }

  std::size_t subscription_count(const LedgerOwner &owner) const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    const std::map<LedgerOwner, Partition>::const_iterator found =
        partitions_.find(owner);
    return found == partitions_.end() ? 0 : found->second.subscriptions.size();
  }

  std::size_t written_count_any() const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    std::size_t total = 0;
    for (std::map<LedgerOwner, Partition>::const_iterator it =
             partitions_.begin();
         it != partitions_.end(); ++it) {
      total += it->second.idempotent.size();
    }
    return total;
  }

  std::size_t subscription_count_any() const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    std::size_t total = 0;
    for (std::map<LedgerOwner, Partition>::const_iterator it =
             partitions_.begin();
         it != partitions_.end(); ++it) {
      total += it->second.subscriptions.size();
    }
    return total;
  }

  std::size_t partition_count() const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    return partitions_.size();
  }

  std::size_t close_connection(std::uint64_t connection_id) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    std::size_t removed = 0;
    for (std::map<LedgerOwner, Partition>::iterator it = partitions_.begin();
         it != partitions_.end();) {
      if (it->first.connection_id != connection_id) {
        ++it;
        continue;
      }
      removed += it->second.subscriptions.size();
      it = partitions_.erase(it);
    }
    return removed;
  }

  void clear() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    partitions_.clear();
  }

private:
  struct Partition {
    std::map<std::string, std::int64_t> inflight;
    using TimeIndex = std::multimap<std::int64_t, std::string>;
    struct WriteEntry {
      std::int64_t now_ms = 0;
      std::string request_id;
    };
    using WriteIndex = std::map<std::uint64_t, WriteEntry>;
    WriteIndex writes;
    std::map<std::string, WriteIndex::iterator> idempotent;
    std::uint64_t next_write_seq = 1;

    void drop_oldest_write() {
      idempotent.erase(writes.begin()->second.request_id);
      writes.erase(writes.begin());
    }

    struct ErrorEntry {
      std::int64_t count = 0;
      TimeIndex::iterator position;
    };
    TimeIndex order;
    std::map<std::string, ErrorEntry> errors;

    void drop_oldest_error() {
      errors.erase(order.begin()->second);
      order.erase(order.begin());
    }

    void prune_errors(std::int64_t now_ms) {
      while (!order.empty() && now_ms - order.begin()->first >= kTtlMs) {
        drop_oldest_error();
      }
    }

    std::map<std::string, LedgerSubscription> subscriptions;

    bool empty() const {
      return inflight.empty() && idempotent.empty() && errors.empty() &&
             subscriptions.empty();
    }
  };

  static void store_idempotent(Partition &partition,
                               const std::string &request_id,
                               std::int64_t now_ms) {
    const auto existing = partition.idempotent.find(request_id);
    if (existing != partition.idempotent.end()) {
      partition.writes.erase(existing->second);
      partition.idempotent.erase(existing);
    }
    const std::uint64_t seq = partition.next_write_seq++;
    const auto inserted = partition.writes.emplace(
        seq, Partition::WriteEntry{now_ms, request_id}).first;
    partition.idempotent[request_id] = inserted;
    if (partition.idempotent.size() > kRequestLimit) {
      partition.drop_oldest_write();
    }
  }

  static void prune(Partition &partition, std::int64_t now_ms) {
    partition.prune_errors(now_ms);
    for (std::map<std::string, std::int64_t>::iterator it =
             partition.inflight.begin();
         it != partition.inflight.end();) {
      if (now_ms - it->second >= kTtlMs) {
        it = partition.inflight.erase(it);
      } else {
        ++it;
      }
    }
    for (auto it = partition.writes.begin(); it != partition.writes.end();) {
      if (now_ms - it->second.now_ms >= kTtlMs) {
        partition.idempotent.erase(it->second.request_id);
        it = partition.writes.erase(it);
      } else {
        ++it;
      }
    }
  }

  void sweep_expired(std::int64_t now_ms) {
    for (std::map<LedgerOwner, Partition>::iterator it = partitions_.begin();
         it != partitions_.end();) {
      prune(it->second, now_ms);
      it = it->second.empty() ? partitions_.erase(it) : std::next(it);
    }
  }

  mutable std::recursive_mutex mutex_;
  std::map<LedgerOwner, Partition> partitions_;
};

} // namespace control
} // namespace gda
