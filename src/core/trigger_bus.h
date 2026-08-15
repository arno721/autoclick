#pragma once

#include "core/result.h"
#include "core/v2_model.h"

#include <atomic>
#include <chrono>
#include <functional>
#include <map>
#include <mutex>
#include <string>

namespace autoclicker::v2 {

using TriggerSubscriptionId = std::uint64_t;
using TriggerCallback = std::function<void(const TriggerSpec&, const TriggerEvent&)>;

class TriggerBus {
public:
    Result<TriggerSubscriptionId> subscribe(TriggerSpec spec, TriggerCallback callback);
    void unsubscribe(TriggerSubscriptionId id);
    std::size_t publish(TriggerEvent event);
    void clear();

private:
    struct Subscription {
        TriggerSubscriptionId id{0};
        TriggerSpec spec;
        TriggerCallback callback;
        std::uint64_t last_event_ms{0};
        std::uint64_t last_dispatch_ms{0};
        std::string sequence_buffer;
    };

    static std::uint64_t now_ms();
    static bool matches(Subscription& subscription, const TriggerEvent& event);
    static bool debounce_and_cooldown(Subscription& subscription, std::uint64_t timestamp);

    mutable std::mutex mutex_;
    std::map<TriggerSubscriptionId, Subscription> subscriptions_;
    std::atomic<TriggerSubscriptionId> next_id_{1};
};

} // namespace autoclicker::v2
