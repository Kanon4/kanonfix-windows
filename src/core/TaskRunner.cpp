#include "core/TaskRunner.h"
#include "tasks/Guidance.h"

#include "core/Connectivity.h"
#include "app/Version.h"
#include "core/RunLog.h"
#include "platform/Com.h"
#include "platform/Text.h"
#include "platform/Paths.h"

#include <algorithm>
#include <cctype>
#include <exception>
#include <format>
#include <set>
#include <future>
#include <map>

namespace kf {

namespace {

constexpr std::string_view kSafetyTask = "RESTORE";

}

class TaskRunner::Context final : public TaskContext {
public:
    Context(TaskRunner& runner, RunLog& log, std::string_view label, bool background = false)
        : background_(background), runner_(runner), log_(log), label_(text::Widen(label))
    {
    }

    void SetProgress(int percent) override
    {
        if (background_) return;
        const std::scoped_lock lock(runner_.mutex_);
        ++runner_.revision_;
        auto& state = runner_.state_;
        const int next = std::clamp(percent, 0, 100);
        if (next != state.percent) state.progressAt = GetTickCount64();
        state.percent = next;
    }

    void SetDetail(std::string_view detail) override
    {
        std::string upper(detail);
        std::ranges::transform(upper, upper.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
        if (background_) return;
        const std::scoped_lock lock(runner_.mutex_);
        ++runner_.revision_;
        runner_.state_.detail = std::move(upper);
    }

    bool explained = false;
    void Explain(Guide guide) override
    {
        explained = true;
        Log(text::Widen(guide.title + " " + guide.detail + " " + guide.english) + L" / " + guide.arabic);
        const std::scoped_lock lock(runner_.mutex_);
        for (const auto& existing : runner_.state_.guides)
            if (existing.title == guide.title && existing.detail == guide.detail && existing.english == guide.english &&
                existing.arabic == guide.arabic) return;
        runner_.state_.guides.push_back(std::move(guide));
        ++runner_.revision_;
    }

    void Finding(std::wstring_view message) override
    {
        Log(message);
        auto line = text::Narrow(message.substr(0, 512));
        for (char& c : line) {
            const auto value = static_cast<unsigned char>(c);
            if (value < 32) c = ' ';
        }
        const std::scoped_lock lock(runner_.mutex_);
        if (runner_.state_.findings.size() >= 256) return;
        runner_.state_.findings.push_back(std::move(line));
        ++runner_.revision_;
    }

    DiskTargets repairVolumes;
    DiskTargets RepairVolumes() const override { return repairVolumes; }

    bool Automatic() const override
    {
        const std::scoped_lock lock(runner_.mutex_);
        return !background_ && runner_.state_.current && runner_.state_.addedByRepair[*runner_.state_.current];
    }

    int Ask(PromptKind kind, std::wstring text) override
    {
        std::unique_lock lock(runner_.mutex_);
        if (background_ || IsCancelled()) return IDCANCEL;
        runner_.answer_.reset();
        runner_.prompt_.emplace(TaskPrompt{kind, std::move(text)});
        runner_.answered_.wait(lock, [&] { return runner_.answer_.has_value() || IsCancelled(); });
        runner_.prompt_.reset();
        return IsCancelled() ? IDCANCEL : *runner_.answer_;
    }

    bool FlushLog() override { return log_.Flush(); }
    void Log(std::wstring_view message) override { log_.Write(std::format(L"[{}] {}", label_, message)); }

    [[nodiscard]] bool IsCancelled() const override { return runner_.IsCancelRequested(); }
    [[nodiscard]] HANDLE CancelEvent() const override { return runner_.cancelEvent_.Get(); }
    [[nodiscard]] bool IsOnline() override { return runner_.connectivity_.VerifyNow(); }

private:
    bool background_;
    TaskRunner& runner_;
    RunLog& log_;
    std::wstring label_;
};

TaskRunner::TaskRunner(std::span<const TaskDefinition> catalog, Connectivity& connectivity)
    : catalog_(catalog), connectivity_(connectivity), cancelEvent_(CreateEventW(nullptr, TRUE, FALSE, nullptr))
{
    state_.statuses.assign(catalog_.size(), TaskStatus::Idle);
    state_.summaries.assign(catalog_.size(), {});
    state_.addedByRepair.assign(catalog_.size(), false);
}

TaskRunner::~TaskRunner()
{
    Cancel();
}

bool TaskRunner::Start(std::vector<std::size_t> selection)
{
    const std::scoped_lock lock(mutex_);
    if (state_.running || selection.empty()) {
        return false;
    }
    if (worker_.joinable()) {
        worker_.join();
    }

    std::ranges::sort(selection);
    selection.erase(std::unique(selection.begin(), selection.end()), selection.end());
    if (selection.back() >= catalog_.size() || !cancelEvent_) return false;
    ResetEvent(cancelEvent_.Get());

    ++revision_;
    state_ = RunSnapshot{};
    state_.running = true;
    state_.startedAt = GetTickCount64();
    state_.durationMs.resize(catalog_.size());
    state_.total = selection.size();
    state_.statuses.assign(catalog_.size(), TaskStatus::Idle);
    state_.summaries.assign(catalog_.size(), {});
    state_.addedByRepair.assign(catalog_.size(), false);
    for (const std::size_t index : selection) {
        state_.statuses[index] = TaskStatus::Pending;
    }

    worker_ = std::jthread([this, selection = std::move(selection)]() mutable {
        try {
            Execute(std::move(selection));
        } catch (...) {
            const std::scoped_lock guard(mutex_);
            ++revision_;
            ++state_.failures;
            state_.running = false;
            state_.finished = true;
            state_.current.reset();
            state_.advice = "RUN INTERRUPTED";
            for (auto& status : state_.statuses) {
                if (status == TaskStatus::Running || status == TaskStatus::Pending) status = TaskStatus::Failed;
            }
        }
    });
    return true;
}

void TaskRunner::Cancel() noexcept
{
    const std::scoped_lock lock(mutex_);
    SetEvent(cancelEvent_.Get());
    answered_.notify_all();
    state_.stopping = true;
    ++revision_;
}

std::optional<TaskPrompt> TaskRunner::TakePrompt()
{
    const std::scoped_lock lock(mutex_);
    if (state_.stopping || !prompt_) return {};
    auto pending = std::move(prompt_);
    prompt_.reset();
    return pending;
}

void TaskRunner::Answer(int choice)
{
    const std::scoped_lock lock(mutex_);
    answer_ = choice;
    answered_.notify_one();
}

RunSnapshot TaskRunner::Snapshot() const
{
    const std::scoped_lock lock(mutex_);
    return state_;
}

void TaskRunner::Refresh(RunSnapshot& target, std::uint64_t& revision) const
{
    const std::scoped_lock lock(mutex_);
    if (revision == revision_) return;
    target = state_;
    revision = revision_;
}

std::filesystem::path TaskRunner::LastLogPath() const
{
    const std::scoped_lock lock(mutex_);
    return logPath_;
}

void TaskRunner::Execute(std::vector<std::size_t> selection)
{
    const ComApartment apartment(COINIT_APARTMENTTHREADED);
    RunLog log;
    {
        const std::scoped_lock lock(mutex_);
        logPath_ = log.Path();
    }
    log.Write(L"KanonFix " KANONFIX_VERSION_TEXT);
    log.Write(std::format(L"Run started with {} task(s), auto-repair {}", selection.size(), autoRepair_ ? L"on" : L"off"));

    // Catalog order is execution order, and every repair sits after the scans that request it,
    // so repairs added mid-run still run in the right place.
    std::set<std::size_t> pending(selection.begin(), selection.end());

    const auto smart = FindTask("SMART");
    bool driveWarning = false;
    bool diskEvents = false;
    bool crashes = false, shutdowns = false;
    bool componentBlocked = false;
    bool rebootPending = false;
    // Only independent, read-only queries run alongside servicing. Join before any changes.
    using Timed = std::pair<TaskOutcome, ULONGLONG>;
    std::map<std::size_t, std::future<Timed>> queries;
    for (auto i : pending) {
        const auto& info = catalog_[i].info;
        if (info.page != TaskPage::Scan || (info.label != "EVENTS" && info.label != "BSOD" && info.label != "DRIVERS")) continue;
        queries.emplace(i, std::async(std::launch::async, [this, i, &log] {
            const ComApartment local(COINIT_MULTITHREADED);
            Context background(*this, log, catalog_[i].info.label, true);
            const auto begin = GetTickCount64();
            auto result = IsCancelRequested() ? TaskOutcome::Cancelled() : RunTask(catalog_[i], background);
            return Timed{std::move(result), GetTickCount64() - begin};
        }));
    }
    DiskTargets diskTargets;
    bool systemScanRequestedRepair = false;
    bool storageRisk = false;
    for (std::size_t step = 0; !pending.empty(); ++step) {
        const std::size_t index = smart && pending.contains(*smart) ? *smart : *pending.begin();
        pending.erase(index);
        const TaskDefinition& task = catalog_[index];
        if (IsCancelRequested()) {
            FinishTask(index, TaskOutcome::Cancelled());
            continue;
        }

        BeginTask(step, index);
        Context context(*this, log, task.info.label);
        bool automatic;
        {
            const std::scoped_lock lock(mutex_);
            automatic = state_.addedByRepair[index];
        }
        const auto label = task.info.label;
        if (label == "DISK FIX") {
            context.repairVolumes = diskTargets;
            if (!automatic || systemScanRequestedRepair)
                context.repairVolumes[paths::SystemDrive().at(0)] = L"";
        }
        TaskOutcome outcome;
        auto begin = GetTickCount64();
        ULONGLONG queryTime = 0;
        if (queries.contains(index)) {
            auto result = queries.at(index).get();
            outcome = std::move(result.first);
            queryTime = result.second;
        } else if (!IsCheck(task.info) && (log.Path().empty() || !log.Flush())) {
            outcome = TaskOutcome::Skipped("NO RUN LOG");
        } else if (storageRisk && label == "DISK FIX") {
            outcome = TaskOutcome::Skipped("BACK UP FIRST");
        } else {
            outcome = RunTask(task, context);
        }
        if (label == kSafetyTask && outcome.status != TaskStatus::Ok && outcome.status != TaskStatus::Cancelled) {
            context.Log(L"WARNING: restore point unavailable. Continuing without a new restore point.");
            outcome = TaskOutcome::Warning(outcome.summary, outcome.restartRequired);
        }
        if (label == "SMART") {
            storageRisk = outcome.summary == "BACKUP NOW";
            driveWarning = outcome.status != TaskStatus::Ok;
        }
        if (label == "EVENTS") diskEvents = outcome.status != TaskStatus::Ok;
        if (!context.explained && ((outcome.status == TaskStatus::Warning && label != "BSOD" && label != "SHUTDOWN") ||
            outcome.status == TaskStatus::Failed || (automatic && outcome.status == TaskStatus::Skipped)))
            context.Explain(guide::Other(label, outcome));
        if (label == "SHUTDOWN") shutdowns = outcome.status == TaskStatus::Warning;
        if (label == "BSOD") crashes = outcome.status == TaskStatus::Warning;
        if (label == "DISM CHK") componentBlocked = outcome.status == TaskStatus::Failed;
        if (label == "SFC CHK" || label == "REBOOT") rebootPending |= outcome.restartRequired;
        if ((label == "DISM FIX" || label == "SFC FIX") && outcome.status == TaskStatus::Ok &&
            !outcome.restartRequired && !IsCancelRequested()) {
            const auto check = FindTask(label == "DISM FIX" ? "DISM CHK" : "SFC CHK");
            if (check) {
                context.SetDetail("VERIFYING");
                auto verified = RunTask(catalog_[*check], context);
                context.Log(L"Verification: " + text::Widen(verified.summary));
                if (verified.status == TaskStatus::Ok) outcome.summary = "VERIFIED";
                else if (verified.status == TaskStatus::Cancelled) outcome = TaskOutcome::Cancelled();
                else outcome = TaskOutcome::Warning("CHECK AGAIN", verified.restartRequired);
            }
        }
        {
            const std::scoped_lock lock(mutex_);
            state_.durationMs[index] = queries.contains(index) ? queryTime : GetTickCount64() - begin;
        }
        log.Write(std::format(L"[{}] {} {}", text::Widen(task.info.label), text::Widen(StatusName(outcome.status)),
                              text::Widen(outcome.summary)));
        FinishTask(index, outcome);

        if (outcome.repairNeeded && autoRepair_) {
            if (label == "EVENTS") diskTargets = outcome.volumes;
            if (label == "DISK") systemScanRequestedRepair = true;
            for (const std::size_t repair : QueueRepairs(task, index, log)) {
                pending.insert(repair);
            }
        }
    }

    // Join read-only workers even after cancellation before publishing a completed snapshot.
    queries.clear();
    log.Write(L"Run finished");
    std::unique_lock lock(mutex_);
    ++revision_;
    state_.elapsedMs = GetTickCount64() - state_.startedAt;
    if (storageRisk) state_.advice = "BACK UP NOW - DISK FIX PAUSED";
    else if ((driveWarning || diskEvents) && crashes) state_.advice = "CHECK STORAGE BEFORE CRASH REPAIR";
    else if (driveWarning || diskEvents) state_.advice = "REVIEW DRIVE HEALTH AND LOG";
    else if (rebootPending || state_.restartRequired) state_.advice = "RESTART THEN SCAN AGAIN";
    else if (componentBlocked) state_.advice = "CHECK DISM LOG BEFORE REPAIRS";
    else if (crashes && shutdowns) state_.advice = "BSOD AND SHUTDOWNS - SEE GUIDE";
    else if (shutdowns) state_.advice = "UNEXPECTED SHUTDOWN - SEE GUIDE";
    else if (crashes) state_.advice = "STOP CODE - SEE GUIDE";
    else if (state_.failures || state_.warnings || state_.skipped) state_.advice = "REVIEW TASK RESULTS AND LOG";
    else state_.advice = "SELECTED CHECKS COMPLETE";
    const auto completed = state_;
    lock.unlock();
    const bool saved = WriteReports(log.Path(), completed, catalog_);
    log.Write(saved ? L"Run reports saved" : L"Run reports unavailable");
    lock.lock();
    ++revision_;
    state_.reportsReady = saved;
    state_.running = false;
    state_.finished = true;
    state_.current.reset();
}

std::vector<std::size_t> TaskRunner::QueueRepairs(const TaskDefinition& task, std::size_t index, RunLog& log)
{
    std::vector<std::string_view> labels;
    for (const std::string_view repair : task.info.repairs) {
        if (!repair.empty()) {
            labels.push_back(repair);
        }
    }
    if (labels.empty()) {
        return {};
    }
    labels.insert(labels.begin(), kSafetyTask);

    std::vector<std::size_t> queued;
    const std::scoped_lock lock(mutex_);
    for (const std::string_view label : labels) {
        const auto repair = FindTask(label);
        if (!repair || *repair <= index || state_.statuses[*repair] != TaskStatus::Idle) {
            continue;
        }
        state_.statuses[*repair] = TaskStatus::Pending;
        state_.addedByRepair[*repair] = true;
        ++revision_;
        ++state_.total;
        ++state_.repairsAdded;
        queued.push_back(*repair);
        log.Write(std::format(L"[AUTO] {} found a problem, added {}", text::Widen(task.info.label), text::Widen(label)));
    }
    return queued;
}

std::optional<std::size_t> TaskRunner::FindTask(std::string_view label) const noexcept
{
    for (std::size_t index = 0; index < catalog_.size(); ++index) {
        if (catalog_[index].info.label == label) {
            return index;
        }
    }
    return std::nullopt;
}

TaskOutcome TaskRunner::RunTask(const TaskDefinition& task, Context& context)
{
    if (task.info.needsInternet && !connectivity_.VerifyNow()) {
        context.Log(L"Skipped because the computer is offline");
        return TaskOutcome::Skipped("NO NET");
    }
    try {
        return task.run(context);
    } catch (const std::exception& error) {
        context.Log(L"Unexpected error: " + text::Widen(error.what()));
        return TaskOutcome::Failed("ERROR");
    }
}

void TaskRunner::BeginTask(std::size_t step, std::size_t index)
{
    const std::scoped_lock lock(mutex_);
    ++revision_;
    state_.position = step + 1;
    state_.current = index;
    state_.percent = 0;
    state_.cleanup = catalog_[index].info.label == "WINSXS";
    state_.mediaRepair = catalog_[index].info.label == "WU FIX" || catalog_[index].info.label == "DISM FIX";
    state_.taskAt = state_.progressAt = GetTickCount64();
    state_.detail.clear();
    state_.statuses[index] = TaskStatus::Running;
}

void TaskRunner::FinishTask(std::size_t index, const TaskOutcome& outcome)
{
    const std::scoped_lock lock(mutex_);
    ++revision_;
    state_.statuses[index] = outcome.status;
    state_.summaries[index] = outcome.summary;
    state_.restartRequired = state_.restartRequired || outcome.restartRequired;
    switch (outcome.status) {
    case TaskStatus::Warning:
        ++state_.warnings;
        break;
    case TaskStatus::Failed:
        ++state_.failures;
        break;
    case TaskStatus::Skipped:
    case TaskStatus::Cancelled:
        ++state_.skipped;
        break;
    default:
        break;
    }
}

bool TaskRunner::IsCancelRequested() const noexcept
{
    return WaitForSingleObject(cancelEvent_.Get(), 0) == WAIT_OBJECT_0;
}

}
