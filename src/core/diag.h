#pragma once

#include "core/common.h"

namespace Diag
{
    extern wchar_t g_dir[MAX_PATH];
    extern bool g_enabled;
    extern bool g_forceRun;    // tanı: AetherMesh.forcerun dosyası varsa örtülüyken de çizer
    extern bool g_forceLively; // tanı: ölçümde hep 60 fps (en kötü durum)
    extern int g_skip;         // tanı: bölüm bölüm maliyet ölçümü için atlanacak parçalar (bit maskesi)

    void Init(float& renderK);
    bool ReadSceneOverride(int& sceneIdx, int& skipMask);
    bool HasFlagFile(const wchar_t* filename);
    void BuildPath(wchar_t* out, size_t count, const wchar_t* filename);

    void Log(const wchar_t* fmt, ...);
    void LogMem(const wchar_t* label);
    double Now();
}
