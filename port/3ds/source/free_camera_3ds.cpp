#include "free_camera_3ds.h"

namespace {

int vehicleCamera = PORT_VEHICLE_CAMERA_AUTO;
int footCamera = PORT_FOOT_CAMERA_AUTO;

// Two degrees of turning back mean that the player looks elsewhere.
const float GIVE_UP_TURN = 2.0f * 3.14159265f / 180.0f;
// Turn back into the range since the pitch went past a limit, without what was turned out again.
float turnedBack;

float Clamp(float value, float low, float high)
{
    return value > high ? high : value < low ? low : value;
}

}  // namespace

int PortVehicleCameraSanitize(int value)
{
    return value >= PORT_VEHICLE_CAMERA_AUTO && value < PORT_VEHICLE_CAMERA_COUNT ? value : PORT_VEHICLE_CAMERA_AUTO;
}

int PortVehicleCameraNext(int value, int leftRight)
{
    const int step = leftRight < 0 ? PORT_VEHICLE_CAMERA_COUNT - 1 : 1;
    return (PortVehicleCameraSanitize(value) + step) % PORT_VEHICLE_CAMERA_COUNT;
}

void PortVehicleCameraSet(int value)
{
    vehicleCamera = PortVehicleCameraSanitize(value);
}

int PortVehicleCameraGet()
{
    return vehicleCamera;
}

bool PortVehicleCameraIsFree(unsigned traits)
{
    if (vehicleCamera == PORT_VEHICLE_CAMERA_AUTO || !(traits & PORT_CAMERA_VEHICLE_DRIVEN))
        return false;
    // An aeroplane needs the horizon ahead, and a stick with two duties cannot aim a view that stays.
    if (traits & (PORT_CAMERA_VEHICLE_USES_STICK | PORT_CAMERA_VEHICLE_AEROPLANE))
        return false;
    return vehicleCamera == PORT_VEHICLE_CAMERA_FREE || (traits & PORT_CAMERA_VEHICLE_TURRET) != 0;
}

float PortFreeViewPitch(float wanted, float lowLimit, float highLimit, float gyroTurn)
{
    const float limited = Clamp(wanted, lowLimit, highLimit);
    if (limited == wanted) {
        turnedBack = 0.0f;
        return gyroTurn == 0.0f ? wanted : Clamp(wanted + gyroTurn, lowLimit, highLimit);
    }
    const float side = wanted > limited ? 1.0f : -1.0f;
    const float excess = (wanted - limited) * side;
    turnedBack -= gyroTurn * side;
    if (turnedBack < 0.0f)
        turnedBack = 0.0f;
    if (turnedBack == 0.0f || (turnedBack < GIVE_UP_TURN && turnedBack < excess))
        return wanted;
    return Clamp(limited - turnedBack * side, lowLimit, highLimit);
}

int PortFootCameraSanitize(int value)
{
    return value == PORT_FOOT_CAMERA_FREE ? PORT_FOOT_CAMERA_FREE : PORT_FOOT_CAMERA_AUTO;
}

void PortFootCameraSet(int value)
{
    footCamera = PortFootCameraSanitize(value);
}

int PortFootCameraGet()
{
    return footCamera;
}

bool PortFootCameraIsFree(unsigned moves)
{
    return footCamera == PORT_FOOT_CAMERA_FREE && moves == 0;
}
