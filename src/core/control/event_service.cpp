#include "core/control/event_service.hpp"

#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "core/protocol/gcp_envelope.hpp"

namespace gda {
namespace control {

EventService::EventService(std::size_t soft_limit, std::size_t hard_limit)
    : soft_limit_(soft_limit), hard_limit_(hard_limit) {}

void EventService::set_limits(std::size_t soft_limit, std::size_t hard_limit) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  soft_limit_ = soft_limit;
  hard_limit_ = hard_limit;
}

void EventService::set_ledger(RequestLedger *ledger) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  ledger_ = ledger;
}

RequestLedger &EventService::ledger() {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  return ledger_ == nullptr ? owned_ledger_ : *ledger_;
}

const RequestLedger &EventService::ledger() const {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  return ledger_ == nullptr ? owned_ledger_ : *ledger_;
}

bool EventService::matches(const Subscription &subscription,
                           const EventRecord &event) const {
  if (!subscription.active ||
      subscription.instance_id != event.instance_id) {
    return false;
  }
  return subscription.event_type.empty() ||
         subscription.event_type == "all" ||
         subscription.event_type == event.event_type;
}

std::optional<std::uint64_t> EventService::subscription_connection(
    const std::string &id) const {
  const std::optional<Subscription> found = ledger().subscription(id);
  if (!found.has_value() || !found->active) return std::nullopt;
  return found->owner.connection_id;
}

std::size_t EventService::pending_count(
    const Subscription &subscription) const {
  std::size_t count = 0;
  for (const EventRecord &event : events_) {
    if (event.seq > subscription.cursor && matches(subscription, event)) {
      ++count;
    }
  }
  return count;
}

EventRecord EventService::publish(
    const std::string &instance_id, const std::string &event_type,
    const std::string &payload, const std::string &traceparent,
    const std::optional<std::string> &task_id,
    const std::optional<std::string> &request_id) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  EventRecord event;
  event.seq = next_seq_++;
  event.instance_id = instance_id;
  event.event_type = event_type;
  event.payload = payload;
  event.traceparent = traceparent;
  event.task_id = task_id;
  event.request_id = request_id;
  events_.push_back(event);
  if (events_.size() > kRingCapacity) {
    const EventRecord evicted = events_.front();
    events_.pop_front();
    const std::uint64_t raised = evicted.seq + 1;
    const std::map<std::string, std::uint64_t>::iterator floor =
        floors_.find(evicted.instance_id);
    if (floor == floors_.end() || floor->second < raised) {
      floors_[evicted.instance_id] = raised;
    }
  }
  const std::map<std::string, std::uint64_t>::iterator found =
      highest_.find(instance_id);
  if (found == highest_.end() || found->second < event.seq) {
    highest_[instance_id] = event.seq;
  }
  return event;
}

std::string EventService::subscribe(const std::string &instance_id,
                                    const std::string &event_type,
                                    std::uint64_t cursor,
                                    const LedgerOwner &owner) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  if (!cursor_valid(instance_id, cursor)) {
    return std::string();
  }
  const std::string id = "sub-" + std::to_string(subscription_counter_ + 1);
  LedgerSubscription subscription;
  subscription.id = id;
  subscription.owner = owner;
  subscription.instance_id = instance_id;
  subscription.event_type = event_type;
  subscription.cursor = cursor;
  if (!ledger().subscribe(owner, subscription)) {
    return std::string();
  }
  ++subscription_counter_;
  return id;
}

bool EventService::unsubscribe(const std::string &id) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  return ledger().unsubscribe(id);
}

std::vector<EventRecord> EventService::poll(const std::string &id,
                                            std::size_t limit,
                                            gcp::Backpressure *pressure) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  std::vector<EventRecord> out;
  const bool found = ledger().with_subscription(id, [&](LedgerSubscription &subscription) {
    std::uint64_t examined = subscription.cursor;
    for (const EventRecord &event : events_) {
      if (limit > 0 && out.size() >= limit) {
        break;
      }
      if (event.seq > subscription.cursor) {
        examined = event.seq;
        if (matches(subscription, event)) {
          out.push_back(event);
        }
      }
    }
    subscription.cursor = examined;
    if (!out.empty()) {
      subscription.delivered += out.size();
    }
    if (pressure != nullptr) {
      *pressure = gcp::classify_backpressure(pending_count(subscription),
                                            soft_limit_, hard_limit_);
    }
  });
  if (!found && pressure != nullptr) {
    *pressure = gcp::Backpressure::none;
  }
  return out;
}

bool EventService::cursor_valid(const std::string &instance_id,
                                std::uint64_t cursor) const {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  if (instance_id.empty() || cursor > highest_seq(instance_id)) {
    return false;
  }
  const std::map<std::string, std::uint64_t>::const_iterator floor =
      floors_.find(instance_id);
  return floor == floors_.end() || cursor >= floor->second;
}

gcp::Backpressure EventService::backpressure(const std::string &id) const {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  gcp::Backpressure level = gcp::Backpressure::none;
  ledger().with_subscription(id, [&](const LedgerSubscription &subscription) {
    level = gcp::classify_backpressure(pending_count(subscription), soft_limit_,
                                       hard_limit_);
  });
  return level;
}

std::size_t EventService::pending_for(const std::string &id) const {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  std::size_t pending = 0;
  ledger().with_subscription(id, [&](const LedgerSubscription &subscription) {
    pending = pending_count(subscription);
  });
  return pending;
}

std::uint64_t EventService::next_seq() const {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  return next_seq_;
}

std::uint64_t EventService::highest_seq(const std::string &instance_id) const {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  const std::map<std::string, std::uint64_t>::const_iterator found =
      highest_.find(instance_id);
  return found == highest_.end() ? 0 : found->second;
}

void EventService::set_floor(const std::string &instance_id,
                             std::uint64_t floor) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  const std::map<std::string, std::uint64_t>::iterator found =
      floors_.find(instance_id);
  if (found == floors_.end() || found->second < floor) {
    floors_[instance_id] = floor;
  }
}

std::uint64_t EventService::floor_for(
    const std::string &instance_id) const {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  const std::map<std::string, std::uint64_t>::const_iterator found =
      floors_.find(instance_id);
  return found == floors_.end() ? 0 : found->second;
}

std::vector<EventRecord> EventService::since(const std::string &instance_id,
                                             std::uint64_t cursor,
                                             std::size_t limit) const {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  std::vector<EventRecord> out;
  if (!cursor_valid(instance_id, cursor)) {
    return out;
  }
  for (const EventRecord &event : events_) {
    if (limit > 0 && out.size() >= limit) {
      break;
    }
    if (event.instance_id == instance_id && event.seq > cursor) {
      out.push_back(event);
    }
  }
  return out;
}

std::size_t EventService::size() const {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  return events_.size();
}

void EventService::clear() {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  events_.clear();
  ledger().clear();
  highest_.clear();
  floors_.clear();
  next_seq_ = 1;
}

} // namespace control
} // namespace gda
