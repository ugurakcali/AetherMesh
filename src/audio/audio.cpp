#include "audio/audio.h"
#include "core/common.h"
#include "core/diag.h"

#include <mmdeviceapi.h>
#include <audioclient.h>
#include <cmath>
#include <cstring>
#include <cwchar>

namespace Audio
{
    namespace
    {
        constexpr CLSID CLSID_Enum = { 0xBCDE0395, 0xE52F, 0x467C, { 0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E } };
        constexpr IID IID_Enum     = { 0xA95664D2, 0x9614, 0x4F35, { 0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6 } };
        constexpr IID IID_Client   = { 0x1CB9AD4C, 0xDBFA, 0x4C32, { 0xB1, 0x78, 0xC2, 0xF5, 0x68, 0xA7, 0x03, 0xB2 } };
        constexpr IID IID_Capture  = { 0xC8ADBD64, 0xE71E, 0x48A0, { 0xA4, 0xDE, 0x18, 0x5C, 0x39, 0x5C, 0xD3, 0x17 } };

        SRWLOCK lk = SRWLOCK_INIT;
        float shared[Bands] = {};
        double sharedRms = 0;
        DWORD lastSound = 0;
        volatile LONG paused = 0;
        volatile LONG running = 1;

        float ring[4096] = {};
        int ringPos = 0;
        int newSamples = 0;
        double re[NFFT], im[NFFT], hann[NFFT];

        void FFT()
        {
            constexpr int n = NFFT;
            for (int i = 1, j = 0; i < n; i++)
            {
                int bit = n >> 1;
                for (; j & bit; bit >>= 1) j ^= bit;
                j ^= bit;
                if (i < j)
                {
                    double t = re[i]; re[i] = re[j]; re[j] = t;
                    t = im[i]; im[i] = im[j]; im[j] = t;
                }
            }
            for (int len = 2; len <= n; len <<= 1)
            {
                double ang = -2.0 * M_PI / len;
                double wr = cos(ang), wi = sin(ang);
                int half = len >> 1;
                for (int i = 0; i < n; i += len)
                {
                    double cr = 1.0, ci = 0.0;
                    for (int k = 0; k < half; k++)
                    {
                        int a = i + k, b = a + half;
                        double xr = re[b] * cr - im[b] * ci;
                        double xi = re[b] * ci + im[b] * cr;
                        re[b] = re[a] - xr;
                        im[b] = im[a] - xi;
                        re[a] += xr;
                        im[a] += xi;
                        double ncr = cr * wr - ci * wi;
                        ci = cr * wi + ci * wr;
                        cr = ncr;
                    }
                }
            }
        }

        void Analyze(int rate)
        {
            int start = (ringPos - NFFT) & 4095;
            double sumsq = 0;
            for (int i = 0; i < NFFT; i++)
            {
                double s = ring[(start + i) & 4095];
                sumsq += s * s;
                re[i] = s * hann[i];
                im[i] = 0;
            }
            FFT();

            float tmp[Bands];
            for (int b = 0; b < Bands; b++)
            {
                double f0 = 40.0 * pow(400.0, b / static_cast<double>(Bands));
                double f1 = 40.0 * pow(400.0, (b + 1) / static_cast<double>(Bands));
                int i0 = static_cast<int>(f0 * NFFT / rate);
                if (i0 < 1) i0 = 1;
                int i1 = static_cast<int>(f1 * NFFT / rate);
                if (i1 > NFFT / 2 - 1) i1 = NFFT / 2 - 1;
                if (i1 < i0) i1 = i0;

                double m = 0;
                for (int k = i0; k <= i1; k++)
                {
                    double mag = sqrt(re[k] * re[k] + im[k] * im[k]);
                    if (mag > m) m = mag;
                }
                double db = 20.0 * log10(m * 4.0 / NFFT + 1e-9) + b * 0.35;
                tmp[b] = Clampf(static_cast<float>((db + 66.0) / 54.0), 0.f, 1.f);
            }

            double rms = sqrt(sumsq / NFFT);
            AcquireSRWLockExclusive(&lk);
            memcpy(shared, tmp, sizeof(tmp));
            sharedRms = rms;
            if (rms > 0.0025) lastSound = GetTickCount();
            ReleaseSRWLockExclusive(&lk);
        }

        void Session()
        {
            IMMDeviceEnumerator* en = nullptr;
            IMMDevice* dev = nullptr;
            IAudioClient* cl = nullptr;
            IAudioCaptureClient* cap = nullptr;
            WAVEFORMATEX* fmt = nullptr;
            LPWSTR id = nullptr;

            do
            {
                if (FAILED(CoCreateInstance(CLSID_Enum, nullptr, CLSCTX_ALL, IID_Enum, reinterpret_cast<void**>(&en)))) break;
                if (FAILED(en->GetDefaultAudioEndpoint(eRender, eMultimedia, &dev))) break;
                dev->GetId(&id);
                if (FAILED(dev->Activate(IID_Client, CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&cl)))) break;
                if (FAILED(cl->GetMixFormat(&fmt))) break;

                int ch = fmt->nChannels;
                int rate = static_cast<int>(fmt->nSamplesPerSec);
                int bits = fmt->wBitsPerSample;
                bool isFloat = fmt->wFormatTag == 3 ||
                    (fmt->wFormatTag == 0xFFFE && *reinterpret_cast<DWORD*>(reinterpret_cast<BYTE*>(fmt) + 24) == 3);
                Diag::Log(L"ses: %d Hz, %d kanal, %d bit, float=%d", rate, ch, bits, static_cast<int>(isFloat));
                if (!isFloat && bits != 16) break;

                if (FAILED(cl->Initialize(AUDCLNT_SHAREMODE_SHARED, 0x00020000 /*LOOPBACK*/, 2000000, 0, fmt, nullptr))) break;
                if (FAILED(cl->GetService(IID_Capture, reinterpret_cast<void**>(&cap)))) break;
                cl->Start();
                bool started = true;
                DWORD lastCheck = GetTickCount();

                while (running)
                {
                    if (paused)
                    {
                        if (started) { cl->Stop(); started = false; }
                        Sleep(250);
                        continue;
                    }
                    if (!started) { cl->Start(); started = true; }

                    UINT32 packet = 0;
                    if (FAILED(cap->GetNextPacketSize(&packet))) goto out;
                    while (packet > 0)
                    {
                        BYTE* data = nullptr;
                        UINT32 frames = 0;
                        DWORD flags = 0;
                        if (FAILED(cap->GetBuffer(&data, &frames, &flags, nullptr, nullptr))) goto out;
                        if (!(flags & AUDCLNT_BUFFERFLAGS_SILENT) && frames)
                        {
                            for (UINT32 f = 0; f < frames; f++)
                            {
                                float s = 0;
                                if (isFloat)
                                {
                                    const float* p = reinterpret_cast<const float*>(data) + f * ch;
                                    for (int c = 0; c < ch; c++) s += p[c];
                                }
                                else
                                {
                                    const short* p = reinterpret_cast<const short*>(data) + f * ch;
                                    for (int c = 0; c < ch; c++) s += p[c] / 32768.f;
                                }
                                ring[ringPos] = s / ch;
                                ringPos = (ringPos + 1) & 4095;
                            }
                            newSamples += static_cast<int>(frames);
                        }
                        cap->ReleaseBuffer(frames);
                        if (FAILED(cap->GetNextPacketSize(&packet))) goto out;
                    }

                    if (newSamples >= 256)
                    {
                        newSamples = 0;
                        Analyze(rate);
                    }

                    if (GetTickCount() - lastCheck > 3000)
                    {
                        lastCheck = GetTickCount();
                        IMMDevice* d2 = nullptr;
                        LPWSTR id2 = nullptr;
                        bool changed = false;
                        if (SUCCEEDED(en->GetDefaultAudioEndpoint(eRender, eMultimedia, &d2)) && SUCCEEDED(d2->GetId(&id2)))
                            changed = !id || wcscmp(id, id2) != 0;
                        if (id2) CoTaskMemFree(id2);
                        SafeRelease(d2);
                        if (changed)
                        {
                            Diag::Log(L"ses: varsayılan cihaz değişti");
                            goto out;
                        }
                    }
                    Sleep(16);
                }
            out:
                if (cl) cl->Stop();
            } while (false);

            if (fmt) CoTaskMemFree(fmt);
            if (id) CoTaskMemFree(id);
            SafeRelease(cap);
            SafeRelease(cl);
            SafeRelease(dev);
            SafeRelease(en);
        }

        DWORD WINAPI ThreadProc(void*)
        {
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            for (int i = 0; i < NFFT; i++)
                hann[i] = 0.5 - 0.5 * cos(2.0 * M_PI * i / (NFFT - 1));

            while (running)
            {
                Session();
                AcquireSRWLockExclusive(&lk);
                memset(shared, 0, sizeof(shared));
                sharedRms = 0;
                ReleaseSRWLockExclusive(&lk);
                for (int i = 0; i < 15 && running; i++) Sleep(100);
            }
            CoUninitialize();
            return 0;
        }
    }

    void StartThread()
    {
        InterlockedExchange(&running, 1);
        HANDLE th = CreateThread(nullptr, 0, ThreadProc, nullptr, 0, nullptr);
        if (th)
        {
            SetThreadPriority(th, THREAD_PRIORITY_BELOW_NORMAL);
            CloseHandle(th);
        }
    }

    void SetPaused(bool p)
    {
        InterlockedExchange(&paused, p ? 1 : 0);
    }

    void Stop()
    {
        InterlockedExchange(&running, 0);
    }

    bool Read(float* dst)
    {
        AcquireSRWLockShared(&lk);
        memcpy(dst, shared, sizeof(shared));
        bool act = sharedRms > 0.0025 && (GetTickCount() - lastSound) < 300;
        ReleaseSRWLockShared(&lk);
        return act;
    }
}
