#pragma once

#include "platform/Handle.h"

namespace kf {

// The signed-in user's own unelevated token, taken from a process of theirs in this session.
[[nodiscard]] UniqueHandle UnelevatedUserToken();

// Runs the current thread with the signed-in user's own rights until destroyed. Work on folders the
// user controls goes through this, so redirecting those folders never gains administrator rights.
class UserImpersonation {
public:
    UserImpersonation();
    ~UserImpersonation();
    UserImpersonation(const UserImpersonation&) = delete;
    UserImpersonation& operator=(const UserImpersonation&) = delete;

    [[nodiscard]] bool IsActive() const noexcept { return active_; }

private:
    bool active_ = false;
};

}
