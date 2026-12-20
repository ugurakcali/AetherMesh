#include "plugins/ini_config.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>

std::string IniConfig::NormalizeKey(const char* key)
{
    std::string out;
    if (!key) return out;
    for (const char* p = key; *p; ++p)
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(*p))));
    return out;
}

std::string IniConfig::Trim(const std::string& s)
{
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) a++;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) b--;
    return s.substr(a, b - a);
}

void IniConfig::SetPath(const std::wstring& path)
{
    path_ = path;
    mtime_ = {};
    exists_ = false;
    entries_.clear();
    comments_.clear();
    index_.clear();
}

bool IniConfig::QueryFileTime(FILETIME& out, bool& exists) const
{
    out = {};
    exists = false;
    if (path_.empty()) return false;
    WIN32_FILE_ATTRIBUTE_DATA fad = {};
    if (!GetFileAttributesExW(path_.c_str(), GetFileExInfoStandard, &fad))
        return true;
    exists = true;
    out = fad.ftLastWriteTime;
    return true;
}

bool IniConfig::Load()
{
    entries_.clear();
    comments_.clear();
    index_.clear();
    QueryFileTime(mtime_, exists_);
    if (!exists_) return false;

    FILE* f = _wfopen(path_.c_str(), L"rb");
    if (!f) return false;

    char line[1024];
    bool firstLine = true;
    bool seenEntry = false;
    while (fgets(line, sizeof(line), f))
    {
        const char* p = line;
        if (firstLine)
        {
            firstLine = false;
            if (static_cast<unsigned char>(p[0]) == 0xEF &&
                static_cast<unsigned char>(p[1]) == 0xBB &&
                static_cast<unsigned char>(p[2]) == 0xBF)
            {
                p += 3;
            }
        }
        std::string s = Trim(p);
        if (s.empty())
        {
            if (!seenEntry && !comments_.empty()) comments_.push_back("");
            continue;
        }
        if (s[0] == '#' || s[0] == ';')
        {
            if (!seenEntry) comments_.push_back(s);
            continue;
        }
        if (s[0] == '[') continue;

        size_t eq = s.find('=');
        if (eq == std::string::npos) continue;

        std::string k = NormalizeKey(Trim(s.substr(0, eq)).c_str());
        std::string v = Trim(s.substr(eq + 1));
        size_t cpos = v.find_first_of("#;");
        if (cpos != std::string::npos && cpos > 0)
            v = Trim(v.substr(0, cpos));

        if (!k.empty())
        {
            seenEntry = true;
            auto it = index_.find(k);
            if (it != index_.end())
            {
                entries_[it->second].value = v;
            }
            else
            {
                index_[k] = entries_.size();
                entries_.push_back({ k, v });
            }
        }
    }
    fclose(f);
    return true;
}

bool IniConfig::ReloadIfChanged()
{
    FILETIME ft = {};
    bool ex = false;
    if (!QueryFileTime(ft, ex)) return false;

    bool changed = (ex != exists_) ||
                   (ex && (ft.dwLowDateTime != mtime_.dwLowDateTime || ft.dwHighDateTime != mtime_.dwHighDateTime));
    if (!changed) return false;

    Load();
    return true;
}

void IniConfig::SetRaw(const std::string& key, const std::string& value)
{
    std::string k = NormalizeKey(key.c_str());
    auto it = index_.find(k);
    if (it != index_.end())
    {
        entries_[it->second].value = value;
    }
    else
    {
        index_[k] = entries_.size();
        entries_.push_back({ k, value });
    }
}

bool IniConfig::Save() const
{
    if (path_.empty()) return false;
    FILE* f = _wfopen(path_.c_str(), L"wb");
    if (!f) return false;

    for (const auto& c : comments_)
        fprintf(f, "%s\r\n", c.c_str());
    if (!comments_.empty() && !comments_.back().empty())
        fprintf(f, "\r\n");

    for (const auto& e : entries_)
        fprintf(f, "%s = %s\r\n", e.key.c_str(), e.value.c_str());

    fclose(f);
    return true;
}

float IniConfig::GetFloat(const char* key, float def) const
{
    auto it = index_.find(NormalizeKey(key));
    if (it == index_.end()) return def;
    const std::string& val = entries_[it->second].value;
    if (val.empty()) return def;
    char* end = nullptr;
    float v = strtof(val.c_str(), &end);
    return (end && end != val.c_str()) ? v : def;
}

int IniConfig::GetInt(const char* key, int def) const
{
    auto it = index_.find(NormalizeKey(key));
    if (it == index_.end()) return def;
    const std::string& val = entries_[it->second].value;
    if (val.empty()) return def;
    char* end = nullptr;
    long v = strtol(val.c_str(), &end, 10);
    return (end && end != val.c_str()) ? static_cast<int>(v) : def;
}

uint32_t IniConfig::GetHex(const char* key, uint32_t def) const
{
    auto it = index_.find(NormalizeKey(key));
    if (it == index_.end()) return def;
    const std::string& val = entries_[it->second].value;
    if (val.empty()) return def;
    const char* s = val.c_str();
    if (s[0] == '#') s++;
    else if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    char* end = nullptr;
    unsigned long v = strtoul(s, &end, 16);
    return (end && end != s) ? static_cast<uint32_t>(v) : def;
}

int IniConfig::GetBool(const char* key, int def) const
{
    auto it = index_.find(NormalizeKey(key));
    if (it == index_.end()) return def;
    std::string v = NormalizeKey(entries_[it->second].value.c_str());
    if (v == "1" || v == "true" || v == "yes" || v == "on" || v == "evet") return 1;
    if (v == "0" || v == "false" || v == "no" || v == "off" || v == "hayir") return 0;
    return def;
}
