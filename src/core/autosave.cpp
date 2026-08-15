#include "core/autosave.h"

#include <chrono>
#include <utility>

namespace autoclicker::v2 {

AutosaveService::~AutosaveService() {
    cancel();
    if (worker_.joinable()) {
        worker_.request_stop();
        condition_.notify_all();
        worker_.join();
    }
}

void AutosaveService::request(std::function<void()> save, std::chrono::milliseconds debounce) {
    {
        std::lock_guard lock(mutex_);
        save_ = std::move(save);
        deadline_ = std::chrono::steady_clock::now() + debounce;
        pending_ = true;
    }
    if (!worker_.joinable()) worker_ = std::jthread([this](std::stop_token token) { loop(token); });
    condition_.notify_all();
}

void AutosaveService::cancel() {
    std::lock_guard lock(mutex_);
    pending_ = false;
    save_ = {};
    condition_.notify_all();
}

void AutosaveService::loop(std::stop_token token) {
    while (!token.stop_requested()) {
        std::function<void()> save;
        {
            std::unique_lock lock(mutex_);
            condition_.wait(lock, token, [this] { return pending_; });
            if (token.stop_requested()) return;
            (void)condition_.wait_until(lock, token, deadline_, [this] {
                return !pending_;
            });
            if (!pending_ || std::chrono::steady_clock::now() < deadline_) continue;
            save = std::move(save_);
            pending_ = false;
        }
        if (save) save();
    }
}

} // namespace autoclicker::v2
