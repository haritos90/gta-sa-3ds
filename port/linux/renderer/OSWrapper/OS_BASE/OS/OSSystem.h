// Partial: declarations are added as decompiled units need them.
#pragma once

// defined in OS_AND/ANDMain.cpp; this header declaring it is unconfirmed
void OS_SystemSetEmulatorTitle(const char *title);

using OSDeviceForm = enum {
  OSDF_Tablet,
  OSDF_Phone,
  OSDF_MAX,
};

// defined in OS_AND/ANDSystem.cpp; this header declaring it is unconfirmed
OSDeviceForm OS_SystemForm();

using OSDeviceChip = enum {
  OSDC_A3,
  OSDC_A4,
  OSDC_A5,
  OSDC_A5X,
  OSDC_A6,
  OSDC_A6X,
  OSDC_A7,
  OSDC_A8,
  OSDC_A8X,
  OSDC_A9,
  OSDC_A9X,
  OSDC_A10,
  OSDC_Tegra2,
  OSDC_Tegra3,
  OSDC_Tegra4,
  OSDC_TegraK1,
  OSDC_TegraX1,
  OSDC_AmazonFire,
  OSDC_UnknownApple,
  OSDC_UnknownAndroid,
};

using OSDefinedDevice = enum {
  OSDD_iPhone3GS,
  OSDD_iPhone4,
  OSDD_iPhone4S,
  OSDD_iPhone5,
  OSDD_iPhone5S,
  OSDD_iPhone6,
  OSDD_iPhone6S,
  OSDD_iPhone7,
  OSDD_iPod4,
  OSDD_iPod5,
  OSDD_iPod6,
  OSDD_iPadGen1,
  OSDD_iPadGen2,
  OSDD_iPadGen3,
  OSDD_iPadGen4,
  OSDD_iPadAir,
  OSDD_iPadAir2,
  OSDD_iPadMini2,
  OSDD_iPadMini3,
  OSDD_iPadMini4,
  OSDD_iPadProBig,
  OSDD_iPadProSmall,
  OSDD_xPeriaPlay,
  OSDD_KindleFire,
  OSDD_FireTV,
  OSDD_FirePhone,
  OSDD_UndefinedIOS,
  OSDD_UndefinedAndroid,
};

// defined in OS_AND/ANDSystem.cpp; this header declaring them is unconfirmed
OSDeviceChip OS_SystemChip();
OSDefinedDevice OS_SystemDevice();

// defined in OS_AND/ANDMain.cpp; this header declaring it is unconfirmed
void OS_ScreenSwapBuffers();
// defined in Android/OSWrapperInt.cpp; this header declaring them is
// unconfirmed
unsigned int OS_ScreenGetWidth();
unsigned int OS_ScreenGetHeight();

// defined in OS_AND/ANDSystem.cpp; this header declaring them is unconfirmed
int OS_SystemVersion();
int OS_GetDeviceInfo(int index);
const char *OS_SystemGetDeviceID();
const char *OS_SystemGetBuildinfo(int index);
const char *OS_SystemGetAppId();
bool OS_DeviceIsTV();
