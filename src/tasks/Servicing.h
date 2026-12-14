#pragma once
#include "core/Task.h"
#include <optional>

namespace kf::servicing {
enum class State { Idle, Restart, Installer, Worker, Recent, Unknown };
State Inspect();
std::optional<TaskOutcome> Guard(TaskContext& context, State state);
Guide Error(DWORD code);
DWORD Code(std::wstring_view value, std::wstring_view message);
}
