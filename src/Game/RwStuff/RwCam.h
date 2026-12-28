// RwCam.cpp's camera helpers. Android declares these where it calls them; this
// is their home.
#pragma once

#include <rwcore.h>

void CameraSize(RwCamera *camera, RwRect *rect, RwReal viewWindow,
                RwReal aspectRatio);
void CameraDestroy(RwCamera *camera);
