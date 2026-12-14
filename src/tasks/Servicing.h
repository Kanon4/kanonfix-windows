#pragma once
#include "core/Task.h"
#include <optional>
#include "platform/EventLog.h"

namespace kf::servicing {
enum class State { Idle, Restart, Installer, Worker, Recent, Unknown };
State Inspect();
struct UpdateIssue {
    EventEntry event;
    DWORD code;
    unsigned attempts;
};
std::vector<UpdateIssue> Unresolved(const std::vector<EventEntry>& newestFirst);
std::vector<UpdateIssue> RecentIssues();
std::optional<TaskOutcome> Guard(TaskContext& context, State state);
Guide Error(DWORD code);
DWORD Code(std::wstring_view value, std::wstring_view message);
}
