#include "core/Task.h"

#include <utility>

namespace kf {

TaskOutcome TaskOutcome::Ok(std::string summary, bool restartRequired)
{
    return {TaskStatus::Ok, std::move(summary), restartRequired};
}

TaskOutcome TaskOutcome::Warning(std::string summary, bool restartRequired)
{
    return {TaskStatus::Warning, std::move(summary), restartRequired};
}

TaskOutcome TaskOutcome::Failed(std::string summary)
{
    return {TaskStatus::Failed, std::move(summary)};
}

TaskOutcome TaskOutcome::Skipped(std::string summary)
{
    return {TaskStatus::Skipped, std::move(summary)};
}

TaskOutcome TaskOutcome::WithRepair() &&
{
    repairNeeded = true;
    return std::move(*this);
}

TaskOutcome TaskOutcome::Cancelled()
{
    return {TaskStatus::Cancelled, "CANCELLED"};
}

std::string_view StatusName(TaskStatus status) noexcept
{
    switch (status) {
    case TaskStatus::Idle:
        return "IDLE";
    case TaskStatus::Pending:
        return "PENDING";
    case TaskStatus::Running:
        return "RUNNING";
    case TaskStatus::Ok:
        return "OK";
    case TaskStatus::Warning:
        return "WARNING";
    case TaskStatus::Failed:
        return "FAILED";
    case TaskStatus::Skipped:
        return "SKIPPED";
    case TaskStatus::Cancelled:
        return "CANCELLED";
    }
    return "UNKNOWN";
}

}
