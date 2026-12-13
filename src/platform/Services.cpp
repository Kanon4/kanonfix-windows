#include "platform/Services.h"

#include <Windows.h>

#include <memory>
#include <string>
#include <thread>
#include <type_traits>

namespace kf::services {

namespace {

struct ServiceHandleDeleter {
    void operator()(SC_HANDLE handle) const noexcept { CloseServiceHandle(handle); }
};

using ServiceHandle = std::unique_ptr<std::remove_pointer_t<SC_HANDLE>, ServiceHandleDeleter>;

struct ServiceConnection {
    ServiceHandle manager;
    ServiceHandle service;
};

ServiceConnection Connect(std::wstring_view name, DWORD access)
{
    ServiceConnection connection;
    connection.manager.reset(OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT));
    if (connection.manager) {
        connection.service.reset(OpenServiceW(connection.manager.get(), std::wstring(name).c_str(), access));
    }
    return connection;
}

DWORD CurrentState(SC_HANDLE service)
{
    SERVICE_STATUS_PROCESS status{};
    DWORD needed = 0;
    if (!QueryServiceStatusEx(service, SC_STATUS_PROCESS_INFO, reinterpret_cast<BYTE*>(&status), sizeof(status), &needed)) {
        return 0;
    }
    return status.dwCurrentState;
}

bool WaitForState(SC_HANDLE service, DWORD desired, std::chrono::milliseconds timeout)
{
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (CurrentState(service) != desired) {
        if (std::chrono::steady_clock::now() >= deadline) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }
    return true;
}

}

bool PauseGroup::Pause(std::wstring_view name)
{
    const auto connection = Connect(name, SERVICE_QUERY_STATUS);
    if (!connection.service) return false;
    const DWORD state = CurrentState(connection.service.get());
    if (state == SERVICE_STOPPED) return true;
    if (state != SERVICE_RUNNING) return false;
    active_.push_back(name);
    return Stop(name);
}

bool PauseGroup::Resume()
{
    bool ok = true;
    for (auto i = active_.rbegin(); i != active_.rend(); ++i) {
        if (!Start(*i)) ok = false;
    }
    if (ok) active_.clear();
    return ok;
}

bool Stop(std::wstring_view name, std::chrono::milliseconds timeout)
{
    const ServiceConnection connection = Connect(name, SERVICE_STOP | SERVICE_QUERY_STATUS);
    if (!connection.service) {
        return false;
    }
    if (CurrentState(connection.service.get()) == SERVICE_STOPPED) {
        return true;
    }

    SERVICE_STATUS status{};
    if (!ControlService(connection.service.get(), SERVICE_CONTROL_STOP, &status)) {
        const DWORD error = GetLastError();
        if (error != ERROR_SERVICE_NOT_ACTIVE && error != ERROR_SERVICE_CANNOT_ACCEPT_CTRL) {
            return false;
        }
    }
    return WaitForState(connection.service.get(), SERVICE_STOPPED, timeout);
}

bool Start(std::wstring_view name, std::chrono::milliseconds timeout)
{
    const ServiceConnection connection = Connect(name, SERVICE_START | SERVICE_QUERY_STATUS);
    if (!connection.service) {
        return false;
    }
    if (!StartServiceW(connection.service.get(), 0, nullptr) && GetLastError() != ERROR_SERVICE_ALREADY_RUNNING) {
        return false;
    }
    return WaitForState(connection.service.get(), SERVICE_RUNNING, timeout);
}

}
