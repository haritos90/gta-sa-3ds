#include "free_camera_3ds.h"

#include <stdio.h>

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

}  // namespace

int main()
{
    TestVehicleValues();
    TestVehicleDecision();
    TestFoot();
    if (failures == 0)
        printf("free camera: all checks passed\n");
    return failures == 0 ? 0 : 1;
}
