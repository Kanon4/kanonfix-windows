#include "core/Connectivity.h"
#include "core/TaskCatalog.h"
#include "core/TaskRunner.h"
#include "platform/Com.h"
#include "platform/Handle.h"
#include "ui/Console.h"
#include "ui/MainWindow.h"

#include <Windows.h>

namespace {

constexpr wchar_t kInstanceMutex[] = L"Local\\KanonFix.SingleInstance";

void FocusRunningInstance()
{
    if (const HWND existing = FindWindowW(kf::ui::MainWindow::kClassName, nullptr)) {
        ShowWindow(existing, SW_RESTORE);
        SetForegroundWindow(existing);
    }
}

}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int)
{
    // The program runs elevated, often from a writable folder such as Downloads: libraries load from System32 only.
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    SetSearchPathMode(BASE_SEARCH_PATH_ENABLE_SAFE_SEARCHMODE | BASE_SEARCH_PATH_PERMANENT);

    const kf::UniqueHandle instanceMutex(CreateMutexW(nullptr, TRUE, kInstanceMutex));
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        FocusRunningInstance();
        return 0;
    }

    const kf::ComApartment apartment(COINIT_APARTMENTTHREADED);
    CoInitializeSecurity(nullptr, -1, nullptr, nullptr, RPC_C_AUTHN_LEVEL_PKT_PRIVACY, RPC_C_IMP_LEVEL_IMPERSONATE, nullptr,
                         EOAC_DYNAMIC_CLOAKING, nullptr);

    kf::Connectivity connectivity;
    kf::TaskRunner runner(kf::TaskCatalog(), connectivity);
    kf::ui::Console console(kf::TaskCatalog(), runner, connectivity);
    kf::ui::MainWindow window(instance, console, runner);
    if (!window.IsCreated()) {
        return 1;
    }
    return window.Run();
}
