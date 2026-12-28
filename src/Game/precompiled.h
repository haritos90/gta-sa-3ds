// The game's forced include (ForcedIncludeFiles, the port's -include): the
// headers most of the game's units read, ahead of each unit's own includes. C
// files get none of it.
#ifdef __cplusplus
#include "Game/Animation/AnimManager.h"
#include "Game/Animation/CutsceneMgr.h"
#include "Game/Collision/ColStore.h"
#include "Game/Control/entryexits.h"
#include "Game/Control/shopping.h"
#include "Game/Control/stuntjump.h"
#include "Game/Control/tag.h"
#include "Game/Core/Clock.h"
#include "Game/Core/FileMgr.h"
#include "Game/Core/Renderer.h"
#include "Game/Core/Timer.h"
#include "Game/FrontEnd/loadingscreen.h"
#include "Game/Maths/Quaternion.h"
#include "Game/Maths/matrix.h"
#include "Game/Pipes/MBR/CustomCarEnvMapPipeline.h"
#include "Game/Pipes/PC_PlantsMgr.h"
#include "Game/Renderer/Draw.h"
#include "Game/Renderer/Streaming.h"
#include "Game/Renderer/color.h"
#include "Game/Renderer/pointlights.h"
#include "Game/Renderer/specialfx.h"
#include "Game/Renderer/weather.h"
#include "Game/RwStuff/TxdStore.h"
#endif
