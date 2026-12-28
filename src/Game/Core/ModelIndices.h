#pragma once

#include "dma.h"

extern UInt16 MI_HARVESTERBODYPART1;
extern UInt16 MI_HARVESTERBODYPART2;
extern UInt16 MI_HARVESTERBODYPART3;
extern UInt16 MI_HARVESTERBODYPART4;
extern UInt16 MI_GRASSHOUSE;
extern UInt16 MI_GRASSPLANT;
extern UInt16 MI_MONEY;
extern UInt16 MI_NITRO_BOTTLE_SMALL;
extern UInt16 MI_NITRO_BOTTLE_LARGE;
extern UInt16 MI_NITRO_BOTTLE_DOUBLE;
extern UInt16 MI_HYDRAULICS;
extern UInt16 MI_STEREO_UPGRADE;
extern UInt16 MI_OFFROAD_WHEEL;
extern UInt16 MI_PICKUP_ADRENALINE;
extern UInt16 MI_PICKUP_BODYARMOUR;
extern UInt16 MI_PICKUP_HEALTH;
extern UInt16 MI_PICKUP_PROPERTY;
extern UInt16 MI_PICKUP_PROPERTY_FORSALE;
extern UInt16 MI_PICKUP_KILLFRENZY;
extern UInt16 MI_PICKUP_2P_KILLFRENZY;
extern UInt16 MI_PICKUP_BONUS;
extern UInt16 MI_PICKUP_CLOTHES;
extern UInt16 MI_OYSTER;
extern UInt16 MI_HORSESHOE;
extern UInt16 MI_PICKUP_INFO;
extern UInt16 MI_PICKUP_BRIBE;
extern UInt16 MI_PICKUP_CAMERA;
extern UInt16 MI_PICKUP_REVENUE;
extern UInt16 MI_PICKUP_SAVEGAME;
extern UInt16 MI_JELLYFISH;
extern UInt16 MI_JELLYFISH01;
extern UInt16 MI_COLLECTABLE1;
extern UInt16 MI_CARMINE;
extern UInt16 MI_NAUTICALMINE;
extern UInt16 MI_BRIEFCASE;
extern UInt16 MI_BEACHBALL;
extern UInt16 MI_BUOY;
extern UInt16 MI_ROADWORKBARRIER1;
extern UInt16 MI_ROADBLOCKFUCKEDCAR1;
extern UInt16 MI_ROADBLOCKFUCKEDCAR2;
extern UInt16 MI_BEACHBALL;
extern UInt16 MI_BEACHTOWEL01;
extern UInt16 MI_BEACHTOWEL04;
extern UInt16 MI_SAMSITE;
extern UInt16 MI_SAMSITE2;
extern UInt16 MI_TRAINCROSSING;
// Android calls these MI_FIRE_HYDRANT, MI_MLAMPPOST, MI_SINGLESTREETLIGHTS1 to
// 3, MI_DOUBLESTREETLIGHTS, MI_TRAINCROSSING1, MI_MAGNOCRANE, MI_CRANETROLLEY
// and MI_QUARRYCRANE_ARM: these are the binary's names for them
extern UInt16 miFireHydrant;
extern UInt16 MI_PARKINGMETER;
extern UInt16 miParkingmeterG;
extern UInt16 miMagnocrane5SFS;
extern UInt16 miBonyrdwindsock;
extern UInt16 miMlamppost;
extern UInt16 miLamppost1;
extern UInt16 miLamppost2;
extern UInt16 miLamppost3;
extern UInt16 miDoublestreetlight1;
extern UInt16 miTraincross1;
extern UInt16 miMagnoCrane03;
extern UInt16 miTwrCraneM02;
extern UInt16 miQuarryCranearm;
// Android's MI_RCBOMB
extern UInt16 miRcbomb;
// Android's MI_IMY_SHASH_WALL
extern UInt16 miImySmashWall;
extern UInt16 MI_GRASSHOUSE;
// Android's MI_GANG_SMOKE
extern UInt16 miCjCiggy;
// Android's name for it, which PedGroup.cpp and TaskGangs.cpp read
#define MI_GANG_SMOKE miCjCiggy
// Android's (ModelIndices.h:158, after MI_GANG_SMOKE); ModelIndices.cpp defines
// it
extern UInt16 MI_RHYMESBOOK;
extern UInt16 MI_TRAFFICLIGHTS;
extern UInt16 MI_ESCALATORSTEP;
extern UInt16 MI_ESCALATORSTEP8;
extern UInt16 MI_TRAFFICLIGHTS_VERTICAL;
extern UInt16 MI_TRAFFICLIGHTS_MIAMI;
extern UInt16 MI_TRAFFICLIGHTS_VEGAS;
extern UInt16 MI_TRAFFICLIGHTS_TWOVERTICAL;
extern UInt16 MI_TRAFFICLIGHTS_3;
extern UInt16 MI_TRAFFICLIGHTS_4;
extern UInt16 MI_TRAFFICLIGHTS_5;
extern UInt16 MI_TRAFFICLIGHTS_GAY;
extern UInt16 MI_PHONEBOOTH1;
extern UInt16 MI_FLARE;
extern UInt16 MI_OBJECTFORMAGNOCRANE1;
extern UInt16 MI_OBJECTFORMAGNOCRANE2;
extern UInt16 MI_OBJECTFORMAGNOCRANE3;
extern UInt16 MI_OBJECTFORMAGNOCRANE4;
extern UInt16 MI_OBJECTFORMAGNOCRANE5;
extern UInt16 MI_OBJECTFORBUILDINGSITECRANE1;
extern UInt16 MI_CRANE_HARNESS;
extern UInt16 MI_CRANE_MAGNET;
extern UInt16 MI_QUARY_ROCK1;
extern UInt16 MI_QUARY_ROCK2;
extern UInt16 MI_QUARY_ROCK3;
extern UInt16 MI_DEAD_TIED_COP;
extern UInt16 MI_WRECKING_BALL;
extern UInt16 MI_WONG_DISH;
extern UInt16 MI_KMB_ROCK;
extern UInt16 MI_KMB_PLANK;
extern UInt16 MI_KMB_BOMB;
extern UInt16 MI_MINI_MAGNET;
extern UInt16 MI_PARKBENCH;
extern UInt16 miWastebin;
extern UInt16 miBin1;
extern UInt16 miPostbox1;
extern UInt16 miNewsstand1;
extern UInt16 miTrafficcone;
extern UInt16 miDump1;
extern UInt16 miBussign1;
extern UInt16 miNoparkingsign;
extern UInt16 miPhonesign;
extern UInt16 miBollardlight;
extern UInt16 miParktable1;
extern UInt16 miTelgrphpole02;
extern UInt16 miRoadworkbarrier;
extern UInt16 miStreetlamp1;
extern UInt16 miStreetlamp2;
// Android's MI_GANG_DRINK
extern UInt16 miCjBearBottle;
// Android's name for it, which PedGroup.cpp and TaskGangs.cpp read
#define MI_GANG_DRINK miCjBearBottle
extern UInt16 MI_POOL_CUE_BALL;

void TestModelIndices();
// Android's MI_LOUNGE_WOOD_UP, MI_LOUNGE_TOWEL_UP, MI_LOUNGE_WOOD_DN,
// MI_LOTION, MI_BEACHTOWEL02 and MI_BEACHTOWEL03
extern UInt16 miLoungeWoodUp;
extern UInt16 miLoungeTowelUp;
extern UInt16 miLoungeWoodDn;
extern UInt16 miLotion;
extern UInt16 miBeachtowel02;
extern UInt16 miBeachtowel03;

// InitModelIndices's other indices. The mi* ones are the binary's names;
// Android's are in the comments
extern UInt16 miDocCraneCab0;   // Android's MODELID_CRANE_1
extern UInt16 miDocCraneCab01;  // Android's MODELID_CRANE_2
extern UInt16 miDocCraneCab02;  // Android's MODELID_CRANE_3
extern UInt16 miDocCraneCab03;  // Android's MODELID_CRANE_4
extern UInt16 miBoatcraneleg0;  // Android's MODELID_CRANE_5
extern UInt16 miLODnetopa0;     // Android's MODELID_CRANE_6
extern UInt16 miMallFans;       // Android's MI_MALLFAN
extern UInt16 miHtlFanRotateNt; // Android's MI_HOTELFAN_NIGHT
extern UInt16 miHtlFanRotateDy; // Android's MI_HOTELFAN_DAY
extern UInt16 miHotroomfan;     // Android's MI_HOTROOMFAN
extern UInt16 MI_TELLY;
extern UInt16 MI_GLASS1;
extern UInt16 MI_GLASS8;
extern UInt16 MI_EXPLODINGBARREL;
extern UInt16 MI_PICKUP_INFO;
extern UInt16 MI_PICKUP_BONUS;
extern UInt16 MI_PICKUP_BRIBE;
extern UInt16 MI_PICKUP_KILLFRENZY;
extern UInt16 MI_PICKUP_CAMERA;
extern UInt16 miGunPara; // Android's MI_PICKUP_PARACHUTE
extern UInt16 MI_PICKUP_REVENUE;
extern UInt16 MI_PICKUP_SAVEGAME;
extern UInt16 MI_PICKUP_CLOTHES;
extern UInt16 mi2player;  // Android's MI_PICKUP_2P_COOP
extern UInt16 miParaPack; // Android's MI_PARACHUTE_BACKPACK
extern UInt16 MI_OYSTER;
extern UInt16 MI_HORSESHOE;
extern UInt16 miLamppost1_1;     // Android's MI_LAMPPOST1
extern UInt16 miLittlehaPolice;  // Android's MI_LITTLEHA_POLICE
extern UInt16 miTrafficlight1_0; // Android's MI_TRAFFICLIGHT01
extern UInt16 miOdLightbeam;     // Android's MI_LIGHTBEAM
extern UInt16 miApRadar101;      // Android's MI_AIRPORTRADAR
extern UInt16 miSandcastle1;     // Android's MI_SANDCASTLE1
extern UInt16 miSandcastle2;     // Android's MI_SANDCASTLE2
extern UInt16 miFish1single;     // Android's MI_FISH1SINGLE
extern UInt16 miFish1s;          // Android's MI_FISH1S
extern UInt16 miFish2single;     // Android's MI_FISH2SINGLE
extern UInt16 miFish2s;          // Android's MI_FISH2S
extern UInt16 miFish3single;     // Android's MI_FISH3SINGLE
extern UInt16 miFish3s;          // Android's MI_FISH3S
extern UInt16 miTurtle;          // Android's MI_TURTLE
extern UInt16 miDolphin;         // Android's MI_DOLPHIN
extern UInt16 miShark;           // Android's MI_SHARK
extern UInt16 miSubmarine;       // Android's MI_SUBMARINE
extern UInt16 miBlimpNight;      // Android's MI_BLIMP_NIGHT
extern UInt16 miBlimpDay;        // Android's MI_BLIMP_DAY
extern UInt16 miYtMainBody;      // Android's MI_YT_MAIN_BODY
extern UInt16 miYtMainBody2;     // Android's MI_YT_MAIN_BODY2
extern UInt16 miBballCol;        // Android's MI_BASKETBALL
extern UInt16 miPunchbagnu;      // Android's MI_PUNCHBAG
extern UInt16 miImyBbox;         // Android's MI_IMY_GRAY_CRATE
extern UInt16 miBarBarrier10;    // Android's MI_FENCE
extern UInt16 miBarBarrier12;    // Android's MI_FENCE2
extern UInt16 miBomb;            // Android's MI_FREEFALL_BOMB
extern UInt16 miAbCarcass;       // Android's MI_HANGING_CARCASS
extern UInt16 miKmbAtm3;         // Android's MI_ATM

// inline in Android's (modelindices.h lines 981-984 in its DWARF); PC's
// out-of-line copy is 59f050, among HandObject.cpp's
inline bool IsMIMagnet(UInt32 MI) {
  return MI == MI_CRANE_MAGNET || MI == MI_CRANE_HARNESS ||
                 MI == MI_MINI_MAGNET || MI == MI_WRECKING_BALL
             ? true
             : false;
}
