#pragma once

#include "core/TaskRunner.h"
#include "ui/Canvas.h"
#include "ui/Console.h"

#include <Windows.h>

#include <chrono>
#include <cstdint>

namespace kf::ui {

class MainWindow {
public:
    static constexpr wchar_t kClassName[] = L"KanonFix.Console";

    MainWindow(HINSTANCE instance, Console& console, TaskRunner& runner);
    ~MainWindow();
    MainWindow(const MainWindow&) = delete;
    MainWindow& operator=(const MainWindow&) = delete;

    [[nodiscard]] bool IsCreated() const noexcept { return window_ != nullptr; }
    int Run();

private:
    friend struct FrameCheck;
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT Handle(UINT message, WPARAM wParam, LPARAM lParam);

    [[nodiscard]] double Now() const;
    [[nodiscard]] Point ToArt(POINT client) const noexcept;
    [[nodiscard]] Point ScreenToArt(LPARAM lParam) const noexcept;
    [[nodiscard]] Point CursorPoint() const noexcept;

    void ApplyScale(UINT dpi);
    void Frame();
    void Upscale();
    void DrawArabic(double now);
    void Present();

    LRESULT HitTest(LPARAM lParam);
    void OnKey(WPARAM key);
    void ShowMenu(POINT screen);
    void OpenLastLog(bool summary = false) const;
    bool ConfirmClose();
    void SetPixelIcon();

    HINSTANCE instance_;
    Console& console_;
    TaskRunner& runner_;
    HWND window_ = nullptr;

    Canvas art_;
    Canvas previous_;
    int previousHeight_ = 0;
    bool refreshAll_ = true;
    UINT frameInterval_ = 0;
    int scale_ = 2;
    HDC memoryDc_ = nullptr;
    HBITMAP bitmap_ = nullptr;
    HGDIOBJ previousBitmap_ = nullptr;
    std::uint32_t* bits_ = nullptr;
    HFONT arabicFont_ = nullptr;
    HICON icon_ = nullptr;
    bool topmost_ = false;

    std::chrono::steady_clock::time_point started_ = std::chrono::steady_clock::now();
};

}
