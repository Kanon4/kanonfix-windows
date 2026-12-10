#pragma once

#include <Windows.h>
#include <objbase.h>
#include <oleauto.h>

#include <string_view>

namespace kf {

class ComApartment {
public:
    explicit ComApartment(DWORD model) noexcept : initialized_(SUCCEEDED(CoInitializeEx(nullptr, model))) {}
    ~ComApartment()
    {
        if (initialized_) {
            CoUninitialize();
        }
    }
    ComApartment(const ComApartment&) = delete;
    ComApartment& operator=(const ComApartment&) = delete;

private:
    bool initialized_;
};

class Bstr {
public:
    Bstr() noexcept = default;
    explicit Bstr(std::wstring_view text)
        : value_(SysAllocStringLen(text.data(), static_cast<UINT>(text.size())))
    {
    }
    ~Bstr() { SysFreeString(value_); }
    Bstr(const Bstr&) = delete;
    Bstr& operator=(const Bstr&) = delete;

    [[nodiscard]] BSTR Get() const noexcept { return value_; }

    [[nodiscard]] BSTR* Put() noexcept
    {
        SysFreeString(value_);
        value_ = nullptr;
        return &value_;
    }

    [[nodiscard]] std::wstring_view View() const noexcept
    {
        return value_ ? std::wstring_view(value_, SysStringLen(value_)) : std::wstring_view{};
    }

private:
    BSTR value_ = nullptr;
};

}
