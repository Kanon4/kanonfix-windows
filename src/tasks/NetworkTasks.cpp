#include "tasks/Tasks.h"

#include "platform/Com.h"
#include "platform/Paths.h"
#include "platform/Services.h"
#include "platform/Text.h"
#include "tasks/ToolSupport.h"

#include <Windows.h>
#include <appmodel.h>
#include <wuapi.h>
#include <wrl/client.h>

#include <cwctype>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <vector>

namespace kf::tasks {

namespace {

using Microsoft::WRL::ComPtr;

constexpr wchar_t kAppInstallerFamily[] = L"Microsoft.DesktopAppInstaller_8wekyb3d8bbwe";
constexpr DWORD kWingetNoUpdatesFound = 0x8A15002B;
constexpr DWORD kWingetNoPackagesFound = 0x8A150014;
constexpr DWORD kDefenderThreatsFound = 2;

constexpr LONG kSearchShare = 10;
constexpr LONG kDownloadShare = 50;
constexpr DWORD kJobPollMilliseconds = 250;
constexpr DWORD kAbortTimeoutMilliseconds = 30'000;

// Windows Update reports completion through these callbacks; the job is polled instead,
// so they only need to exist.
template <typename Callback, typename Job, typename Arguments>
class IgnoredCallback final : public Callback {
public:
    static ComPtr<Callback> Create()
    {
        ComPtr<Callback> callback;
        callback.Attach(new IgnoredCallback());
        return callback;
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** object) override
    {
        if (id == __uuidof(IUnknown) || id == __uuidof(Callback)) {
            *object = static_cast<Callback*>(this);
            AddRef();
            return S_OK;
        }
        *object = nullptr;
        return E_NOINTERFACE;
    }

    ULONG STDMETHODCALLTYPE AddRef() override { return static_cast<ULONG>(InterlockedIncrement(&references_)); }

    ULONG STDMETHODCALLTYPE Release() override
    {
        const auto remaining = static_cast<ULONG>(InterlockedDecrement(&references_));
        if (remaining == 0) {
            delete this;
        }
        return remaining;
    }

    HRESULT STDMETHODCALLTYPE Invoke(Job*, Arguments*) override { return S_OK; }

private:
    IgnoredCallback() = default;

    LONG references_ = 1;
};

VARIANT NoState()
{
    VARIANT state;
    VariantInit(&state);
    return state;
}

void PumpMessages(HANDLE cancelEvent, DWORD milliseconds)
{
    const DWORD count = cancelEvent ? 1 : 0;
    MsgWaitForMultipleObjects(count, &cancelEvent, FALSE, milliseconds, QS_ALLINPUT);
    MSG message{};
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
}

template <typename Job>
bool IsJobComplete(Job* job)
{
    VARIANT_BOOL complete = VARIANT_FALSE;
    return FAILED(job->get_IsCompleted(&complete)) || complete == VARIANT_TRUE;
}

template <typename Job, typename Tick>
bool WaitForJob(TaskContext& context, Job* job, Tick&& tick)
{
    const auto started = GetTickCount64();
    while (!IsJobComplete(job)) {
        if (context.IsCancelled() || GetTickCount64() - started > 3600000) {
            job->RequestAbort();
            const ULONGLONG deadline = GetTickCount64() + kAbortTimeoutMilliseconds;
            while (!IsJobComplete(job) && GetTickCount64() < deadline) {
                PumpMessages(nullptr, kJobPollMilliseconds);
            }
            job->CleanUp();
            return false;
        }
        PumpMessages(context.CancelEvent(), kJobPollMilliseconds);
        tick();
    }
    return true;
}

std::filesystem::path DefenderTool()
{
    return paths::ProgramFiles() / L"Windows Defender" / L"MpCmdRun.exe";
}

// Only the installed App Installer package under Program Files is trusted. The winget alias and PATH
// both live in folders the user can write to, and this program would run whatever it found there elevated.
std::optional<std::wstring> FindWinget()
{
    UINT32 count = 0;
    UINT32 bufferLength = 0;
    if (GetPackagesByPackageFamily(kAppInstallerFamily, &count, nullptr, &bufferLength, nullptr) != ERROR_INSUFFICIENT_BUFFER ||
        count == 0) {
        return std::nullopt;
    }
    std::vector<PWSTR> names(count);
    std::vector<wchar_t> buffer(bufferLength);
    if (GetPackagesByPackageFamily(kAppInstallerFamily, &count, names.data(), &bufferLength, buffer.data()) != ERROR_SUCCESS) {
        return std::nullopt;
    }

    const std::wstring trustedRoot = (paths::ProgramFiles() / L"WindowsApps").wstring() + L"\\";
    for (UINT32 index = 0; index < count; ++index) {
        UINT32 length = 0;
        if (GetPackagePathByFullName(names[index], &length, nullptr) != ERROR_INSUFFICIENT_BUFFER) {
            continue;
        }
        std::wstring folder(length, L'\0');
        if (GetPackagePathByFullName(names[index], &length, folder.data()) != ERROR_SUCCESS) {
            continue;
        }
        folder.resize(wcslen(folder.c_str()));
        const std::filesystem::path winget = std::filesystem::path(folder) / L"winget.exe";
        if (text::StartsWithInsensitive(winget.wstring(), trustedRoot) && paths::Exists(winget)) {
            return winget.wstring();
        }
    }
    return std::nullopt;
}

std::optional<int> SmallNumber(std::wstring_view digits)
{
    if (digits.empty() || digits.size() > 4) {
        return std::nullopt;
    }
    int value = 0;
    for (const wchar_t digit : digits) {
        if (!std::iswdigit(digit)) {
            return std::nullopt;
        }
        value = value * 10 + (digit - L'0');
    }
    return value;
}

std::optional<int> PackageProgress(std::wstring_view line)
{
    const size_t open = line.find(L'(');
    const size_t slash = line.find(L'/', open);
    const size_t close = line.find(L')', slash);
    if (open == std::wstring_view::npos || slash == std::wstring_view::npos || close == std::wstring_view::npos) {
        return std::nullopt;
    }
    const auto current = SmallNumber(line.substr(open + 1, slash - open - 1));
    const auto total = SmallNumber(line.substr(slash + 1, close - slash - 1));
    if (!current || !total || *total == 0 || *current == 0) {
        return std::nullopt;
    }
    return (*current - 1) * 100 / *total;
}

}

TaskOutcome ResetNetworkStack(TaskContext& context)
{
    const std::wstring netsh = paths::SystemTool(L"netsh.exe");

    context.SetDetail("SAVING CONFIG");
    // Preserve a human-readable record only. Never replay commands from a log.
    for (const auto arg : {L" interface ipv4 dump", L" interface ipv6 dump"}) {
        const auto saved = RunTool(context, netsh + arg);
        if (saved.cancelled || context.IsCancelled()) return TaskOutcome::Cancelled();
        if (!saved.started || saved.exitCode || saved.output.empty()) return TaskOutcome::Failed("NO BACKUP");
    }
    if (!context.FlushLog()) return TaskOutcome::Failed("NO BACKUP");
    context.SetDetail("WINSOCK RESET");
    const ProcessResult winsock = RunTool(context, netsh + L" winsock reset");
    context.SetProgress(50);

    context.SetDetail("TCP/IP RESET");
    if (winsock.cancelled || context.IsCancelled()) return TaskOutcome::Cancelled();
    const ProcessResult tcpip = RunTool(context, netsh + L" int ip reset");
    if (winsock.cancelled || tcpip.cancelled) {
        return TaskOutcome::Cancelled();
    }
    if (winsock.exitCode != 0) {
        return TaskOutcome::Failed("WINSOCK ERROR");
    }
    if (tcpip.exitCode != 0) {
        context.Log(L"Some TCP/IP keys could not be reset. This is common and usually harmless.");
        return TaskOutcome::Warning("PARTIAL RESET", true);
    }
    return TaskOutcome::Ok("AT RESTART", true);
}

TaskOutcome FlushDns(TaskContext& context)
{
    context.SetDetail("FLUSHING");
    const ProcessResult result = RunTool(context, paths::SystemTool(L"ipconfig.exe") + L" /flushdns");
    if (result.cancelled) {
        return TaskOutcome::Cancelled();
    }
    return result.exitCode == 0 ? TaskOutcome::Ok("FLUSHED") : TaskOutcome::Failed("FLUSH FAILED");
}

TaskOutcome SyncClock(TaskContext& context)
{
    context.SetDetail("TIME SERVICE");
    if (!services::Start(L"w32time")) {
        context.Log(L"The Windows Time service could not be started");
    }

    const std::wstring w32tm = paths::SystemTool(L"w32tm.exe");
    context.SetDetail("SYNCING");
    const ProcessResult first = RunTool(context, w32tm + L" /resync /force");
    if (first.cancelled) {
        return TaskOutcome::Cancelled();
    }
    if (first.exitCode == 0) {
        return TaskOutcome::Ok("SYNCED");
    }

    context.SetDetail("RETRYING");
    if (RunTool(context, w32tm + L" /config /update").cancelled) {
        return TaskOutcome::Cancelled();
    }
    const ProcessResult retry = RunTool(context, w32tm + L" /resync /force");
    if (retry.cancelled) {
        return TaskOutcome::Cancelled();
    }
    return retry.exitCode == 0 ? TaskOutcome::Ok("SYNCED") : TaskOutcome::Failed("SYNC FAILED");
}

TaskOutcome UpdateDefender(TaskContext& context)
{
    const std::filesystem::path tool = DefenderTool();
    if (!paths::Exists(tool)) {
        return TaskOutcome::Skipped("NO DEFENDER");
    }
    context.SetDetail("UPDATING");
    const ProcessResult result = RunTool(context, paths::Quoted(tool) + L" -SignatureUpdate");
    if (result.cancelled) {
        return TaskOutcome::Cancelled();
    }
    return result.exitCode == 0 ? TaskOutcome::Ok("UP TO DATE") : TaskOutcome::Failed("UPDATE FAILED");
}

TaskOutcome RunDefenderScan(TaskContext& context)
{
    const std::filesystem::path tool = DefenderTool();
    if (!paths::Exists(tool)) {
        return TaskOutcome::Skipped("NO DEFENDER");
    }
    context.SetDetail("QUICK SCAN");
    const ProcessResult result = RunTool(context, paths::Quoted(tool) + L" -Scan -ScanType 1");
    if (result.cancelled) {
        return TaskOutcome::Cancelled();
    }
    if (result.exitCode == kDefenderThreatsFound) {
        context.Log(L"Open Windows Security, Virus and threat protection, to review the threats.");
        return TaskOutcome::Warning("THREATS FOUND");
    }
    return result.exitCode == 0 ? TaskOutcome::Ok("NO THREATS") : TaskOutcome::Failed("SCAN FAILED");
}

TaskOutcome UpdateDrivers(TaskContext& context)
{
    ComPtr<IUpdateSession> session;
    if (FAILED(CoCreateInstance(__uuidof(UpdateSession), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&session)))) {
        return TaskOutcome::Failed("WU ERROR");
    }
    const Bstr client(L"KanonFix");
    session->put_ClientApplicationID(client.Get());

    context.SetDetail("SEARCHING");
    context.SetProgress(2);
    ComPtr<IUpdateSearcher> searcher;
    ComPtr<ISearchJob> searchJob;
    const Bstr criteria(L"IsInstalled=0 and Type='Driver' and IsHidden=0");
    if (FAILED(session->CreateUpdateSearcher(&searcher)) ||
        FAILED(searcher->BeginSearch(criteria.Get(), IgnoredCallback<ISearchCompletedCallback, ISearchJob,
                                                                     ISearchCompletedCallbackArgs>::Create().Get(),
                                     NoState(), &searchJob))) {
        return TaskOutcome::Failed("SEARCH FAILED");
    }
    if (!WaitForJob(context, searchJob.Get(), [] {})) {
        return TaskOutcome::Cancelled();
    }
    ComPtr<ISearchResult> found;
    if (FAILED(searcher->EndSearch(searchJob.Get(), &found))) {
        return TaskOutcome::Failed("SEARCH FAILED");
    }

    ComPtr<IUpdateCollection> updates;
    LONG count = 0;
    if (FAILED(found->get_Updates(&updates)) || FAILED(updates->get_Count(&count))) {
        return TaskOutcome::Failed("SEARCH FAILED");
    }
    if (count == 0) {
        return TaskOutcome::Ok("NO UPDATES");
    }
    ComPtr<IUpdateCollection> approved;
    if (FAILED(CoCreateInstance(__uuidof(UpdateCollection), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&approved))))
        return TaskOutcome::Failed("WU ERROR");
    for (LONG index = 0; index < count; ++index) {
        if (context.IsCancelled()) return TaskOutcome::Cancelled();
        ComPtr<IUpdate> update;
        Bstr title;
        if (FAILED(updates->get_Item(index, &update)) || FAILED(update->get_Title(title.Put())))
            return TaskOutcome::Failed("DRIVER INFO");
        std::wstring details(title.View());
        ComPtr<IWindowsDriverUpdate> driver;
        Bstr hardware;
        if (SUCCEEDED(update.As(&driver)) && SUCCEEDED(driver->get_DriverHardwareID(hardware.Put())))
            details += L"\n" + std::wstring(hardware.View());
        context.Log(L"Offered: " + details);
        VARIANT_BOOL accepted = VARIANT_FALSE;
        if (FAILED(update->get_EulaAccepted(&accepted))) return TaskOutcome::Failed("LICENSE ERROR");
        if (!accepted) {
            Bstr license;
            if (FAILED(update->get_EulaText(license.Put())) || license.View().size() > 1200) {
                context.Log(L"Review license in Windows Update");
                continue;
            }
            details += L"\n\n" + std::wstring(license.View()) + L"\nAccept this license and install?";
        } else details += L"\n\nInstall this update?";
        const auto answer = MessageBoxW(nullptr, details.c_str(), L"KanonFix - Driver review",
                                        MB_YESNOCANCEL | MB_DEFBUTTON2 | MB_ICONQUESTION | MB_SETFOREGROUND);
        if (answer == IDNO) continue;
        if (answer != IDYES || context.IsCancelled()) return TaskOutcome::Cancelled();
        LONG added = 0;
        if ((!accepted && FAILED(update->AcceptEula())) || FAILED(approved->Add(update.Get(), &added)))
            return TaskOutcome::Failed("APPROVAL ERROR");
    }
    updates = approved;
    if (FAILED(updates->get_Count(&count))) return TaskOutcome::Failed("WU ERROR");
    if (!count) return TaskOutcome::Skipped("NONE APPROVED");

    context.SetDetail("DOWNLOADING");
    context.SetProgress(kSearchShare);
    ComPtr<IUpdateDownloader> downloader;
    ComPtr<IDownloadJob> downloadJob;
    if (FAILED(session->CreateUpdateDownloader(&downloader)) || FAILED(downloader->put_Updates(updates.Get())) ||
        FAILED(downloader->BeginDownload(
            IgnoredCallback<IDownloadProgressChangedCallback, IDownloadJob, IDownloadProgressChangedCallbackArgs>::Create().Get(),
            IgnoredCallback<IDownloadCompletedCallback, IDownloadJob, IDownloadCompletedCallbackArgs>::Create().Get(), NoState(),
            &downloadJob))) {
        return TaskOutcome::Failed("DOWNLOAD FAILED");
    }
    const bool downloaded = WaitForJob(context, downloadJob.Get(), [&] {
        ComPtr<IDownloadProgress> progress;
        LONG percent = 0;
        if (SUCCEEDED(downloadJob->GetProgress(&progress)) && SUCCEEDED(progress->get_PercentComplete(&percent))) {
            context.SetProgress(kSearchShare + percent * kDownloadShare / 100);
        }
    });
    if (!downloaded) {
        return TaskOutcome::Cancelled();
    }
    ComPtr<IDownloadResult> downloadResult;
    if (FAILED(downloader->EndDownload(downloadJob.Get(), &downloadResult))) {
        return TaskOutcome::Failed("DOWNLOAD FAILED");
    }

    context.SetDetail("INSTALLING");
    ComPtr<IUpdateInstaller> installer;
    ComPtr<IInstallationJob> installJob;
    if (FAILED(session->CreateUpdateInstaller(&installer)) || FAILED(installer->put_Updates(updates.Get())) ||
        FAILED(installer->BeginInstall(
            IgnoredCallback<IInstallationProgressChangedCallback, IInstallationJob,
                            IInstallationProgressChangedCallbackArgs>::Create().Get(),
            IgnoredCallback<IInstallationCompletedCallback, IInstallationJob, IInstallationCompletedCallbackArgs>::Create().Get(),
            NoState(), &installJob))) {
        return TaskOutcome::Failed("INSTALL FAILED");
    }
    const bool finished = WaitForJob(context, installJob.Get(), [&] {
        ComPtr<IInstallationProgress> progress;
        LONG percent = 0;
        if (SUCCEEDED(installJob->GetProgress(&progress)) && SUCCEEDED(progress->get_PercentComplete(&percent))) {
            context.SetProgress(kSearchShare + kDownloadShare + percent * (100 - kSearchShare - kDownloadShare) / 100);
        }
    });
    if (!finished) {
        return TaskOutcome::Cancelled();
    }
    ComPtr<IInstallationResult> installed;
    if (FAILED(installer->EndInstall(installJob.Get(), &installed))) {
        return TaskOutcome::Failed("INSTALL FAILED");
    }

    OperationResultCode code = orcFailed;
    VARIANT_BOOL reboot = VARIANT_FALSE;
    installed->get_ResultCode(&code);
    installed->get_RebootRequired(&reboot);
    const bool restart = reboot == VARIANT_TRUE;
    if (code == orcSucceeded) {
        return TaskOutcome::Ok(std::format("{} INSTALLED", count), restart);
    }
    if (code == orcSucceededWithErrors) {
        return TaskOutcome::Warning("SOME FAILED", restart);
    }
    return TaskOutcome::Failed("INSTALL FAILED");
}

TaskOutcome UpdateApps(TaskContext& context)
{
    const auto winget = FindWinget();
    if (!winget) {
        return TaskOutcome::Skipped("NO WINGET");
    }

    context.SetDetail("UPGRADING APPS");
    ProcessOptions options;
    options.cancelEvent = context.CancelEvent();
    options.onLine = [&context](std::wstring_view line) {
        if (const auto progress = PackageProgress(line)) {
            context.SetProgress(*progress);
            context.Log(line);
        } else if (!text::LastPercent(line)) {
            context.Log(line);
        }
    };

    const std::wstring commandLine = paths::Quoted(*winget) +
        L" upgrade --all --silent --accept-source-agreements --accept-package-agreements --disable-interactivity";
    context.Log(L"> " + commandLine);
    const ProcessResult result = RunProcess(commandLine, options);
    context.Log(std::format(L"Exit code 0x{:08X}", result.exitCode));

    if (result.cancelled) {
        return TaskOutcome::Cancelled();
    }
    if (!result.started) {
        return TaskOutcome::Failed("WINGET ERROR");
    }
    if (result.exitCode == kWingetNoUpdatesFound || result.exitCode == kWingetNoPackagesFound) {
        return TaskOutcome::Ok("UP TO DATE");
    }
    return result.exitCode == 0 ? TaskOutcome::Ok("APPS UPDATED") : TaskOutcome::Warning("SOME FAILED");
}

}
