// No code of this file survives, as in Android's, whose piece keeps only the
// include of specialfx.h. The original's object also includes Camera.h and
// handlingMgr.h, so it works out their constants at startup (84f9a0-84fa40,
// #383). Link order puts it here: its initialisers, its constants at 866e50 and
// its stores at bb421c come after NetworkPC.cpp's, as a lowercase name does in
// the original's case-sensitive file order, while the Steam exe, whose order
// ignores case, has the same constants between NetMessages.cpp's and
// NetworkPC.cpp's, where only network.cpp sorts (netload.cpp would come before
// NetMessages.cpp). The original's object also has an unreferenced GUID at
// 866e40 (the placeholder that kept it is gone, #5752).

#include "../Core/Camera.h"
#include "../Renderer/specialfx.h"
#include "../Vehicles/handlingMgr.h"
