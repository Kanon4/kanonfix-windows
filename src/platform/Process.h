#pragma once

#include <Windows.h>

#include <functional>
#include <string>
#include <string_view>

namespace kf {

struct ProcessOptions {
    std::function<void(std::wstring_view line)> onLine;
    bool finishOnCancel = false;
    HANDLE cancelEvent = nullptr;
    std::string standardInput;
};

struct ProcessResult {
    bool started = false;
    bool cancelled = false;
    DWORD exitCode = 0;
    std::wstring output;
};

[[nodiscard]] ProcessResult RunProcess(std::wstring commandLine, const ProcessOptions& options = {});

}
