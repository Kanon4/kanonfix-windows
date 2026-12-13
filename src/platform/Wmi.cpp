#include "platform/Wmi.h"

#include "platform/Com.h"
#include <stdexcept>

namespace kf {

namespace {

class Variant {
public:
    Variant() noexcept { VariantInit(&value_); }
    ~Variant() { VariantClear(&value_); }
    Variant(const Variant&) = delete;
    Variant& operator=(const Variant&) = delete;

    [[nodiscard]] VARIANT* Put() noexcept
    {
        VariantClear(&value_);
        return &value_;
    }
    [[nodiscard]] VARIANT& Value() noexcept { return value_; }

private:
    VARIANT value_;
};

}

WmiConnection::WmiConnection(const wchar_t* wmiNamespace)
{
    Microsoft::WRL::ComPtr<IWbemLocator> locator;
    if (FAILED(CoCreateInstance(__uuidof(WbemLocator), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&locator)))) {
        return;
    }

    const Bstr name(wmiNamespace);
    Microsoft::WRL::ComPtr<IWbemServices> services;
    if (FAILED(locator->ConnectServer(name.Get(), nullptr, nullptr, nullptr, 0, nullptr, nullptr, &services))) {
        return;
    }
    if (FAILED(CoSetProxyBlanket(services.Get(), RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr, RPC_C_AUTHN_LEVEL_CALL,
                                 RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE))) {
        return;
    }
    services_ = std::move(services);
}

std::vector<WmiObjectPtr> WmiConnection::Query(const wchar_t* wql) const
{
    std::vector<WmiObjectPtr> objects;
    if (!services_) {
        throw std::runtime_error("WMI unavailable");
    }

    const Bstr language(L"WQL");
    const Bstr query(wql);
    Microsoft::WRL::ComPtr<IEnumWbemClassObject> enumerator;
    if (FAILED(services_->ExecQuery(language.Get(), query.Get(), WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY,
                                    nullptr, &enumerator))) {
        throw std::runtime_error("WMI unavailable");
    }

    while (true) {
        WmiObjectPtr object;
        ULONG returned = 0;
        const auto hr = enumerator->Next(10000, 1, &object, &returned);
        if (FAILED(hr) || hr == WBEM_S_TIMEDOUT) throw std::runtime_error("WMI incomplete");
        if (returned == 0) {
            break;
        }
        objects.push_back(std::move(object));
    }
    return objects;
}

WmiObjectPtr WmiConnection::Invoke(IWbemClassObject* instance, const wchar_t* method) const
{
    if (!services_) {
        return nullptr;
    }
    const std::wstring path = WmiString(instance, L"__PATH");
    const Bstr objectPath(path);
    const Bstr methodName(method);
    WmiObjectPtr output;
    if (FAILED(services_->ExecMethod(objectPath.Get(), methodName.Get(), 0, nullptr, nullptr, &output, nullptr))) {
        return nullptr;
    }
    return output;
}

std::wstring WmiString(IWbemClassObject* object, const wchar_t* property)
{
    Variant value;
    if (FAILED(object->Get(property, 0, value.Put(), nullptr, nullptr)) || value.Value().vt != VT_BSTR) {
        return {};
    }
    return std::wstring(value.Value().bstrVal, SysStringLen(value.Value().bstrVal));
}

std::optional<std::int64_t> WmiInteger(IWbemClassObject* object, const wchar_t* property)
{
    Variant value;
    if (FAILED(object->Get(property, 0, value.Put(), nullptr, nullptr))) {
        return std::nullopt;
    }
    if (value.Value().vt == VT_NULL || value.Value().vt == VT_EMPTY) {
        return std::nullopt;
    }
    if (FAILED(VariantChangeType(&value.Value(), &value.Value(), 0, VT_I8))) {
        return std::nullopt;
    }
    return value.Value().llVal;
}

WmiObjectPtr WmiEmbeddedObject(IWbemClassObject* object, const wchar_t* property)
{
    Variant value;
    if (FAILED(object->Get(property, 0, value.Put(), nullptr, nullptr)) || value.Value().vt != VT_UNKNOWN || !value.Value().punkVal) {
        return nullptr;
    }
    WmiObjectPtr embedded;
    value.Value().punkVal->QueryInterface(IID_PPV_ARGS(&embedded));
    return embedded;
}

}
