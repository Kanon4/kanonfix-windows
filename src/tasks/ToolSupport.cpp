#include "tasks/ToolSupport.h"

#include "platform/Handle.h"
#include "platform/Paths.h"
#include "platform/Text.h"

#include <Windows.h>

#include <format>

namespace kf::tasks {

ProcessResult RunTool(TaskContext& context, std::wstring commandLine, std::string standardInput, bool finishOnCancel)
{
    context.Log(L"> " + commandLine);

    ProcessOptions options;
    options.finishOnCancel = finishOnCancel;
    options.cancelEvent = context.CancelEvent();
    options.standardInput = std::move(standardInput);
    options.onLine = [&context](std::wstring_view line) {
        if (const auto percent = text::LastPercent(line)) {
            context.SetProgress(*percent);
        } else {
            context.Log(line);
        }
    };

    ProcessResult result = RunProcess(std::move(commandLine), options);
    if (!result.started) {
        context.Log(std::format(L"Could not start the tool, error {}", result.exitCode));
    } else {
        context.Log(std::format(L"Exit code {} (0x{:08X})", static_cast<long>(result.exitCode), result.exitCode));
    }
    return result;
}

namespace {

std::uint64_t FileLength(const std::filesystem::path& path)
{
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) {
        return 0;
    }
    return (static_cast<std::uint64_t>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
}

std::string ReadFrom(const std::filesystem::path& path, std::uint64_t offset)
{
    const UniqueHandle file(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                        nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
    constexpr std::uint64_t limit = 8ULL * 1024 * 1024;
    LARGE_INTEGER size{};
    if (!file || !GetFileSizeEx(file.Get(), &size)) return {};
    const auto end = static_cast<std::uint64_t>(size.QuadPart);
    if (end < offset) offset = 0; // CBS rotated while SFC was running.
    if (end - offset > limit) offset = end - limit;
    LARGE_INTEGER position{};
    position.QuadPart = static_cast<LONGLONG>(offset);
    if (!SetFilePointerEx(file.Get(), position, nullptr, FILE_BEGIN)) return {};
    std::string content(static_cast<size_t>(end - offset), '\0');
    DWORD read = 0;
    if (!ReadFile(file.Get(), content.data(), static_cast<DWORD>(content.size()), &read, nullptr)) return {};
    content.resize(read);
    return content;
}

bool Contains(std::string_view text, std::string_view phrase)
{
    return text.find(phrase) != std::string_view::npos;
}

SfcVerdict ClassifyComponentLog(std::string_view entries)
{
    if (Contains(entries, "Cannot repair member file") || Contains(entries, "Could not reproject corrupted file")) {
        return SfcVerdict::Unrepaired;
    }
    if (Contains(entries, "Repairing corrupted file") || Contains(entries, "Repaired file")) {
        return SfcVerdict::Repaired;
    }
    if (Contains(entries, "do not actually match")) {
        return SfcVerdict::ViolationsFound;
    }
    if (Contains(entries, "[SR] Verify complete")) {
        return SfcVerdict::Clean;
    }
    return SfcVerdict::Unknown;
}

SfcVerdict ClassifySfcOutput(std::wstring_view output)
{
    using text::ContainsInsensitive;
    if (ContainsInsensitive(output, L"did not find any integrity violations")) {
        return SfcVerdict::Clean;
    }
    if (ContainsInsensitive(output, L"unable to fix some of them")) {
        return SfcVerdict::Unrepaired;
    }
    if (ContainsInsensitive(output, L"successfully repaired")) {
        return SfcVerdict::Repaired;
    }
    if (ContainsInsensitive(output, L"found integrity violations")) {
        return SfcVerdict::ViolationsFound;
    }
    if (ContainsInsensitive(output, L"system repair pending")) {
        return SfcVerdict::RepairPending;
    }
    if (ContainsInsensitive(output, L"could not perform the requested operation")) {
        return SfcVerdict::Failed;
    }
    return SfcVerdict::Unknown;
}

}

std::filesystem::path ComponentLogPath()
{
    return paths::WindowsDirectory() / L"Logs" / L"CBS" / L"CBS.log";
}

SfcVerdict SfcResult(const std::filesystem::path& log, std::uint64_t start, std::wstring_view output)
{
    const auto verdict = ClassifyComponentLog(ReadFrom(log, start));
    return verdict == SfcVerdict::Unknown ? ClassifySfcOutput(output) : verdict;
}

SfcRun RunSystemFileChecker(TaskContext& context, std::wstring_view argument)
{
    const std::filesystem::path log = ComponentLogPath();
    const std::uint64_t logStart = FileLength(log);

    SfcRun run;
    run.process = RunTool(context, paths::SystemTool(L"sfc.exe") + L" " + std::wstring(argument));
    if (run.process.cancelled || !run.process.started) {
        return run;
    }

    run.verdict = SfcResult(log, logStart, run.process.output);
    return run;
}

ProgressHandler ReportTo(TaskContext& context)
{
    return [&context](int percent) { context.SetProgress(percent); };
}

std::string FreedSummary(std::uint64_t bytes)
{
    return bytes == 0 ? std::string("ALREADY CLEAN") : "FREED " + text::FormatBytes(bytes);
}

}
