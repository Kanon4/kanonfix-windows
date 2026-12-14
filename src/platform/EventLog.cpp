#include "platform/EventLog.h"
#include <stdexcept>

#include <Windows.h>
#include <winevt.h>
#include <objbase.h>

#include <format>
#include <map>
#include <memory>

namespace kf {

namespace {

struct EvtHandleDeleter {
    void operator()(EVT_HANDLE handle) const noexcept { EvtClose(handle); }
};

using EvtHandle = std::unique_ptr<std::remove_pointer_t<EVT_HANDLE>, EvtHandleDeleter>;

std::wstring LocalTimeText(ULONGLONG fileTime)
{
    FILETIME utc{static_cast<DWORD>(fileTime), static_cast<DWORD>(fileTime >> 32)};
    SYSTEMTIME universal{};
    SYSTEMTIME local{};
    if (!FileTimeToSystemTime(&utc, &universal) || !SystemTimeToTzSpecificLocalTime(nullptr, &universal, &local)) {
        return {};
    }
    return std::format(L"{:04}-{:02}-{:02} {:02}:{:02}", local.wYear, local.wMonth, local.wDay, local.wHour, local.wMinute);
}

std::wstring FormatEventMessage(EVT_HANDLE publisher, EVT_HANDLE event)
{
    DWORD used = 0;
    EvtFormatMessage(publisher, event, 0, 0, nullptr, EvtFormatMessageEvent, 0, nullptr, &used);
    if (used == 0) {
        return {};
    }
    std::wstring message(used, L'\0');
    EvtFormatMessage(publisher, event, 0, 0, nullptr, EvtFormatMessageEvent, used, message.data(), &used);
    message.resize(wcsnlen(message.c_str(), message.size()));
    return message;
}

// The first event field is the numeric bug check for Kernel-Power 41,
// the Windows Update HRESULT for event 20, or the stop code and parameters for WER 1001.
std::wstring FirstValue(EVT_HANDLE context, EVT_HANDLE event, EventEntry& entry)
{
    DWORD used = 0, count = 0;
    if (!context) return {};
    EvtRender(context, event, EvtRenderEventValues, 0, nullptr, &used, &count);
    if (!used || used > 1024 * 1024) return {};
    auto fields = std::make_unique<EVT_VARIANT[]>(used / sizeof(EVT_VARIANT) + 1);
    if (!EvtRender(context, event, EvtRenderEventValues, used, fields.get(), &used, &count) || !count) return {};
    if (entry.provider == L"Microsoft-Windows-WindowsUpdateClient" && (entry.id == 19 || entry.id == 20)) {
        const DWORD pos = entry.id == 19 ? 1 : 2;
        if (count > pos) {
            const auto& id = fields[pos];
            if (id.Type == EvtVarTypeGuid && id.GuidVal) {
                wchar_t buffer[40]{};
                if (StringFromGUID2(*id.GuidVal, buffer, 40)) entry.updateId = buffer;
            } else if (id.Type == EvtVarTypeString && id.StringVal) entry.updateId = id.StringVal;
        }
    }
    const auto& v = fields[0];
    if (v.Type == EvtVarTypeInt32) return std::to_wstring(static_cast<DWORD>(v.Int32Val));
    if (v.Type == EvtVarTypeUInt32 || v.Type == EvtVarTypeHexInt32) return std::to_wstring(v.UInt32Val);
    if (v.Type == EvtVarTypeString && v.StringVal) return v.StringVal;
    return {};
}

class PublisherCache {
public:
    EVT_HANDLE Get(const std::wstring& provider)
    {
        auto [entry, inserted] = publishers_.try_emplace(provider);
        if (inserted) {
            entry->second.reset(EvtOpenPublisherMetadata(nullptr, provider.c_str(), nullptr, 0, 0));
        }
        return entry->second.get();
    }

private:
    std::map<std::wstring, EvtHandle> publishers_;
};

bool ReadSystemValues(EVT_HANDLE context, EVT_HANDLE event, EventEntry& entry)
{
    DWORD used = 0;
    DWORD count = 0;
    EvtRender(context, event, EvtRenderEventValues, 0, nullptr, &used, &count);
    if (used == 0) {
        return false;
    }
    auto buffer = std::make_unique<EVT_VARIANT[]>(used / sizeof(EVT_VARIANT) + 1);
    if (!EvtRender(context, event, EvtRenderEventValues, used, buffer.get(), &used, &count)) {
        return false;
    }
    const EVT_VARIANT* values = buffer.get();
    if (values[EvtSystemProviderName].Type == EvtVarTypeString) {
        entry.provider = values[EvtSystemProviderName].StringVal;
    }
    entry.id = values[EvtSystemEventID].UInt16Val;
    entry.timestamp = values[EvtSystemTimeCreated].FileTimeVal;
    entry.time = LocalTimeText(entry.timestamp);
    return true;
}

}

std::vector<EventEntry> QueryEvents(const std::wstring& channel, const std::wstring& xpath, std::size_t maximum)
{
    std::vector<EventEntry> entries;
    const EvtHandle query(EvtQuery(nullptr, channel.c_str(), xpath.c_str(), EvtQueryChannelPath | EvtQueryReverseDirection));
    const EvtHandle context(EvtCreateRenderContext(0, nullptr, EvtRenderContextSystem));
    if (!query || !context) {
        throw std::runtime_error("Event log unavailable");
    }

    const EvtHandle data(EvtCreateRenderContext(0, nullptr, EvtRenderContextUser));
    PublisherCache publishers;
    EVT_HANDLE batch[16]{};
    DWORD returned = 0;
    bool incomplete = false;
    while (entries.size() < maximum) {
        if (!EvtNext(query.get(), static_cast<DWORD>(std::size(batch)), batch, 5000, 0, &returned)) {
            if (GetLastError() != ERROR_NO_MORE_ITEMS) {
                throw std::runtime_error("Event enumeration incomplete");
            }
            break;
        }
        for (DWORD index = 0; index < returned; ++index) {
            const EvtHandle event(batch[index]);
            EventEntry entry;
            if (entries.size() < maximum && ReadSystemValues(context.get(), event.get(), entry)) {
                if (entry.id == 19 || entry.id == 20 || entry.id == 1001 || entry.id == 41 ||
                    entry.id == 7 || entry.id == 11 || entry.id == 51 || entry.id == 52 || entry.id == 55 ||
                    entry.id == 129 || entry.id == 153)
                    entry.firstValue = FirstValue(data.get(), event.get(), entry);
                entry.message = FormatEventMessage(publishers.Get(entry.provider), event.get());
                entries.push_back(std::move(entry));
            } else if (entries.size() < maximum) {
                incomplete = true;
            }
        }
    }
    if (incomplete) throw std::runtime_error("Unreadable event");
    return entries;
}

}
