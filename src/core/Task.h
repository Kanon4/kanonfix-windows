#pragma once

#include <Windows.h>

#include <array>
#include <map>
#include <string>
#include <string_view>

namespace kf {

enum class TaskPage { Scan, Fix, Clean, Network, Diagnose, Tools, Analyze };
inline constexpr int kPageCount = 7;

enum class TaskIcon { Shield, File, Grass, Trash, Heart, Globe, Scroll, Chip, Skull, Chest, Clock, Gear };
enum class TaskTint { Blue, Paper, Grass, Red, Wood, Chip, Bone, Gray, Sky, Gold };

enum class TaskStatus { Idle, Pending, Running, Ok, Warning, Failed, Skipped, Cancelled };

// Drive letters are rechecked against the volume GUID immediately before scheduling.
using DiskTargets = std::map<wchar_t, std::wstring>;

struct TaskOutcome {
    TaskStatus status = TaskStatus::Ok;
    std::string summary;
    bool restartRequired = false;
    bool repairNeeded = false;
    DiskTargets volumes{};

    [[nodiscard]] TaskOutcome WithRepair() &&;
    [[nodiscard]] static TaskOutcome Ok(std::string summary, bool restartRequired = false);
    [[nodiscard]] static TaskOutcome Warning(std::string summary, bool restartRequired = false);
    [[nodiscard]] static TaskOutcome Failed(std::string summary);
    [[nodiscard]] static TaskOutcome Skipped(std::string summary);
    [[nodiscard]] static TaskOutcome Cancelled();
};

struct Guide {
    std::string title, detail, english;
    std::wstring arabic;
};

enum class PromptKind { Driver, Iso, UpdateRepair };
inline constexpr int kRecoveryChoice = 101;
inline constexpr int kMediaChoice = 102;
struct TaskPrompt {
    PromptKind kind;
    std::wstring text;
};

class TaskContext {
public:
    virtual ~TaskContext() = default;

    virtual int Ask(PromptKind, std::wstring) { return IDCANCEL; }
    virtual DiskTargets RepairVolumes() const { return {}; }
    virtual bool Automatic() const { return false; }
    virtual void SetProgress(int percent) = 0;
    virtual void SetDetail(std::string_view detail) = 0;
    virtual void Explain(Guide) {}
    virtual void Finding(std::wstring_view message) { Log(message); }
    virtual bool FlushLog() { return true; }
    virtual void Log(std::wstring_view message) = 0;
    [[nodiscard]] virtual bool IsCancelled() const = 0;
    [[nodiscard]] virtual HANDLE CancelEvent() const = 0;
    [[nodiscard]] virtual bool IsOnline() = 0;
};

using TaskFunction = TaskOutcome (*)(TaskContext&);

struct TaskInfo {
    std::string_view label;
    TaskPage page = TaskPage::Scan;
    TaskIcon icon = TaskIcon::Gear;
    TaskTint tint = TaskTint::Gray;
    bool needsInternet = false;
    bool needsRestart = false;
    bool routine = false;
    std::array<std::string_view, 2> repairs{};
    std::string_view helpEnglish;
    std::wstring_view helpArabic;
};

inline bool IsCheck(const TaskInfo& info) noexcept
{
    return info.page == TaskPage::Scan || info.page == TaskPage::Diagnose ||
           info.page == TaskPage::Analyze || info.label == "USB TEST";
}

struct TaskDefinition {
    TaskInfo info;
    TaskFunction run = nullptr;
};

[[nodiscard]] std::string_view StatusName(TaskStatus status) noexcept;

}
