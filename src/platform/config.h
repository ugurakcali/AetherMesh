#pragma once

#include "core/common.h"

namespace Config
{
    DWORD GetDword(const wchar_t* name, DWORD def);
    void SetDword(const wchar_t* name, DWORD value);
    bool GetString(const wchar_t* name, wchar_t* buf, DWORD bufChars);
    void SetString(const wchar_t* name, const wchar_t* value);

    bool IsStartupEnabled();
    void ToggleStartup();
}
