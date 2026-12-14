#pragma once

#include <Windows.h>

#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace kf {

enum class ImageHealth { Healthy, Repairable, NotRepairable, Unknown };

using ProgressHandler = std::function<void(int percent)>;

class ComponentStore {
public:
    ComponentStore();
    ~ComponentStore();
    ComponentStore(const ComponentStore&) = delete;
    ComponentStore& operator=(const ComponentStore&) = delete;

    [[nodiscard]] bool IsOpen() const noexcept { return open_; }
    [[nodiscard]] ImageHealth CheckHealth(HANDLE cancelEvent, const ProgressHandler& progress) const;
    [[nodiscard]] HRESULT RestoreHealth(HANDLE cancelEvent, const ProgressHandler& progress) const;

    [[nodiscard]] static std::wstring LastError();
    [[nodiscard]] static std::optional<unsigned> FindImageIndex(const std::wstring& imagePath, std::wstring_view editionId);

private:
    unsigned session_ = 0;
    bool open_ = false;
};

}
