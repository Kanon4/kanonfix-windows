#include "platform/Process.h"
#include "platform/Paths.h"

#include "platform/Handle.h"

#include <cstring>
#include <thread>

namespace kf {

namespace {

class OutputDecoder {
public:
    void Decode(std::string_view bytes, std::wstring& output)
    {
        pending_.append(bytes);
        if (encoding_ == Encoding::Unknown) {
            if (pending_.size() < kDetectionBytes) {
                return;
            }
            DetectEncoding();
        }
        Convert(output, false);
    }

    void Finish(std::wstring& output)
    {
        if (encoding_ == Encoding::Unknown) {
            DetectEncoding();
        }
        Convert(output, true);
    }

private:
    enum class Encoding { Unknown, Utf16, Utf8, Oem };

    static constexpr size_t kDetectionBytes = 64;

    void DetectEncoding()
    {
        if (pending_.starts_with("\xFF\xFE")) {
            encoding_ = Encoding::Utf16;
            pending_.erase(0, 2);
            return;
        }
        if (pending_.starts_with("\xEF\xBB\xBF")) {
            encoding_ = Encoding::Utf8;
            pending_.erase(0, 3);
            return;
        }

        size_t pairs = 0;
        size_t zeroHighBytes = 0;
        for (size_t index = 1; index < pending_.size(); index += 2) {
            ++pairs;
            zeroHighBytes += pending_[index] == '\0' ? 1 : 0;
        }
        encoding_ = pairs > 0 && zeroHighBytes * 4 >= pairs ? Encoding::Utf16 : Encoding::Oem;
    }

    size_t CompleteMultiByteLength(UINT codePage) const noexcept
    {
        if (codePage == CP_UTF8) {
            size_t end = pending_.size();
            for (size_t back = 1; back <= 3 && back <= pending_.size(); ++back) {
                const auto byte = static_cast<unsigned char>(pending_[pending_.size() - back]);
                if ((byte & 0xC0) == 0xC0) {
                    const size_t needed = byte >= 0xF0 ? 4 : byte >= 0xE0 ? 3 : 2;
                    end = back < needed ? pending_.size() - back : pending_.size();
                    break;
                }
                if ((byte & 0x80) == 0) {
                    break;
                }
            }
            return end;
        }

        size_t index = 0;
        while (index < pending_.size()) {
            const bool lead = IsDBCSLeadByteEx(codePage, static_cast<BYTE>(pending_[index])) != FALSE;
            if (lead && index + 1 >= pending_.size()) {
                break;
            }
            index += lead ? 2 : 1;
        }
        return index;
    }

    void Convert(std::wstring& output, bool final)
    {
        if (encoding_ == Encoding::Utf16) {
            const size_t characters = pending_.size() / 2;
            const size_t offset = output.size();
            output.resize(offset + characters);
            std::memcpy(output.data() + offset, pending_.data(), characters * sizeof(wchar_t));
            pending_.erase(0, final ? pending_.size() : characters * 2);
            return;
        }

        const UINT codePage = encoding_ == Encoding::Utf8 ? CP_UTF8 : GetOEMCP();
        const size_t usable = final ? pending_.size() : CompleteMultiByteLength(codePage);
        if (usable == 0) {
            return;
        }
        const int length = MultiByteToWideChar(codePage, 0, pending_.data(), static_cast<int>(usable), nullptr, 0);
        const size_t offset = output.size();
        output.resize(offset + static_cast<size_t>(length));
        MultiByteToWideChar(codePage, 0, pending_.data(), static_cast<int>(usable), output.data() + offset, length);
        pending_.erase(0, usable);
    }

    Encoding encoding_ = Encoding::Unknown;
    std::string pending_;
};

class LineSplitter {
public:
    template <typename Emit>
    void Push(std::wstring_view text, Emit&& emit)
    {
        for (const wchar_t character : text) {
            if (character == L'\r' || character == L'\n') {
                Flush(emit);
            } else if (character != L'\0') {
                current_.push_back(character);
                if (current_.size() >= 32768) Flush(emit);
            }
        }
    }

    template <typename Emit>
    void Flush(Emit&& emit)
    {
        if (!current_.empty()) {
            emit(std::wstring_view(current_));
            current_.clear();
        }
    }

private:
    std::wstring current_;
};

UniqueHandle CreateKillOnCloseJob()
{
    UniqueHandle job(CreateJobObjectW(nullptr, nullptr));
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!job || !SetInformationJobObject(job.Get(), JobObjectExtendedLimitInformation, &limits, sizeof(limits))) return {};
    return job;
}

}

ProcessResult RunProcess(std::wstring commandLine, const ProcessOptions& options)
{
    ProcessResult result;
    if (options.cancelEvent && WaitForSingleObject(options.cancelEvent, 0) == WAIT_OBJECT_0) {
        result.cancelled = true;
        result.exitCode = ERROR_CANCELLED;
        return result;
    }

    SECURITY_ATTRIBUTES inheritable{sizeof(inheritable), nullptr, TRUE};
    UniqueHandle outputRead;
    UniqueHandle outputWrite;
    UniqueHandle inputRead;
    UniqueHandle inputWrite;
    if (!CreatePipe(outputRead.Put(), outputWrite.Put(), &inheritable, 0) ||
        !CreatePipe(inputRead.Put(), inputWrite.Put(), &inheritable, 0)) {
        result.exitCode = GetLastError();
        return result;
    }
    SetHandleInformation(outputRead.Get(), HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(inputWrite.Get(), HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = inputRead.Get();
    startup.hStdOutput = outputWrite.Get();
    startup.hStdError = outputWrite.Get();

    PROCESS_INFORMATION info{};
    const auto working = paths::SystemDirectory();
    if (!CreateProcessW(nullptr, commandLine.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED,
                        nullptr, working.c_str(), &startup, &info)) {
        result.exitCode = GetLastError();
        return result;
    }

    const UniqueHandle process(info.hProcess);
    const UniqueHandle thread(info.hThread);
    const UniqueHandle job = CreateKillOnCloseJob();
    if (!job || !AssignProcessToJobObject(job.Get(), process.Get()) || ResumeThread(thread.Get()) == DWORD(-1)) {
        result.exitCode = GetLastError();
        TerminateProcess(process.Get(), ERROR_CANCELLED);
        return result;
    }
    result.started = true;

    outputWrite.Reset();
    inputRead.Reset();
    if (!options.standardInput.empty()) {
        DWORD written = 0;
        WriteFile(inputWrite.Get(), options.standardInput.data(), static_cast<DWORD>(options.standardInput.size()), &written, nullptr);
    }
    inputWrite.Reset();

    std::thread reader([&] {
        OutputDecoder decoder;
        LineSplitter lines;
        std::wstring decoded;
        const auto emit = [&](std::wstring_view line) {
            constexpr size_t limit = 1024 * 1024;
            if (result.output.size() >= limit) result.output.erase(0, limit / 2);
            result.output.append(line).push_back(L'\n');
            if (options.onLine) {
                options.onLine(line);
            }
        };

        char buffer[4096];
        DWORD read = 0;
        while (ReadFile(outputRead.Get(), buffer, sizeof(buffer), &read, nullptr) && read > 0) {
            decoded.clear();
            decoder.Decode(std::string_view(buffer, read), decoded);
            lines.Push(decoded, emit);
        }
        decoded.clear();
        decoder.Finish(decoded);
        lines.Push(decoded, emit);
        lines.Flush(emit);
    });

    const HANDLE waits[] = {process.Get(), options.cancelEvent};
    const DWORD waitCount = options.cancelEvent ? 2 : 1;
    // Servicing must finish normally even when later steps are cancelled.
    const auto wait = options.finishOnCancel ? WaitForSingleObject(process.Get(), INFINITE)
                                            : WaitForMultipleObjects(waitCount, waits, FALSE, 4 * 60 * 60 * 1000);
    if (wait == WAIT_OBJECT_0 + 1) {
        result.cancelled = true;
        TerminateJobObject(job.Get(), ERROR_CANCELLED);
        WaitForSingleObject(process.Get(), 10'000);
    }

    TerminateJobObject(job.Get(), 0);
    reader.join();
    if (wait == WAIT_TIMEOUT || wait == WAIT_FAILED) result.exitCode = ERROR_TIMEOUT;
    else if (!GetExitCodeProcess(process.Get(), &result.exitCode)) result.exitCode = ERROR_GEN_FAILURE;
    return result;
}

}
