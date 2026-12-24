#ifndef GTASA_3DS_FREE_CAMERA_H
#define GTASA_3DS_FREE_CAMERA_H

class CAutomobile;
class CVector;

// Stored values of the vehicle camera setting, in the order its menu row cycles them.
enum
{
    // The view swings back behind the vehicle.
    PORT_VEHICLE_CAMERA_AUTO,
    // Only the camera stick turns the view of a vehicle.
    PORT_VEHICLE_CAMERA_FREE,
    // The same for vehicles with a turret alone.
    PORT_VEHICLE_CAMERA_FREE_TURRET,
    PORT_VEHICLE_CAMERA_COUNT
};

// Traits of a vehicle that decide about its view.
enum
{
    // The player drives it from inside, neither as a passenger nor by remote control.
    PORT_CAMERA_VEHICLE_DRIVEN = 1,
    PORT_CAMERA_VEHICLE_TURRET = 2,
    // The camera stick also moves a part of the vehicle.
    PORT_CAMERA_VEHICLE_USES_STICK = 4,
    PORT_CAMERA_VEHICLE_AEROPLANE = 8
};

// Stored values of the camera setting on foot.
enum
{
    // The view swings round toward the player's heading as he walks.
    PORT_FOOT_CAMERA_AUTO,
    // Only the camera stick turns the view.
    PORT_FOOT_CAMERA_FREE,
    PORT_FOOT_CAMERA_COUNT
};

// Moves off the ground whose view follows the player with either value.
enum
{
    PORT_CAMERA_FOOT_SWIMS = 1,
    PORT_CAMERA_FOOT_JETPACK = 2,
    PORT_CAMERA_FOOT_CLIMBS = 4,
    PORT_CAMERA_FOOT_PARACHUTE = 8
};

int PortVehicleCameraSanitize(int value);
int PortVehicleCameraNext(int value, int leftRight);
void PortVehicleCameraSet(int value);
int PortVehicleCameraGet();

// Move the wanted pitch of a free chase view by the gyroscope, in radians, while its stick rests.
// - a pitch past the limits is one that the limit of a slow vehicle holds back, and it is kept
// - only a turn back into the range that adds up to a visible one gives it up, so sensor noise does not
// - called in each such frame, and returns the pitch to want in the next one
float PortFreeViewPitch(float wanted, float lowLimit, float highLimit, float gyroTurn);

// Decide from the setting whether the chase view of a vehicle holds its direction in the world.
bool PortVehicleCameraIsFree(unsigned traits);

// Steer the gun of a turret vehicle by a free view, and return false for an automatic one:
// - the front is the held view, so a glance behind or sideways leaves the gun alone
// - the turn of the hull is taken out of the gun's angle, which may outrun the turret's own speed
bool PortFreeViewAimsGun(CAutomobile *pCar, CVector *pFront);

int PortFootCameraSanitize(int value);
void PortFootCameraSet(int value);
int PortFootCameraGet();

// Decide the same for the view behind the player on foot, given his moves of the second kind.
bool PortFootCameraIsFree(unsigned moves);

#endif
