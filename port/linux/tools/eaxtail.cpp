// eaxtail (#4923): a voice-like sound through the port's dsound_openal.cpp with
// EAX as PC sets it (InitialiseEAX's calls, SetReverbAndDepth's environment and
// Room, UpdateEnvironmentWithSoundType's source Room), at a camera-relative
// position set every 7 ms with optional jitter, for OpenAL Soft's wave writer.
// Run by eaxtail.py. usage: eaxtail ENV ROOM_mB SRC_ROOM_mB X Y Z JITTER_m
// PATTERN(0 none, 1 random/frame, 2 running bob) [SECONDS]
#include <math.h>
#include <prerelease/dsound.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

extern "C" HRESULT WINAPI EAXDirectSoundCreate8(GUID *, LPDIRECTSOUND8 *out,
                                                IUnknown *);
extern "C" const GUID EAXPROPERTYID_EAX40_Context, EAXPROPERTYID_EAX40_FXSlot0,
    EAXPROPERTYID_EAX40_Source;

static const int RATE = 44100;
static short voice[RATE * 2];

static void MakeVoice(float seconds) {
  unsigned seed = 4923;
  int n = (int)(seconds * RATE);
  double phase = 0;
  for (int i = 0; i < n; i++) {
    double t = (double)i / RATE;
    // syllables of 180 ms with 80 ms gaps, a little pitch movement
    double syl = fmod(t, 0.26);
    double env = syl < 0.18 ? sin(M_PI * syl / 0.18) : 0.0;
    double f0 = 140 + 20 * sin(2 * M_PI * 3 * t);
    phase += f0 / RATE;
    phase -= floor(phase);
    double saw = 2 * phase - 1;
    seed = seed * 1664525u + 1013904223u;
    double noise = ((seed >> 8) / 8388608.0 - 1.0) * 0.2;
    double v = (saw + noise) * env * 0.25;
    if (getenv("EAXTAIL_BURST"))
      v = t < 0.05 ? ((seed >> 8) / 8388608.0 - 1.0) * 0.1
                   : 0.0; // about -20 dBFS while on
    voice[i] = (short)(v * 32767);
  }
}

static void Wait(double seconds) {
  struct timespec ts;
  ts.tv_sec = (time_t)seconds;
  ts.tv_nsec = (long)((seconds - ts.tv_sec) * 1e9);
  nanosleep(&ts, NULL);
}

int main(int argc, char **argv) {
  if (argc < 9)
    return 2;
  unsigned env = atoi(argv[1]);
  LONG room = atol(argv[2]), srcRoom = atol(argv[3]);
  float x = atof(argv[4]), y = atof(argv[5]), z = atof(argv[6]),
        jitter = atof(argv[7]);
  int pattern = atoi(argv[8]);
  float seconds = argc > 9 ? atof(argv[9]) : 1.0f;
  MakeVoice(seconds);

  LPDIRECTSOUND8 ds = NULL;
  if (FAILED(EAXDirectSoundCreate8(NULL, &ds, NULL)))
    return 1;
  ds->SetCooperativeLevel((HWND)1, DSSCL_PRIORITY);
  DSBUFFERDESC desc;
  memset(&desc, 0, sizeof(desc));
  desc.dwSize = sizeof(desc);
  desc.dwFlags = DSBCAPS_PRIMARYBUFFER | DSBCAPS_CTRL3D;
  LPDIRECTSOUNDBUFFER primary = NULL;
  LPDIRECTSOUND3DLISTENER listener = NULL;
  ds->CreateSoundBuffer(&desc, &primary, NULL);
  primary->QueryInterface(IID_IDirectSound3DListener, (void **)&listener);
  listener->SetPosition(0, 0, 0, DS3D_DEFERRED);
  listener->SetOrientation(0, 1, 0, 0, 0, -1, DS3D_DEFERRED);
  listener->SetRolloffFactor(0, DS3D_DEFERRED);
  listener->SetDopplerFactor(0, DS3D_DEFERRED);
  listener->CommitDeferredSettings();

  WAVEFORMATEX format;
  memset(&format, 0, sizeof(format));
  format.wFormatTag = WAVE_FORMAT_PCM;
  format.nChannels = 1;
  format.nSamplesPerSec = RATE;
  format.wBitsPerSample = 16;
  format.nBlockAlign = 2;
  format.nAvgBytesPerSec = RATE * 2;
  memset(&desc, 0, sizeof(desc));
  desc.dwSize = sizeof(desc);
  desc.dwFlags = DSBCAPS_LOCSOFTWARE | DSBCAPS_CTRL3D | DSBCAPS_CTRLFREQUENCY |
                 DSBCAPS_CTRLVOLUME | DSBCAPS_GLOBALFOCUS;
  desc.dwBufferBytes = (DWORD)(seconds * RATE) * 2;
  desc.lpwfxFormat = &format;
  LPDIRECTSOUNDBUFFER buffer = NULL;
  if (FAILED(ds->CreateSoundBuffer(&desc, &buffer, NULL)))
    return 1;
  void *p1, *p2;
  DWORD n1, n2;
  buffer->Lock(0, desc.dwBufferBytes, &p1, &n1, &p2, &n2, 0);
  memcpy(p1, voice, n1);
  buffer->Unlock(p1, n1, p2, n2);
  LPDIRECTSOUND3DBUFFER b3 = NULL;
  buffer->QueryInterface(IID_IDirectSound3DBuffer, (void **)&b3);
  IKsPropertySet *ps = NULL;
  if (b3->QueryInterface(IID_IKsPropertySet, (void **)&ps) == 0) {
    GUID slot = EAXPROPERTYID_EAX40_FXSlot0;
    ps->Set(EAXPROPERTYID_EAX40_Context, 2, NULL, 0, &slot, sizeof(GUID));
    ps->Set(EAXPROPERTYID_EAX40_FXSlot0, 2, NULL, 0, &env, 4);
    ps->Set(EAXPROPERTYID_EAX40_FXSlot0, 5, NULL, 0, &room, 4);
    ps->Set(EAXPROPERTYID_EAX40_Source, 7, NULL, 0, &srcRoom, 4);
    ps->Release();
    fprintf(stderr, "EAX on\n");
  } else
    fprintf(stderr, "EAX off\n");

  Wait(0.3);
  unsigned seed = 7;
  const double frame = 0.007; // ~140 fps, PC's cap
  double t = 0;
  b3->SetPosition(x, y, z, DS3D_DEFERRED);
  buffer->Play(0, 0, 0);
  for (; t < seconds + 1.6; t += frame) {
    float jx = 0, jy = 0, jz = 0;
    if (pattern == 1) {
      seed = seed * 1664525u + 1013904223u;
      jx = ((seed >> 8) / 8388608.0f - 1.0f) * jitter;
    } else if (pattern == 2) {
      // a running bob: side sway at the stride (~1.4 Hz), up/down at twice it,
      // plus a small per-frame shake
      seed = seed * 1664525u + 1013904223u;
      jx = jitter * sinf(2 * M_PI * 1.4f * t) +
           ((seed >> 8) / 8388608.0f - 1.0f) * jitter * 0.25f;
      jz = jitter * 0.5f * sinf(2 * M_PI * 2.8f * t);
    }
    b3->SetPosition(x + jx, y + jy, z + jz, DS3D_DEFERRED);
    Wait(frame);
  }
  Wait(0.1);
  return 0;
}
