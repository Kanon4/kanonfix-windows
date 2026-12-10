#pragma once

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>

namespace kf {

class Connectivity {
public:
    Connectivity();
    ~Connectivity();
    Connectivity(const Connectivity&) = delete;
    Connectivity& operator=(const Connectivity&) = delete;

    [[nodiscard]] bool IsOnline() const noexcept { return state_->online.load(); }
    bool VerifyNow();

private:
    struct State {
        std::atomic<bool> online{false};
        bool stopping = false;
        std::mutex mutex;
        std::condition_variable wake;
    };

    static void Monitor(std::shared_ptr<State> state);

    std::shared_ptr<State> state_ = std::make_shared<State>();
};

}
