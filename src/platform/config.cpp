#include "platform/config.h"

#include <cstdio>
#include <cwchar>

namespace Config
{
    namespace
    {
        constexpr const wchar_t* kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
        constexpr const wchar_t* kAppKey = L"Software\\AetherMesh";
    }

    DWORD GetDword(const wchar_t* name, DWORD def)
    {
        DWORD v = def, sz = sizeof(v);
        if (RegGetValueW(HKEY_CURRENT_USER, kAppKey, name, RRF_RT_REG_DWORD, nullptr, &v, &sz) != ERROR_SUCCESS)
            v = def;
        return v;
    }

    void SetDword(const wchar_t* name, DWORD value)
    {
        HKEY k = nullptr;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, kAppKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &k, nullptr) == ERROR_SUCCESS)
        {
            RegSetValueExW(k, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
            RegCloseKey(k);
        }
    }

    bool GetString(const wchar_t* name, wchar_t* buf, DWORD bufChars)
    {
        if (!buf || bufChars == 0) return false;
        DWORD sz = bufChars * sizeof(wchar_t);
        return RegGetValueW(HKEY_CURRENT_USER, kAppKey, name, RRF_RT_REG_SZ, nullptr, buf, &sz) == ERROR_SUCCESS && buf[0] != 0;
    }

    void SetString(const wchar_t* name, const wchar_t* value)
    {
        if (!value) return;
        HKEY k = nullptr;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, kAppKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &k, nullptr) == ERROR_SUCCESS)
        {
            RegSetValueExW(k, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value),
                           static_cast<DWORD>((wcslen(value) + 1) * sizeof(wchar_t)));
            RegCloseKey(k);
        }
    }

    bool IsStartupEnabled()
    {
        HKEY k = nullptr;
        bool r = false;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_READ, &k) == ERROR_SUCCESS)
        {
            r = RegQueryValueExW(k, L"AetherMesh", nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
            RegCloseKey(k);
        }
        return r;
    }

    void ToggleStartup()
    {
        HKEY k = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_SET_VALUE | KEY_READ, &k) != ERROR_SUCCESS)
            return;

        if (IsStartupEnabled())
        {
            RegDeleteValueW(k, L"AetherMesh");
        }
        else
        {
            wchar_t exe[MAX_PATH], val[MAX_PATH + 4];
            GetModuleFileNameW(nullptr, exe, MAX_PATH);
            swprintf(val, MAX_PATH + 4, L"\"%ls\"", exe);
            RegSetValueExW(k, L"AetherMesh", 0, REG_SZ,
                           reinterpret_cast<const BYTE*>(val),
                           static_cast<DWORD>((wcslen(val) + 1) * sizeof(wchar_t)));
        }
        RegCloseKey(k);
    }
}
