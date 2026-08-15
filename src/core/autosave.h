#pragma once

#include <condition_variable>
#include <chrono>
#include <functional>
#include <mutex>
#include <stop_token>
#include <thread>

namespace autoclicker::v2 {

class AutosaveService {
public:
    AutosaveService() = default;
    ~AutosaveService();

    void request(std::function<void()> save, std::chrono::milliseconds debounce);
    void cancel();

private:
    void loop(std::stop_token token);

    std::mutex mutex_;
    std::condition_variable_any condition_;
    std::function<void()> save_;
    std::chrono::steady_clock::time_point deadline_{};
    bool pending_{false};
    std::jthread worker_;
};

} // namespace autoclicker::v2
