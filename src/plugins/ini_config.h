#pragma once

#include "core/common.h"

#include <cstdint>
#include <string>
#include <unordered_map>

class IniConfig
{
public:
    void SetPath(const std::wstring& path);
    bool Load();
    bool ReloadIfChanged();

    float GetFloat(const char* key, float def) const;
    int GetInt(const char* key, int def) const;
    uint32_t GetHex(const char* key, uint32_t def) const;
    int GetBool(const char* key, int def) const;

private:
    static std::string NormalizeKey(const char* key);
    static std::string Trim(const std::string& s);
    bool QueryFileTime(FILETIME& out, bool& exists) const;

    std::wstring path_;
    FILETIME mtime_ = {};
    bool exists_ = false;
    std::unordered_map<std::string, std::string> values_;
};
