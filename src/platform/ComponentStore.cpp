#include "platform/ComponentStore.h"

#include <cstdint>
#include <cwchar>

namespace kf {

namespace {

// DismApi.h ships only with the Windows ADK, but dismapi.dll is part of every Windows
// installation, so the few declarations needed here are taken from the public DISM API reference.
using DismSessionId = UINT;
using DismProgressCallback = void(CALLBACK*)(UINT current, UINT total, PVOID userData);

constexpr wchar_t kOnlineImage[] = L"DISM_{53BFAE52-B167-4E2F-A258-0A37B57FF845}";
constexpr int kLogErrorsWarnings = 1;

enum DismHealthState { kHealthy = 0, kRepairable = 1, kNonRepairable = 2 };

#pragma pack(push, 1)
struct DismText {
    PCWSTR value;
};

struct DismImageInfo {
    int imageType;
    UINT imageIndex;
    PCWSTR imageName;
    PCWSTR imageDescription;
    UINT64 imageSize;
    UINT architecture;
    PCWSTR productName;
    PCWSTR editionId;
    PCWSTR installationType;
    PCWSTR hal;
    PCWSTR productType;
    PCWSTR productSuite;
    UINT majorVersion;
    UINT minorVersion;
    UINT build;
    UINT spBuild;
    UINT spLevel;
    int bootable;
    PCWSTR systemRoot;
    void* languages;
    UINT languageCount;
    UINT defaultLanguageIndex;
    void* customizedInfo;
};
#pragma pack(pop)

class DismLibrary {
public:
    DismLibrary() noexcept : module_(LoadLibraryExW(L"dismapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32))
    {
        if (!module_ || !Bind(initialize, "DismInitialize") || !Bind(shutdown, "DismShutdown") ||
            !Bind(openSession, "DismOpenSession") || !Bind(closeSession, "DismCloseSession") ||
            !Bind(checkHealth, "DismCheckImageHealth") || !Bind(restoreHealth, "DismRestoreImageHealth") ||
            !Bind(imageInfo, "DismGetImageInfo") || !Bind(lastError, "DismGetLastErrorMessage") ||
            !Bind(release, "DismDelete")) {
            return;
        }
        ready_ = SUCCEEDED(initialize(kLogErrorsWarnings, nullptr, nullptr));
    }

    ~DismLibrary()
    {
        if (ready_) {
            shutdown();
        }
        if (module_) {
            FreeLibrary(module_);
        }
    }

    DismLibrary(const DismLibrary&) = delete;
    DismLibrary& operator=(const DismLibrary&) = delete;

    [[nodiscard]] bool IsReady() const noexcept { return ready_; }

    HRESULT(WINAPI* initialize)(int logLevel, PCWSTR logPath, PCWSTR scratchDirectory) = nullptr;
    HRESULT(WINAPI* shutdown)() = nullptr;
    HRESULT(WINAPI* openSession)(PCWSTR imagePath, PCWSTR windowsDirectory, PCWSTR systemDrive, DismSessionId* session) = nullptr;
    HRESULT(WINAPI* closeSession)(DismSessionId session) = nullptr;
    HRESULT(WINAPI* checkHealth)(DismSessionId session, BOOL scanImage, HANDLE cancelEvent, DismProgressCallback progress,
                                 PVOID userData, int* state) = nullptr;
    HRESULT(WINAPI* restoreHealth)(DismSessionId session, PCWSTR* sources, UINT sourceCount, BOOL limitAccess,
                                   HANDLE cancelEvent, DismProgressCallback progress, PVOID userData) = nullptr;
    HRESULT(WINAPI* imageInfo)(PCWSTR imagePath, DismImageInfo** images, UINT* count) = nullptr;
    HRESULT(WINAPI* lastError)(DismText** message) = nullptr;
    HRESULT(WINAPI* release)(void* structure) = nullptr;

private:
    template <typename Function>
    bool Bind(Function& function, const char* name) noexcept
    {
        function = reinterpret_cast<Function>(GetProcAddress(module_, name));
        return function != nullptr;
    }

    HMODULE module_;
    bool ready_ = false;
};

DismLibrary& Dism()
{
    static DismLibrary library;
    return library;
}

void CALLBACK ReportProgress(UINT current, UINT total, PVOID userData)
{
    const auto& progress = *static_cast<const ProgressHandler*>(userData);
    if (progress && total > 0) {
        progress(static_cast<int>(static_cast<std::uint64_t>(current) * 100 / total));
    }
}

void* AsUserData(const ProgressHandler& progress)
{
    return const_cast<ProgressHandler*>(&progress);
}

}

ComponentStore::ComponentStore()
{
    if (!Dism().IsReady()) {
        return;
    }
    DismSessionId session = 0;
    open_ = SUCCEEDED(Dism().openSession(kOnlineImage, nullptr, nullptr, &session));
    session_ = session;
}

ComponentStore::~ComponentStore()
{
    if (open_) {
        Dism().closeSession(session_);
    }
}

ImageHealth ComponentStore::CheckHealth(HANDLE cancelEvent, const ProgressHandler& progress) const
{
    int state = kHealthy;
    if (!open_ || FAILED(Dism().checkHealth(session_, TRUE, cancelEvent, ReportProgress, AsUserData(progress), &state))) {
        return ImageHealth::Unknown;
    }
    switch (state) {
    case kHealthy:
        return ImageHealth::Healthy;
    case kRepairable:
        return ImageHealth::Repairable;
    case kNonRepairable:
        return ImageHealth::NotRepairable;
    default:
        return ImageHealth::Unknown;
    }
}

HRESULT ComponentStore::RestoreHealth(HANDLE cancelEvent, const ProgressHandler& progress) const
{
    if (!open_) return E_HANDLE;
    return Dism().restoreHealth(session_, nullptr, 0, FALSE, cancelEvent, ReportProgress, AsUserData(progress));
}

std::wstring ComponentStore::LastError()
{
    if (!Dism().IsReady()) {
        return L"dismapi.dll is not available";
    }
    DismText* message = nullptr;
    std::wstring text;
    if (SUCCEEDED(Dism().lastError(&message)) && message && message->value) {
        text = message->value;
    }
    if (message) {
        Dism().release(message);
    }
    return text;
}

std::optional<unsigned> ComponentStore::FindImageIndex(const std::wstring& imagePath, std::wstring_view editionId)
{
    if (!Dism().IsReady()) {
        return std::nullopt;
    }
    DismImageInfo* images = nullptr;
    UINT count = 0;
    if (FAILED(Dism().imageInfo(imagePath.c_str(), &images, &count))) {
        return std::nullopt;
    }

    SYSTEM_INFO system{};
    GetNativeSystemInfo(&system);
    wchar_t buildText[32]{};
    DWORD bytes = sizeof(buildText);
    const auto status = RegGetValueW(HKEY_LOCAL_MACHINE, LR"(SOFTWARE\Microsoft\Windows NT\CurrentVersion)",
                                     L"CurrentBuildNumber", RRF_RT_REG_SZ, nullptr, buildText, &bytes);
    const auto build = status == ERROR_SUCCESS ? wcstoul(buildText, nullptr, 10) : 0UL;
    const std::wstring wanted(editionId);
    std::optional<unsigned> index;
    for (UINT position = 0; position < count && !index; ++position) {
        const DismImageInfo& image = images[position];
        if (build && image.build == build && image.architecture == system.wProcessorArchitecture &&
            !wanted.empty() && image.editionId && _wcsicmp(image.editionId, wanted.c_str()) == 0) {
            index = image.imageIndex;
        }
    }
    Dism().release(images);
    return index;
}

}
