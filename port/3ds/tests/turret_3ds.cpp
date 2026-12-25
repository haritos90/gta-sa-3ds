#include "gyro_3ds.h"
#include "special_stick_3ds.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

// What the game's lines read: the stick, the time step, the view, and the speeds of the guns.
#define PAD_STICK_RANGE 128.0f

struct CPad {
    int stickX;
    int stickY;
    bool DisablePlayerControls;
    int GetCarGunLeftRight() const
    {
        return DisablePlayerControls ? 0 : stickX;
    }
    int GetCarGunUpDown() const
    {
        return DisablePlayerControls ? 0 : stickY;
    }
    static CPad *GetPad(int);
};

struct CTimer {
    static float ms_fTimeStep;
    static unsigned m_FrameCounter;
    static float GetTimeStep()
    {
        return ms_fTimeStep;
    }
};

struct Camera {
    struct {
        int Mode;
    } Cams[3];
    int ActiveCam;
};

CPad pad;
Camera TheCamera;
float CTimer::ms_fTimeStep;
unsigned CTimer::m_FrameCounter;

CPad *CPad::GetPad(int)
{
    return &pad;
}

namespace {

const float TANK_ROTATE_RATE = 0.015f;
const float TANK_ELEVATE_RATE = 0.005f;
const float PLAYER_FIRETRUCK_ROTATE_RATE = 0.05f;
const float PLAYER_FIRETRUCK_ELEVATE_RATE = 0.02f;

int failures;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);                                       \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

struct Gun {
    float GunOrientation;
    float GunElevation;
    void StepPort(bool tank);
    void StepOriginal(bool tank);
};

#define PLATFORM_3DS
void Gun::StepPort(bool tank)
{
    const CPad *pPad = &pad;
    if (tank) {
#include "tank_step.inc"
    } else {
#include "water_cannon_step.inc"
    }
}

#undef PLATFORM_3DS
void Gun::StepOriginal(bool tank)
{
    const CPad *pPad = &pad;
    if (tank) {
#include "tank_step.inc"
    } else {
#include "water_cannon_step.inc"
    }
}

PortGyroHostBackend backend;

// Let the console turn left and up by the given sensor counts during a frame.
void SampleTurn(int left, int up)
{
    for (int i = 0; i < 4; i++) {
        PortGyroRingHeader *ring = &backend.ring;
        ring->index = (ring->index + 1) % PORT_GYRO_RING_SIZE;
        if (ring->index == 0) {
            ring->previousTick = ring->tick;
            ring->tick += (unsigned long long)(PORT_GYRO_RING_SIZE * 268111856.0 / 101.0);
        }
        short *entry = backend.ringEntries[ring->index];
        entry[0] = (short)-up;
        entry[1] = (short)(left / 2);
        entry[2] = (short)(left * 0.8660254f);
    }
    PortGyroSample();
}

void Start(int mode, int sensitivity)
{
    memset(&backend, 0, sizeof(backend));
    backend.rawToDpsCoeff = 10.0f;
    backend.hwAccelZ = -512;
    backend.ring.tick = 1000000000ull;
    PortGyroHostResetForTest(&backend);
    PortGyroSetMode(mode);
    PortGyroSetSensitivity(sensitivity);
    PortGyroSyncActive(true);
    memset(&pad, 0, sizeof(pad));
    memset(&TheCamera, 0, sizeof(TheCamera));
    TheCamera.Cams[0].Mode = 16;
    CTimer::ms_fTimeStep = 2.0f;
    for (int i = 0; i < PORT_GYRO_SETTLE_FRAMES; i++)
        SampleTurn(0, 0);
}

// The stick turns either gun as far as the original lines do, whatever the camera sensitivities are.
void TestStick()
{
    const int percents[3] = {25, 100, 300};
    const int sticks[7] = {-128, -101, -7, 0, 33, 90, 128};
    const float steps[4] = {0.8f, 1.0f, 1.6666f, 2.9f};
    for (int tank = 0; tank < 2; tank++)
        for (int mode = PORT_GYRO_OFF; mode <= PORT_GYRO_ON_FOOT; mode++)
            for (int percent = 0; percent < 9; percent++) {
                Start(mode, PORT_GYRO_SENS_DEFAULT);
                Port3dsSetCameraSensitivity(percents[percent / 3], percents[percent % 3]);
                Gun port = {0.0f, 0.0f};
                Gun original = {0.0f, 0.0f};
                for (int i = 0; i < 7 * 7 * 4; i++) {
                    pad.stickX = sticks[i % 7];
                    pad.stickY = sticks[i / 7 % 7];
                    CTimer::ms_fTimeStep = steps[i / 49];
                    CTimer::m_FrameCounter++;
                    SampleTurn(0, 0);
                    port.StepPort(tank != 0);
                    original.StepOriginal(tank != 0);
                    if (port.GunOrientation != original.GunOrientation || port.GunElevation != original.GunElevation)
                        break;
                }
                CHECK(port.GunOrientation == original.GunOrientation && port.GunElevation == original.GunElevation);
            }
    Port3dsSetCameraSensitivity(100, 100);
}

// The console turns either gun no faster than a full stick, alone and with the stick, and by its whole turn.
void TestConsole()
{
    const int percents[3] = {25, 100, 300};
    for (int run = 0; run < 24; run++) {
        const bool tank = run % 2 != 0;
        const bool sideways = run / 2 % 2 != 0;
        const bool stick = run / 4 % 2 != 0;
        const int percent = percents[run / 8];
        Start(PORT_GYRO_FOOT_AND_TURRETS, percent);
        Gun port = {0.0f, 0.0f};
        Gun fastest = {0.0f, 0.0f};
        Gun full = {0.0f, 0.0f};
        pad.stickX = -128;
        pad.stickY = 128;
        full.StepOriginal(tank);
        for (int frame = 0; frame < 700; frame++) {
            const bool turning = frame < 6;
            pad.stickX = stick && turning ? -128 : 0;
            pad.stickY = stick && turning ? 128 : 0;
            CTimer::m_FrameCounter++;
            SampleTurn(turning && sideways ? 1250 : 0, turning && !sideways ? 1250 : 0);
            const Gun before = port;
            port.GunOrientation = 0.0f;
            port.GunElevation = 0.0f;
            port.StepPort(tank);
            if (port.GunOrientation > fastest.GunOrientation)
                fastest.GunOrientation = port.GunOrientation;
            if (port.GunElevation > fastest.GunElevation)
                fastest.GunElevation = port.GunElevation;
            port.GunOrientation += before.GunOrientation;
            port.GunElevation += before.GunElevation;
        }
        CHECK(fastest.GunOrientation <= full.GunOrientation && fastest.GunElevation <= full.GunElevation);
        // 24 samples at 125 degrees per second, and six frames of the stick.
        const float turned = 125.0f * 24.0f * PORT_GYRO_DEFAULT_PERIOD * 3.14159265f / 180.0f * percent / 50.0f;
        const float left = (sideways ? turned : 0.0f) + (stick ? 6.0f * full.GunOrientation : 0.0f);
        const float up = (sideways ? 0.0f : turned) + (stick ? 6.0f * full.GunElevation : 0.0f);
        CHECK(fabsf(port.GunOrientation - left) < 0.01f && fabsf(port.GunElevation - up) < 0.01f);
    }
}

// A held stick never sees the gun turn the other way, whatever the console did before or does meanwhile.
void TestAgainstConsole()
{
    const int percents[3] = {25, 100, 300};
    const int sticks[2] = {7, 128};
    for (int run = 0; run < 48; run++) {
        const bool tank = run % 2 != 0;
        const bool sideways = run / 2 % 2 != 0;
        const bool meanwhile = run / 4 % 2 != 0;
        const int stick = sticks[run / 8 % 2];
        Start(PORT_GYRO_FOOT_AND_TURRETS, percents[run / 16]);
        Gun port = {0.0f, 0.0f};
        // The console turns left or up faster than either gun.
        for (int frame = 0; frame < 6; frame++) {
            CTimer::m_FrameCounter++;
            SampleTurn(sideways ? 1250 : 0, sideways ? 0 : 1250);
            port.StepPort(tank);
        }
        CHECK(sideways ? port.GunOrientation > 0.0f : port.GunElevation > 0.0f);
        pad.stickX = sideways ? stick : 0;
        pad.stickY = sideways ? 0 : -stick;
        bool obeys = true;
        for (int frame = 0; frame < 60; frame++) {
            CTimer::m_FrameCounter++;
            SampleTurn(meanwhile && sideways ? 1250 : 0, meanwhile && !sideways ? 1250 : 0);
            Gun step = {0.0f, 0.0f};
            Gun original = {0.0f, 0.0f};
            step.StepPort(tank);
            original.StepOriginal(tank);
            if ((sideways ? step.GunOrientation : step.GunElevation) > 0.0f)
                obeys = false;
            if (!meanwhile && (step.GunOrientation != original.GunOrientation ||
                               step.GunElevation != original.GunElevation))
                obeys = false;
        }
        CHECK(obeys);
        // Nothing of the turn comes back once the stick is let go.
        pad.stickX = pad.stickY = 0;
        CTimer::m_FrameCounter++;
        SampleTurn(0, 0);
        Gun rest = {0.0f, 0.0f};
        rest.StepPort(tank);
        CHECK(rest.GunOrientation == 0.0f && rest.GunElevation == 0.0f);
    }
}

}  // namespace

int main()
{
    TestStick();
    TestConsole();
    TestAgainstConsole();
    if (failures == 0)
        printf("turret: all checks passed\n");
    return failures == 0 ? 0 : 1;
}
