#include "free_camera_3ds.h"
#include "ModelIds.h"

#include <math.h>
#include <stdio.h>

// What the game's lines read of a vehicle and of the cheats.
enum { STATUS_PLAYER, STATUS_PLAYER_REMOTE };
enum { VEHICLE_TYPE_CAR, VEHICLE_TYPE_MTRUCK, VEHICLE_TYPE_HELI, VEHICLE_TYPE_PLANE, VEHICLE_TYPE_BOAT,
       VEHICLE_TYPE_BIKE };
enum { WINCHTYPE_NONE, WINCHTYPE_MAGNET };
enum { HF_HYDRAULICS_INSTALLED = 131072 };

struct CCheat {
    enum { FLYINGCARS_CHEAT, FLYINGFISH_CHEAT, NUM_CHEATS };
    static bool active[NUM_CHEATS];
    static bool IsCheatActive(int cheat)
    {
        return active[cheat];
    }
};
bool CCheat::active[CCheat::NUM_CHEATS];

struct CVehicle {
    int model;
    int type;
    int baseType;
    unsigned hFlagsLocal;
    int WinchType;
    int status;
    int GetModelIndex() const
    {
        return model;
    }
    int GetVehicleType() const
    {
        return type;
    }
    int GetBaseVehicleType() const
    {
        return baseType;
    }
    int GetStatus() const
    {
        return status;
    }
    float GetHeading() const
    {
        return 0.7f;
    }
};

#include "vehicle_view.inc"

const float PI = 3.14159265f;
const float HALFPI = 0.5f * PI;

struct CVector {
    float x, y, z;
    CVector() : x(0.0f), y(0.0f), z(0.0f)
    {
    }
    CVector(float X, float Y, float Z) : x(X), y(Y), z(Z)
    {
    }
    CVector operator-(const CVector &other) const
    {
        return CVector(x - other.x, y - other.y, z - other.z);
    }
    void Normalise()
    {
        const float length = sqrtf(x * x + y * y + z * z);
        x /= length;
        y /= length;
        z /= length;
    }
};

CVector operator*(float scale, const CVector &vector)
{
    return CVector(scale * vector.x, scale * vector.y, scale * vector.z);
}

struct CMaths {
    static float Cos(float angle)
    {
        return cosf(angle);
    }
    static float Sin(float angle)
    {
        return sinf(angle);
    }
};

struct CTimer {
    static unsigned GetTimeInMilliseconds()
    {
        return 0;
    }
};

struct {
    bool m_bJustCameOutOfGarage, m_bCamDirectlyBehind, m_bCamDirectlyInFront, m_bResetOldMatrix;
} TheCamera;

// The chase view of a vehicle, as far as the game's lines that start it anew need it.
struct ChaseView {
    float Alpha, Beta, AlphaSpeed, BetaSpeed, Distance;
    bool ResetStatics, Rotating, m_bCollisionChecksOn;
    CVector Front, m_aTargetHistoryPos[4];
    unsigned m_nTargetHistoryTime[4];
    int m_nCurrentHistoryPoints;
    void StartPort(bool bFreeView, float fCamAlpha);
    void StartOriginal(float fCamAlpha);
};

namespace {

int failures;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);                                       \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

const unsigned CAR = PORT_CAMERA_VEHICLE_DRIVEN;
const unsigned TANK = PORT_CAMERA_VEHICLE_DRIVEN | PORT_CAMERA_VEHICLE_TURRET;
const unsigned TOW_TRUCK = PORT_CAMERA_VEHICLE_DRIVEN | PORT_CAMERA_VEHICLE_USES_STICK;
const unsigned AEROPLANE = PORT_CAMERA_VEHICLE_DRIVEN | PORT_CAMERA_VEHICLE_AEROPLANE;

// The row cycles automatic, free, free for turrets, and an unknown value counts as automatic.
void TestVehicleValues()
{
    CHECK(PortVehicleCameraGet() == PORT_VEHICLE_CAMERA_AUTO);
    CHECK(PORT_VEHICLE_CAMERA_AUTO == 0 && PORT_VEHICLE_CAMERA_FREE == 1 && PORT_VEHICLE_CAMERA_FREE_TURRET == 2);
    int value = PORT_VEHICLE_CAMERA_AUTO;
    for (int i = 0; i < 6; i++) {
        value = PortVehicleCameraNext(value, i % 2);
        CHECK(value == (i + 1) % PORT_VEHICLE_CAMERA_COUNT);
    }
    CHECK(PortVehicleCameraNext(PORT_VEHICLE_CAMERA_AUTO, -1) == PORT_VEHICLE_CAMERA_FREE_TURRET);
    CHECK(PortVehicleCameraNext(PORT_VEHICLE_CAMERA_FREE_TURRET, -1) == PORT_VEHICLE_CAMERA_FREE);
    CHECK(PortVehicleCameraNext(9, 1) == PORT_VEHICLE_CAMERA_FREE);
    for (int value = -2; value <= 5; value++) {
        const int expected = value == 1 || value == 2 ? value : PORT_VEHICLE_CAMERA_AUTO;
        CHECK(PortVehicleCameraSanitize(value) == expected);
        PortVehicleCameraSet(PORT_VEHICLE_CAMERA_FREE);
        PortVehicleCameraSet(value);
        CHECK(PortVehicleCameraGet() == expected);
    }
}

void TestVehicleDecision()
{
    PortVehicleCameraSet(PORT_VEHICLE_CAMERA_AUTO);
    for (unsigned traits = 0; traits < 16; traits++)
        CHECK(!PortVehicleCameraIsFree(traits));

    PortVehicleCameraSet(PORT_VEHICLE_CAMERA_FREE);
    CHECK(PortVehicleCameraIsFree(CAR));
    CHECK(PortVehicleCameraIsFree(TANK));
    CHECK(!PortVehicleCameraIsFree(TOW_TRUCK));
    CHECK(!PortVehicleCameraIsFree(AEROPLANE));
    // A passenger or a remote control keeps the automatic view.
    CHECK(!PortVehicleCameraIsFree(0));
    CHECK(!PortVehicleCameraIsFree(PORT_CAMERA_VEHICLE_TURRET));

    PortVehicleCameraSet(PORT_VEHICLE_CAMERA_FREE_TURRET);
    CHECK(!PortVehicleCameraIsFree(CAR));
    CHECK(PortVehicleCameraIsFree(TANK));
    CHECK(!PortVehicleCameraIsFree(TOW_TRUCK));
    CHECK(!PortVehicleCameraIsFree(AEROPLANE));
    CHECK(!PortVehicleCameraIsFree(PORT_CAMERA_VEHICLE_TURRET));
    PortVehicleCameraSet(PORT_VEHICLE_CAMERA_AUTO);
}

bool IsFree(int model, int type, int baseType, int winch, int status)
{
    const CVehicle vehicle = {model, type, baseType, 0, winch, status};
    return PortVehicleViewIsFree(&vehicle);
}

// Whatever flies like a plane, and a helicopter whose hook hangs on the stick, keep the automatic view.
void TestVehicles()
{
    const int car = VEHICLE_TYPE_CAR, boat = VEHICLE_TYPE_BOAT, none = WINCHTYPE_NONE, player = STATUS_PLAYER;
    PortVehicleCameraSet(PORT_VEHICLE_CAMERA_FREE);
    for (int cheats = 0; cheats < 4; cheats++) {
        CCheat::active[CCheat::FLYINGCARS_CHEAT] = (cheats & 1) != 0;
        CCheat::active[CCheat::FLYINGFISH_CHEAT] = (cheats & 2) != 0;
        CHECK(!IsFree(MODEL_SHAMAL, VEHICLE_TYPE_PLANE, car, none, player));
        CHECK(!IsFree(MODEL_SKIMMER, boat, boat, none, player));
        CHECK(!IsFree(MODEL_LEVIATHN, VEHICLE_TYPE_HELI, car, WINCHTYPE_MAGNET, player));
        CHECK(IsFree(MODEL_LEVIATHN, VEHICLE_TYPE_HELI, car, none, player));
        CHECK(IsFree(MODEL_VORTEX, VEHICLE_TYPE_PLANE, car, none, player));
        CHECK(IsFree(MODEL_NRG500, VEHICLE_TYPE_BIKE, VEHICLE_TYPE_BIKE, none, player));
        CHECK(IsFree(MODEL_ADMIRAL, car, car, none, player) == !(cheats & 1));
        CHECK(IsFree(MODEL_RHINO, car, car, none, player) == !(cheats & 1));
        CHECK(IsFree(MODEL_MONSTER, VEHICLE_TYPE_MTRUCK, car, none, player) == !(cheats & 1));
        CHECK(IsFree(MODEL_SPEEDER, boat, boat, none, player) == !(cheats & 2));
        CHECK(!IsFree(MODEL_ADMIRAL, car, car, none, STATUS_PLAYER_REMOTE));
    }
    CCheat::active[CCheat::FLYINGCARS_CHEAT] = CCheat::active[CCheat::FLYINGFISH_CHEAT] = false;
    PortVehicleCameraSet(PORT_VEHICLE_CAMERA_AUTO);
}

void TestFoot()
{
    CHECK(PortFootCameraGet() == PORT_FOOT_CAMERA_AUTO);
    CHECK(PORT_FOOT_CAMERA_AUTO == 0 && PORT_FOOT_CAMERA_FREE == 1 && PORT_FOOT_CAMERA_COUNT == 2);
    for (int value = -2; value <= 3; value++) {
        PortFootCameraSet(PORT_FOOT_CAMERA_FREE);
        PortFootCameraSet(value);
        CHECK(PortFootCameraGet() == (value == 1 ? PORT_FOOT_CAMERA_FREE : PORT_FOOT_CAMERA_AUTO));
    }
    PortFootCameraSet(PORT_FOOT_CAMERA_AUTO);
    for (unsigned moves = 0; moves < 16; moves++)
        CHECK(!PortFootCameraIsFree(moves));
    // Swimming, flying, climbing and falling under a parachute keep the automatic view.
    PortFootCameraSet(PORT_FOOT_CAMERA_FREE);
    CHECK(PortFootCameraIsFree(0));
    for (unsigned moves = 1; moves < 16; moves++)
        CHECK(!PortFootCameraIsFree(moves));
    // The two settings stay apart.
    CHECK(PortVehicleCameraGet() == PORT_VEHICLE_CAMERA_AUTO && !PortVehicleCameraIsFree(CAR));
    PortFootCameraSet(PORT_FOOT_CAMERA_AUTO);
    PortVehicleCameraSet(PORT_VEHICLE_CAMERA_FREE);
    CHECK(!PortFootCameraIsFree(0));
    PortVehicleCameraSet(PORT_VEHICLE_CAMERA_AUTO);
}

const float DEGREE = PI / 180.0f;
const float DOWN = -40.0f * DEGREE;
const float FAST = 60.0f * DEGREE;
const float SLOW = 12.0f * DEGREE;

bool Near(float a, float b)
{
    return fabsf(a - b) < 0.01f * DEGREE;
}

// Turn a view by the given angle over some frames, trembling by as much as a hand and a sensor do.
float Hold(float wanted, float highLimit, float turn, int frames)
{
    static const float tremor[6] = {0.05f, -0.08f, 0.11f, -0.02f, -0.12f, 0.06f};
    for (int frame = 0; frame < frames; frame++)
        wanted = PortFreeViewPitch(wanted, DOWN, highLimit, turn / frames + tremor[frame % 6] * DEGREE);
    return wanted;
}

// A view that the limit of a slow vehicle lowers comes back, unless the player turned it down himself.
void TestHeldPitch()
{
    const float raised = 30.0f * DEGREE;
    CHECK(Near(Hold(raised, FAST, 0.0f, 600), raised));
    // Slow with and without motion of the sensor, then fast again.
    CHECK(PortFreeViewPitch(raised, DOWN, SLOW, 0.0f) == raised);
    CHECK(Near(Hold(Hold(raised, SLOW, 0.0f, 600), FAST, 0.0f, 60), raised));
    // Turning further up neither moves the limited view nor adds to what comes back.
    CHECK(Near(Hold(raised, SLOW, 20.0f * DEGREE, 60), raised));

    // Turning down moves the view by the whole of that turn from where the limit held it.
    float wanted = Hold(raised, SLOW, -8.0f * DEGREE, 60);
    CHECK(fabsf(wanted - (SLOW - 8.0f * DEGREE)) < 0.5f * DEGREE);
    CHECK(Near(Hold(wanted, FAST, 0.0f, 60), wanted));
    // A pitch barely past the limit gives way to a turn of its own size.
    const float barely = SLOW + 0.5f * DEGREE;
    CHECK(Near(PortFreeViewPitch(barely, DOWN, SLOW, -0.6f * DEGREE), SLOW - 0.6f * DEGREE));

    // Without a limit in the way every turn counts, up to the limits themselves.
    CHECK(Near(PortFreeViewPitch(0.0f, DOWN, FAST, 5.0f * DEGREE), 5.0f * DEGREE));
    CHECK(PortFreeViewPitch(0.0f, DOWN, SLOW, 90.0f * DEGREE) == SLOW);
    CHECK(PortFreeViewPitch(0.0f, DOWN, SLOW, -90.0f * DEGREE) == DOWN);
    // The lower limit holds a pitch back in the same way.
    CHECK(Near(Hold(DOWN - 9.0f * DEGREE, FAST, 0.0f, 600), DOWN - 9.0f * DEGREE));
    CHECK(PortFreeViewPitch(DOWN - 9.0f * DEGREE, DOWN, FAST, 12.0f * DEGREE) > DOWN + 11.0f * DEGREE);
}

// The pitch that the first frame of a chase view heads for, after the camera's own tilt is taken off its trail.
float HeadsFor(const ChaseView &view, float tilt)
{
    return asinf(view.Front.z) - tilt;
}

// A free view leaves a garage with the pitch it had before, and an automatic one starts as the original does.
void TestGarageExit()
{
    const float tilts[3] = {0.055f, 0.07f, 0.085f};
    const CVehicle car = {MODEL_ADMIRAL, VEHICLE_TYPE_CAR, VEHICLE_TYPE_CAR, 0, WINCHTYPE_NONE, STATUS_PLAYER};
    CHECK(car.GetHeading() != 0.0f);
    for (int i = 0; i < 3; i++) {
        const float tilt = tilts[i];
        for (float pitch = -30.0f; pitch <= 30.0f; pitch += 7.5f) {
            ChaseView kept = {};
            kept.ResetStatics = true;
            kept.Alpha = pitch * DEGREE;
            kept.Beta = 2.0f;
            ChaseView automatic = kept, original = kept;
            TheCamera.m_bJustCameOutOfGarage = true;
            kept.StartPort(true, tilt);
            CHECK(kept.Alpha == pitch * DEGREE && kept.Beta == 2.0f);
            CHECK(Near(HeadsFor(kept, tilt), pitch * DEGREE));
            automatic.StartPort(false, tilt);
            original.StartOriginal(tilt);
            CHECK(automatic.Alpha == original.Alpha && automatic.Front.z == original.Front.z);

            // Without a garage each view starts level behind the vehicle, less the camera's tilt.
            TheCamera.m_bJustCameOutOfGarage = false;
            kept.ResetStatics = original.ResetStatics = true;
            kept.StartPort(true, tilt);
            original.StartOriginal(tilt);
            CHECK(kept.Alpha == -tilt && kept.Alpha == original.Alpha && kept.Beta == original.Beta);
            CHECK(kept.Front.z == original.Front.z && Near(HeadsFor(kept, tilt), -tilt));
        }
    }
}

}  // namespace

#define PLATFORM_3DS
void ChaseView::StartPort(bool bFreeView, float fCamAlpha)
{
    const CVehicle vehicle = {}, *const pVehicle = &vehicle;
    const bool bScriptSetAngles = false;
    const CVector vecTargetCoords;
    const float fFollowDist = 6.0f, fCamDistance = 5.0f;
    (void)bFreeView;
#include "vehicle_start.inc"
}

#undef PLATFORM_3DS
void ChaseView::StartOriginal(float fCamAlpha)
{
    const CVehicle vehicle = {}, *const pVehicle = &vehicle;
    const bool bScriptSetAngles = false;
    const CVector vecTargetCoords;
    const float fFollowDist = 6.0f, fCamDistance = 5.0f;
#include "vehicle_start.inc"
}

int main()
{
    TestVehicleValues();
    TestVehicleDecision();
    TestVehicles();
    TestFoot();
    TestHeldPitch();
    TestGarageExit();
    if (failures == 0)
        printf("free camera: all checks passed\n");
    return failures == 0 ? 0 : 1;
}
