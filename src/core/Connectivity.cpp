#include "core/Connectivity.h"

#include "platform/Com.h"

#include <Windows.h>
#include <netlistmgr.h>
#include <winhttp.h>
#include <wrl/client.h>

#include <chrono>
#include <memory>
#include <string_view>
#include <thread>

namespace kf {

namespace {

constexpr std::chrono::seconds kPollInterval{3};
constexpr std::chrono::seconds kProbeInterval{30};
constexpr int kProbeTimeoutMs = 4000;
constexpr std::string_view kProbeAnswer = "Microsoft Connect Test";

struct InternetHandleDeleter {
    void operator()(HINTERNET handle) const noexcept { WinHttpCloseHandle(handle); }
};

using InternetHandle = std::unique_ptr<void, InternetHandleDeleter>;

bool SystemReportsInternet()
{
    Microsoft::WRL::ComPtr<INetworkListManager> manager;
    if (FAILED(CoCreateInstance(__uuidof(NetworkListManager), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&manager)))) {
        return true;
    }
    VARIANT_BOOL connected = VARIANT_FALSE;
    if (FAILED(manager->get_IsConnectedToInternet(&connected))) {
        return true;
    }
    return connected == VARIANT_TRUE;
}

bool ProbeSucceeds()
{
    const InternetHandle session(WinHttpOpen(L"KanonFix", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                                             WINHTTP_NO_PROXY_BYPASS, 0));
    if (!session) {
        return false;
    }
    WinHttpSetTimeouts(session.get(), kProbeTimeoutMs, kProbeTimeoutMs, kProbeTimeoutMs, kProbeTimeoutMs);

    const InternetHandle connection(WinHttpConnect(session.get(), L"www.msftconnecttest.com", INTERNET_DEFAULT_HTTP_PORT, 0));
    if (!connection) {
        return false;
    }
    const InternetHandle request(WinHttpOpenRequest(connection.get(), L"GET", L"/connecttest.txt", nullptr,
                                                    WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_REFRESH));
    if (!request || !WinHttpSendRequest(request.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.get(), nullptr)) {
        return false;
    }

    DWORD status = 0;
    DWORD size = sizeof(status);
    if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                             &status, &size, WINHTTP_NO_HEADER_INDEX) ||
        status != HTTP_STATUS_OK) {
        return false;
    }

    char body[64]{};
    DWORD read = 0;
    if (!WinHttpReadData(request.get(), body, sizeof(body) - 1, &read)) {
        return false;
    }
    return std::string_view(body, read).starts_with(kProbeAnswer);
}

}

// The monitor owns its state and runs detached, so closing the program never waits for a
// network probe that is still inside its WinHTTP timeouts.
Connectivity::Connectivity()
{
    std::thread(Monitor, state_).detach();
}

Connectivity::~Connectivity()
{
    {
        const std::lock_guard lock(state_->mutex);
        state_->stopping = true;
    }
    state_->wake.notify_all();
}

bool Connectivity::VerifyNow()
{
    const bool online = SystemReportsInternet() && ProbeSucceeds();
    state_->online = online;
    return online;
}

void Connectivity::Monitor(std::shared_ptr<State> state)
{
    const ComApartment apartment(COINIT_MULTITHREADED);
    auto lastProbe = std::chrono::steady_clock::time_point{};

    while (true) {
        if (!SystemReportsInternet()) {
            state->online = false;
        } else if (!state->online || std::chrono::steady_clock::now() - lastProbe >= kProbeInterval) {
            state->online = ProbeSucceeds();
            lastProbe = std::chrono::steady_clock::now();
        }

        std::unique_lock lock(state->mutex);
        if (state->wake.wait_for(lock, kPollInterval, [&] { return state->stopping; })) {
            return;
        }
    }
}

}
