#pragma once

#include "core/common.h"

namespace Config
{
    DWORD GetDword(const wchar_t* name, DWORD def);
    void SetDword(const wchar_t* name, DWORD value);

    bool IsStartupEnabled();
    void ToggleStartup();
}
