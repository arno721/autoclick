#include "core/trigger_bus.h"

#include <algorithm>
#include <sstream>
#include <utility>
#include <vector>

namespace autoclicker::v2 {

Result<TriggerSubscriptionId> TriggerBus::subscribe(TriggerSpec spec, TriggerCallback callback) {
    if (spec.id.empty()) return Result<TriggerSubscriptionId>::failure("trigger id is required");
    if (!callback) return Result<TriggerSubscriptionId>::failure("trigger callback is required");
    const auto id = next_id_.fetch_add(1);
    std::lock_guard lock(mutex_);
    subscriptions_.emplace(id, Subscription{id, std::move(spec), std::move(callback)});
    return Result<TriggerSubscriptionId>::success(id);
}

void TriggerBus::unsubscribe(TriggerSubscriptionId id) {
    std::lock_guard lock(mutex_);
    subscriptions_.erase(id);
}

std::size_t TriggerBus::publish(TriggerEvent event) {
    if (event.timestamp_ms == 0) event.timestamp_ms = now_ms();
    std::vector<std::pair<TriggerSpec, TriggerCallback>> callbacks;
    {
        std::lock_guard lock(mutex_);
        for (auto& [id, subscription] : subscriptions_) {
            if (!subscription.spec.enabled || !matches(subscription, event)) continue;
            if (!debounce_and_cooldown(subscription, event.timestamp_ms)) continue;
            callbacks.emplace_back(subscription.spec, subscription.callback);
        }
    }
    for (const auto& [spec, callback] : callbacks) callback(spec, event);
    return callbacks.size();
}

void TriggerBus::clear() {
    std::lock_guard lock(mutex_);
    subscriptions_.clear();
}

std::uint64_t TriggerBus::now_ms() {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count());
}

bool TriggerBus::matches(Subscription& subscription, const TriggerEvent& event) {
    if (subscription.spec.type != event.type) return false;
    const auto& filter = subscription.spec.filter;
    if (!filter.value.empty() && filter.value != event.key && filter.value != event.value) return false;
    if (!filter.secondary_value.empty() && filter.secondary_value != event.value) return false;
    if (filter.width > 0 && (event.value.empty() || event.value != "inside")) return false;
    if (subscription.spec.type == TriggerType::Hotkey && !subscription.spec.sequence.empty()) {
        const auto token = event.key.empty() ? event.value : event.key;
        if (std::find(subscription.spec.sequence.begin(), subscription.spec.sequence.end(), token) ==
            subscription.spec.sequence.end()) return false;
        subscription.sequence_buffer += token + '\x1f';
        std::string expected;
        for (const auto& item : subscription.spec.sequence) expected += item + '\x1f';
        while (subscription.sequence_buffer.size() > expected.size()) {
            const auto separator = subscription.sequence_buffer.find('\x1f');
            if (separator == std::string::npos) break;
            subscription.sequence_buffer.erase(0, separator + 1);
        }
        if (subscription.sequence_buffer != expected) return false;
        subscription.sequence_buffer.clear();
    }
    return true;
}

bool TriggerBus::debounce_and_cooldown(Subscription& subscription, std::uint64_t timestamp) {
    if (subscription.last_event_ms != 0 &&
        timestamp < subscription.last_event_ms + subscription.spec.debounce_ms) {
        return false;
    }
    if (subscription.last_dispatch_ms != 0 &&
        timestamp < subscription.last_dispatch_ms + subscription.spec.cooldown_ms) {
        return false;
    }
    subscription.last_event_ms = timestamp;
    subscription.last_dispatch_ms = timestamp;
    return true;
}

} // namespace autoclicker::v2
