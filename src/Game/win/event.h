// PC only: event.cpp's input device setup, which Main.cpp calls. Android has no
// event.cpp; this is its home.
#pragma once

#include <rwcore.h>

RwBool AttachInputDevices();
