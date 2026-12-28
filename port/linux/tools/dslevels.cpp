// dslevels: DirectSound's levels and panning with the game's listener (#4651, #4735).
//
// The same calls on Windows (real DirectSound, measured from the output by WASAPI loopback in this process) and on
// Linux (the port's port/linux/audio/dsound_openal.cpp on OpenAL Soft, measured from OpenAL Soft's wave writer by
// dslevels.py). The listener is CAEAudioHardware::InitialisePrimaryBuffer's (2 channels, 48000 Hz, 16 bits; at the
// origin, front +y, top -z, roll-off 0, Doppler 0); the 3D buffers are AEStaticChannel_PC's (mono 16 bits,
// DSBCAPS_LOCSOFTWARE | CTRL3D | CTRLFREQUENCY | CTRLVOLUME | GLOBALFOCUS, DS3DALG_DEFAULT); the 2D buffer is a mono
// buffer with volume and pan at 0 mB. Each case plays the same white noise (-30 dBFS RMS, a fixed seed) for 1 s, then
// 0.25 s of silence. Windows: `dslevels.exe OUT.txt` prints and writes each case's level per channel in dBFS (the
// window 0.35-0.95 s into the case) and the source's. Linux: `dslevels` plays the cases; dslevels.py measures them.
//
// Windows: i686-w64-mingw32-g++ -O2 -static -o dslevels.exe dslevels.cpp -ldsound -ldxguid -lole32 -luuid
// Linux:   see dslevels.py (built with the port's dsound.h and dsound_openal.cpp, OpenAL Soft's wave writer)
#if defined(_WIN32)
#define INITGUID
#include <windows.h>

#include <mmsystem.h>
#include <dsound.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#else
#include <prerelease/dsound.h>
#include <unistd.h>
#endif
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const int RATE = 48000;
static const int SECONDS = 2;

struct Case {
    const char *name;
    bool is3D;
    float x, y, z;
};

// the game's camera-relative positions: +y ahead, +x the camera's right (docs/linux-port.md, Audio)
static const Case CASES[] = {
    {"2d", false, 0, 0, 0},
    {"ahead-10m", true, 0, 10, 0},
    {"right-10m", true, 10, 0, 0},
    {"left-10m", true, -10, 0, 0},
    {"behind-10m", true, 0, -10, 0},
    {"right-1m", true, 1, 0, 0},
    {"ahead-100m", true, 0, 100, 0},
    {"right-45-10m", true, 7.071f, 7.071f, 0},
    // the pan law's shape (#4771): azimuths between, behind and above, and distances around the minimum distance (1 m)
    {"right-22-10m", true, 3.827f, 9.239f, 0},
    {"right-67-10m", true, 9.239f, 3.827f, 0},
    {"right-135-10m", true, 7.071f, -7.071f, 0},
    {"up-10m", true, 0, 0, -10},
    {"right-up-45-10m", true, 7.071f, 0, -7.071f},
    {"right-0.5m", true, 0.5f, 0, 0},
    {"right-1.5m", true, 1.5f, 0, 0},
    {"right-2m", true, 2, 0, 0},
    {"right-4m", true, 4, 0, 0},
    {"right-45-1m", true, 0.7071f, 0.7071f, 0},
    {"right-45-2m", true, 1.414f, 1.414f, 0},
    {"right-up-10-10m", true, 9.848f, 0, -1.736f},
    {"right-up-30-10m", true, 8.660f, 0, -5.000f},
    {"right-up-60-10m", true, 5.000f, 0, -8.660f},
    {"right-up-80-10m", true, 1.736f, 0, -9.848f},
    {"right-45-up-45-10m", true, 5, 5, -7.071f},
    {"right-up-45-2m", true, 1.414f, 0, -1.414f},
    {"right-down-45-10m", true, 7.071f, 0, 7.071f},
    {"left-2m", true, -2, 0, 0},
    {"right-135-1m", true, 0.7071f, -0.7071f, 0},
    {"at-listener", true, 0, 0, 0},
};
static const int NUM_CASES = sizeof(CASES) / sizeof(CASES[0]);

static void Sleep_ms(int ms)
{
#if defined(_WIN32)
    Sleep(ms);
#else
    usleep(ms * 1000);
#endif
}

static short g_noise[RATE * SECONDS];

static double MakeNoise()
{
    unsigned int seed = 4651;
    double sum = 0;
    // uniform noise of RMS A/sqrt(3): A = 0.0316 * sqrt(3) for -30 dBFS
    const double amplitude = 32767.0 * 0.031623 * 1.7320508;
    for (int i = 0; i < RATE * SECONDS; i++) {
        seed = seed * 1664525u + 1013904223u;
        double v = ((seed >> 8) / 8388608.0 - 1.0) * amplitude;
        g_noise[i] = (short)v;
        sum += (double)g_noise[i] * g_noise[i];
    }
    return 10.0 * log10(sum / (RATE * SECONDS) / (32768.0 * 32768.0));
}

static LPDIRECTSOUNDBUFFER MakeBuffer(LPDIRECTSOUND8 ds, bool is3D)
{
    WAVEFORMATEX format;
    memset(&format, 0, sizeof(format));
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = 1;
    format.nSamplesPerSec = RATE;
    format.wBitsPerSample = 16;
    format.nBlockAlign = 2;
    format.nAvgBytesPerSec = RATE * 2;
    DSBUFFERDESC desc;
    memset(&desc, 0, sizeof(desc));
    desc.dwSize = sizeof(desc);
    desc.dwFlags = is3D ? DSBCAPS_LOCSOFTWARE | DSBCAPS_CTRL3D | DSBCAPS_CTRLFREQUENCY | DSBCAPS_CTRLVOLUME |
                              DSBCAPS_GLOBALFOCUS
                        : DSBCAPS_LOCSOFTWARE | DSBCAPS_CTRLFREQUENCY | DSBCAPS_CTRLVOLUME | DSBCAPS_GLOBALFOCUS
#if defined(_WIN32)
                              | DSBCAPS_CTRLPAN  // the port's DirectSound has no pan (the game sets none)
#endif
        ;
    desc.dwBufferBytes = sizeof(g_noise);
    desc.lpwfxFormat = &format;
    desc.guid3DAlgorithm = DS3DALG_DEFAULT;
    LPDIRECTSOUNDBUFFER buffer = NULL;
    if (FAILED(ds->CreateSoundBuffer(&desc, &buffer, NULL)) || !buffer)
        return NULL;
    void *p1, *p2;
    DWORD n1, n2;
    if (SUCCEEDED(buffer->Lock(0, sizeof(g_noise), &p1, &n1, &p2, &n2, 0))) {
        memcpy(p1, g_noise, n1);
        if (p2)
            memcpy(p2, (char *)g_noise + n1, n2);
        buffer->Unlock(p1, n1, p2, n2);
    }
    return buffer;
}

#if defined(_WIN32)
// WASAPI loopback of the default output, as the speakers get it
struct Loopback {
    IAudioClient *client = NULL;
    IAudioCaptureClient *capture = NULL;
    int channels = 0;
    bool isFloat = true;
    int bits = 32;

    bool Start(FILE *log)
    {
        IMMDeviceEnumerator *enumerator = NULL;
        IMMDevice *device = NULL;
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), NULL, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator),
                                    (void **)&enumerator)) ||
            FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device)) ||
            FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, NULL, (void **)&client)))
            return false;
        WAVEFORMATEX *mix = NULL;
        client->GetMixFormat(&mix);
        channels = mix->nChannels;
        bits = mix->wBitsPerSample;
        isFloat = mix->wFormatTag == WAVE_FORMAT_IEEE_FLOAT ||
                  (mix->wFormatTag == WAVE_FORMAT_EXTENSIBLE &&
                   ((WAVEFORMATEXTENSIBLE *)mix)->SubFormat.Data1 == 3);  // KSDATAFORMAT_SUBTYPE_IEEE_FLOAT
        fprintf(log, "loopback: %d channels, %lu Hz, %d bits %s\n", channels, (unsigned long)mix->nSamplesPerSec, bits,
                isFloat ? "float" : "integer");
        if (FAILED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK, 10000000, 0, mix, NULL)) ||
            FAILED(client->GetService(__uuidof(IAudioCaptureClient), (void **)&capture)) || FAILED(client->Start()))
            return false;
        return true;
    }

    // sums of squares per channel (L, R) of what arrives in ms milliseconds; frames counted
    void Measure(int ms, double sums[2], long long &frames, bool keep)
    {
        DWORD end = GetTickCount() + ms;
        while ((int)(end - GetTickCount()) > 0) {
            UINT32 packet = 0;
            capture->GetNextPacketSize(&packet);
            while (packet) {
                BYTE *data;
                UINT32 n;
                DWORD flags;
                if (FAILED(capture->GetBuffer(&data, &n, &flags, NULL, NULL)))
                    break;
                if (keep && !(flags & AUDCLNT_BUFFERFLAGS_SILENT)) {
                    for (UINT32 i = 0; i < n; i++)
                        for (int c = 0; c < 2 && c < channels; c++) {
                            double v = isFloat ? ((float *)data)[i * channels + c]
                                               : ((short *)data)[i * channels + c] / 32768.0;
                            sums[c] += v * v;
                        }
                }
                if (keep)
                    frames += n;
                capture->ReleaseBuffer(n);
                capture->GetNextPacketSize(&packet);
            }
            Sleep(5);
        }
    }
};
#endif

int main(int argc, char **argv)
{
    FILE *log = stdout;
#if defined(_WIN32)
    FILE *out = argc > 1 ? fopen(argv[1], "w") : NULL;
    if (out)
        log = out;
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    WNDCLASSA wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "dslevels";
    RegisterClassA(&wc);
    HWND window = CreateWindowA("dslevels", "dslevels", WS_OVERLAPPED, 0, 0, 10, 10, NULL, NULL, wc.hInstance, NULL);
#else
    HWND window = (HWND)1;
#endif
    double source = MakeNoise();
    fprintf(log, "source: %.2f dBFS RMS\n", source);

    LPDIRECTSOUND8 ds = NULL;
    if (FAILED(DirectSoundCreate8(NULL, &ds, NULL)) || FAILED(ds->SetCooperativeLevel(window, DSSCL_PRIORITY))) {
        fprintf(log, "DirectSoundCreate8 failed\n");
        return 1;
    }
    DSCAPS caps;
    memset(&caps, 0, sizeof(caps));
    caps.dwSize = sizeof(caps);
    ds->GetCaps(&caps);
    DWORD speakers = 0;
    ds->GetSpeakerConfig(&speakers);
    fprintf(log, "free hardware 3D buffers %lu, speaker config 0x%lx\n", (unsigned long)caps.dwFreeHw3DAllBuffers,
            (unsigned long)speakers);

    // InitialisePrimaryBuffer's listener
    DSBUFFERDESC desc;
    memset(&desc, 0, sizeof(desc));
    desc.dwSize = sizeof(desc);
    desc.dwFlags = DSBCAPS_PRIMARYBUFFER | DSBCAPS_CTRL3D;
    LPDIRECTSOUNDBUFFER primary = NULL;
    LPDIRECTSOUND3DLISTENER listener = NULL;
    if (FAILED(ds->CreateSoundBuffer(&desc, &primary, NULL))) {
        fprintf(log, "no primary buffer\n");
        return 1;
    }
    WAVEFORMATEX format;
    memset(&format, 0, sizeof(format));
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = 2;
    format.nSamplesPerSec = 48000;
    format.wBitsPerSample = 16;
    format.nBlockAlign = 4;
    format.nAvgBytesPerSec = 48000 * 4;
    primary->SetFormat(&format);
    primary->QueryInterface(IID_IDirectSound3DListener, (void **)&listener);
    listener->SetPosition(0.0f, 0.0f, 0.0f, DS3D_DEFERRED);
    listener->SetOrientation(0.0f, 1.0f, 0.0f, 0.0f, 0.0f, -1.0f, DS3D_DEFERRED);
    listener->SetRolloffFactor(0.0f, DS3D_DEFERRED);
    listener->SetDopplerFactor(0.0f, DS3D_DEFERRED);
    listener->CommitDeferredSettings();

#if defined(_WIN32)
    Loopback loop;
    if (!loop.Start(log)) {
        fprintf(log, "no loopback capture\n");
        return 1;
    }
    fprintf(log, "case L_dBFS R_dBFS L_rel R_rel frames\n");
#endif
    for (int i = 0; i < NUM_CASES; i++) {
        const Case &c = CASES[i];
        LPDIRECTSOUNDBUFFER buffer = MakeBuffer(ds, c.is3D);
        if (!buffer) {
            fprintf(log, "%s: no buffer\n", c.name);
            continue;
        }
        buffer->SetVolume(0);
        LPDIRECTSOUND3DBUFFER b3d = NULL;
        if (c.is3D && SUCCEEDED(buffer->QueryInterface(IID_IDirectSound3DBuffer, (void **)&b3d)) && b3d) {
            b3d->SetPosition(c.x, c.y, c.z, DS3D_DEFERRED);
            listener->CommitDeferredSettings();
        }
#if defined(_WIN32)
        else if (!c.is3D)
            buffer->SetPan(0);
#endif
        buffer->Play(0, 0, DSBPLAY_LOOPING);
#if defined(_WIN32)
        double sums[2] = {0, 0};
        long long frames = 0;
        loop.Measure(350, sums, frames, false);
        loop.Measure(600, sums, frames, true);
        loop.Measure(50, sums, frames, false);
        double l = frames ? 10.0 * log10(sums[0] / frames + 1e-20) : -999;
        double r = frames ? 10.0 * log10(sums[1] / frames + 1e-20) : -999;
        fprintf(log, "%s %.2f %.2f %.2f %.2f %lld\n", c.name, l, r, l - source, r - source, frames);
#else
        Sleep_ms(1000);
#endif
        buffer->Stop();
        if (b3d)
            b3d->Release();
        buffer->Release();
        Sleep_ms(250);
    }
    if (listener)
        listener->Release();
    primary->Release();
    ds->Release();
#if defined(_WIN32)
    if (out)
        fclose(out);
#endif
    return 0;
}
