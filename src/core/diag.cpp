#include "core/diag.h"

#define PSAPI_VERSION 2
#include <psapi.h>
#include <cstdarg>
#include <cstdio>
#include <cwchar>

namespace Diag
{
    wchar_t g_dir[MAX_PATH] = {};
    bool g_enabled = false;
    bool g_forceRun = false;
    bool g_forceLively = false;
    int g_skip = 0;

    void BuildPath(wchar_t* out, size_t count, const wchar_t* filename)
    {
        swprintf(out, count, L"%ls%ls", g_dir, filename);
    }

    bool HasFlagFile(const wchar_t* filename)
    {
        wchar_t path[MAX_PATH];
        BuildPath(path, MAX_PATH, filename);
        return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES;
    }

    void Init(float& renderK)
    {
        GetModuleFileNameW(nullptr, g_dir, MAX_PATH);
        if (wchar_t* s = wcsrchr(g_dir, L'\\')) s[1] = 0;

        g_enabled = HasFlagFile(L"AetherMesh.diag");
        g_forceRun = g_enabled && HasFlagFile(L"AetherMesh.forcerun");
        g_forceLively = g_enabled && HasFlagFile(L"AetherMesh.lively");
        if (g_enabled && HasFlagFile(L"AetherMesh.half"))
            renderK = 0.5f;
    }

    bool ReadSceneOverride(int& sceneIdx, int& skipMask)
    {
        if (!g_enabled) return false;
        wchar_t path[MAX_PATH];
        BuildPath(path, MAX_PATH, L"AetherMesh.scene");
        FILE* f = _wfopen(path, L"r");
        if (!f) return false;
        bool ok = false;
        int v = 0;
        if (fscanf(f, "%d", &v) == 1) { sceneIdx = v; ok = true; }
        if (fscanf(f, "%d", &v) == 1) skipMask = v;
        fclose(f);
        return ok;
    }

    void Log(const wchar_t* fmt, ...)
    {
        if (!g_enabled) return;
        wchar_t w[2048];
        va_list ap;
        va_start(ap, fmt);
        vswprintf(w, 2048, fmt, ap);
        va_end(ap);

        char u[4096];
        int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, u, sizeof(u), nullptr, nullptr);
        wchar_t path[MAX_PATH];
        BuildPath(path, MAX_PATH, L"AetherMesh.log");
        FILE* f = _wfopen(path, L"ab");
        if (!f) return;

        SYSTEMTIME st;
        GetLocalTime(&st);
        fprintf(f, "%02d:%02d:%02d.%03d  %s\r\n", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, n > 0 ? u : "");
        fclose(f);
    }

    void LogMem(const wchar_t* label)
    {
        if (!g_enabled) return;
        PROCESS_MEMORY_COUNTERS_EX pm = {};
        pm.cb = sizeof(pm);
        GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pm), sizeof(pm));
        Log(L"bellek [%ls]: çalışma kümesi %.1f MB, özel %.1f MB",
            label, pm.WorkingSetSize / 1048576.0, pm.PrivateUsage / 1048576.0);
    }

    double Now()
    {
        static LARGE_INTEGER freq = {};
        if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
        LARGE_INTEGER counter;
        QueryPerformanceCounter(&counter);
        return static_cast<double>(counter.QuadPart) / static_cast<double>(freq.QuadPart);
    }
}
