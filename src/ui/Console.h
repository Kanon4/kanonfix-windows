#pragma once

#include "core/Connectivity.h"
#include "core/Task.h"
#include "core/TaskRunner.h"
#include "ui/Canvas.h"
#include "ui/Controls.h"
#include "ui/HelpPopup.h"
#include "ui/LcdScreen.h"
#include "ui/Tooltip.h"

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace kf::ui {

class Console {
public:
    Console(std::span<const TaskDefinition> catalog, TaskRunner& runner, Connectivity& connectivity);

    void Update(double now);
    void ShowGuide() { expanded_ = true; tab_ = 4; offset_ = 0; tooltip_.Dismiss(); }
    [[nodiscard]] bool GuideOpen() const { return expanded_ && tab_ == 4; }
    void ToggleDrawer() { expanded_ = !expanded_; tooltip_.Dismiss(); }
    void ScrollDrawer(int delta);
    [[nodiscard]] bool Animating() const { return expanded_ ? drawer_ < 1 : drawer_ > 0; }
    [[nodiscard]] int Reveal() const noexcept;
    [[nodiscard]] bool Expanded() const { return expanded_; }
    [[nodiscard]] bool DrawerHit(Point point) const;
    void DrawerClick(Point point);
    void Render(Canvas& canvas, double now) const;

    [[nodiscard]] Hit HitTest(Point point) const;
    Control Click(Point point, double now);
    void Press(Control control, double now);
    void Escape() noexcept;
    void Hover(Point point, double now);
    void SelectUpdateRepair();
    void SelectScan() noexcept;
    void SelectRoutine() noexcept;
    void RecallChecks(double now);
    void ClearSelection() noexcept;

    [[nodiscard]] bool IsBusy() const noexcept { return snapshot_.running; }
    [[nodiscard]] std::optional<OverlayText> ArabicText(double now) const;
    [[nodiscard]] std::optional<Rect> TooltipBounds(double now) const;

private:
    [[nodiscard]] std::span<const std::size_t> PageTasks() const noexcept;
    [[nodiscard]] bool IsLocked(std::size_t task) const noexcept;
    [[nodiscard]] std::size_t CheckedCount() const noexcept;
    [[nodiscard]] bool IsRoutineSelection() const noexcept;
    [[nodiscard]] LcdContent ScreenContent() const;
    [[nodiscard]] std::string Verdict() const;
    [[nodiscard]] TooltipTarget TooltipAt(Point point) const;
    [[nodiscard]] TooltipTarget TaskTooltip(std::size_t task) const;

    void Activate(Control control, std::size_t task, double now);
    void ChangePage(int step) noexcept;
    void MoveCursor(int step) noexcept;
    void Toggle(std::size_t task, double now);
    void ShowHelp(std::size_t task, double now);
    void StartRun(double now);
    void Flash(std::string message, double now);

    void RenderList(Canvas& canvas, double now) const;
    void RenderRow(Canvas& canvas, std::size_t task, int top, bool selected, double now) const;
    void RenderMarker(Canvas& canvas, std::size_t task, Point origin, double now) const;

    std::span<const TaskDefinition> catalog_;
    TaskRunner& runner_;
    Connectivity& connectivity_;

    std::vector<std::vector<std::size_t>> pages_;
    std::vector<bool> checked_;
    int page_ = 0;
    std::size_t cursor_ = 0;

    RunSnapshot snapshot_;
    std::uint64_t revision_ = 0;
    bool online_ = false;
    bool showResults_ = false;

    Control pressed_ = Control::None;
    double pressedUntil_ = 0.0;
    std::string flash_;
    double flashUntil_ = 0.0;
    double lastUpdate_ = 0.0;

    void RenderDrawer(Canvas& canvas) const;
    void UpdateDrawer(double now, double elapsed);
    int ItemCount() const;
    bool expanded_ = false;
    double drawer_ = 0, nextSample_ = 0;
    int tab_ = 0, offset_ = 0, cpu_ = -1, ram_ = -1, disk_ = -1;
    ULONGLONG lastTotal_ = 0, lastIdle_ = 0;
    mutable Canvas tray_{244,117};
    Canvas shell_;
    LcdScreen lcd_;
    HelpPopup popup_;
    Tooltip tooltip_;
};

}
