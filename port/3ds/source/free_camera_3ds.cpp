#include "free_camera_3ds.h"

namespace {

int vehicleCamera = PORT_VEHICLE_CAMERA_AUTO;
int footCamera = PORT_FOOT_CAMERA_AUTO;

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
