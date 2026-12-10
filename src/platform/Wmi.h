#pragma once

#include <Windows.h>
#include <WbemCli.h>
#include <wrl/client.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace kf {

using WmiObjectPtr = Microsoft::WRL::ComPtr<IWbemClassObject>;

class WmiConnection {
public:
    explicit WmiConnection(const wchar_t* wmiNamespace);

    [[nodiscard]] bool IsConnected() const noexcept { return services_ != nullptr; }
    [[nodiscard]] std::vector<WmiObjectPtr> Query(const wchar_t* wql) const;
    [[nodiscard]] WmiObjectPtr Invoke(IWbemClassObject* instance, const wchar_t* method) const;

private:
    Microsoft::WRL::ComPtr<IWbemServices> services_;
};

[[nodiscard]] std::wstring WmiString(IWbemClassObject* object, const wchar_t* property);
[[nodiscard]] std::optional<std::int64_t> WmiInteger(IWbemClassObject* object, const wchar_t* property);
[[nodiscard]] WmiObjectPtr WmiEmbeddedObject(IWbemClassObject* object, const wchar_t* property);

}
