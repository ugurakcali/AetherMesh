#pragma once

namespace Audio
{
    constexpr int Bands = 28;
    constexpr int NFFT = 1024;

    void StartThread();
    void SetPaused(bool paused);
    void Stop();
    bool Read(float* dst);
}
