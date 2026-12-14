#pragma once

#include "core/Task.h"
#include "platform/Handle.h"

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <filesystem>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace kf {

class Connectivity;
class RunLog;

struct RunSnapshot {
    bool running = false;
    bool finished = false;
    std::size_t position = 0;
    std::size_t total = 0;
    std::optional<std::size_t> current;
    int percent = 0;
    bool cleanup = false;
    bool mediaRepair = false;
    bool stopping = false;
    ULONGLONG startedAt = 0, taskAt = 0, progressAt = 0;
    ULONGLONG Elapsed(ULONGLONG now) const { return running ? now - startedAt : elapsedMs; }
    bool Quiet(ULONGLONG now) const { return running && cleanup && now - progressAt >= 300000; }
    std::string detail;
    std::string advice;
    std::vector<std::string> findings;
    std::vector<Guide> guides;
    std::vector<std::uint64_t> durationMs;
    std::uint64_t elapsedMs = 0;
    std::vector<TaskStatus> statuses;
    std::vector<std::string> summaries;
    std::vector<bool> addedByRepair;
    std::size_t warnings = 0;
    std::size_t failures = 0;
    std::size_t skipped = 0;
    std::size_t repairsAdded = 0;
    bool restartRequired = false;
    bool reportsReady = false;
};

class TaskRunner {
public:
    TaskRunner(std::span<const TaskDefinition> catalog, Connectivity& connectivity);
    ~TaskRunner();
    TaskRunner(const TaskRunner&) = delete;
    TaskRunner& operator=(const TaskRunner&) = delete;

    bool Start(std::vector<std::size_t> selection);
    void Cancel() noexcept;
    std::optional<TaskPrompt> TakePrompt();
    void Answer(int choice);

    void SetAutoRepair(bool enabled) noexcept {
        const std::scoped_lock lock(mutex_);
        if (!state_.running) autoRepair_ = enabled;
    }
    [[nodiscard]] bool AutoRepair() const noexcept { return autoRepair_; }

    [[nodiscard]] RunSnapshot Snapshot() const;
    void Refresh(RunSnapshot& target, std::uint64_t& revision) const;
    [[nodiscard]] std::filesystem::path LastLogPath() const;

private:
    class Context;

    void Execute(std::vector<std::size_t> selection);
    std::vector<std::size_t> QueueRepairs(const TaskDefinition& task, std::size_t index, RunLog& log);
    [[nodiscard]] std::optional<std::size_t> FindTask(std::string_view label) const noexcept;
    TaskOutcome RunTask(const TaskDefinition& task, Context& context);
    void BeginTask(std::size_t step, std::size_t index);
    void FinishTask(std::size_t index, const TaskOutcome& outcome);
    [[nodiscard]] bool IsCancelRequested() const noexcept;

    std::span<const TaskDefinition> catalog_;
    Connectivity& connectivity_;
    UniqueHandle cancelEvent_;
    std::atomic<bool> autoRepair_{true};

    mutable std::mutex mutex_;
    RunSnapshot state_;
    std::uint64_t revision_ = 1;
    std::filesystem::path logPath_;

    std::condition_variable answered_;
    std::optional<TaskPrompt> prompt_;
    std::optional<int> answer_;
    std::jthread worker_;
};

}
