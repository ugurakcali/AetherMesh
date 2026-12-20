#pragma once

#include "core/common.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

struct IniEntry
{
    std::string key;   // lowercase normalized key
    std::string value; // raw trimmed value
};

class IniConfig
{
public:
    void SetPath(const std::wstring& path);
    const std::wstring& Path() const { return path_; }

    bool Load();
    bool ReloadIfChanged();
    bool Save() const;

    const std::vector<IniEntry>& Entries() const { return entries_; }
    void SetRaw(const std::string& key, const std::string& value);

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
    std::vector<IniEntry> entries_;
    std::vector<std::string> comments_; // header comment lines preserved on Save
    std::unordered_map<std::string, size_t> index_;
};
