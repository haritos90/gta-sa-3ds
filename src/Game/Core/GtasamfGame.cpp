// not PC's: gtasamf's game table for mods (GtasamfGame.h). Every member works
// on the game's main thread, inside gtasamf's calls; each returns 0 (or -1, or
// nothing) when there's no such thing, and gtasamf then tells the mod so
#include "GtasamfGame.h"

#include "../Control/carctrl.h"
#include "../Control/gangwars.h"
#include "../Control/pickups.h"
#include "../Control/script.h"
#include "../Control/stuntjump.h"
#include "../Control/tag.h"
#include "../FrontEnd/Radar.h"
#include "../FrontEnd/hud.h"
#include "../Peds/Gangs.h"
#include "../Peds/PlayerPed.h"
#include "../Text/messages.h"
#include "../Text/text.h"
#include "../Vehicles/Vehicle.h"
#include "ModelIndices.h"
#include "Stats.h"
#include "Timer.h"
#include "Wanted.h"
#include "World.h"
#include "player.h"
#include "zones.h"

#include <map>
#include <string.h>

// gangwars.cpp's (a file-scope global, as on PC)
class CAutomobile;
extern CAutomobile *pDriveByCar;

namespace {

CPlayerPed *GtasamfPlayer() { return FindPlayerPed(); }

int GtasamfPlayerPosition(gtasamf_cvector *out) {
  CPlayerPed *ped = GtasamfPlayer();
  if (!ped)
    return 0;
  const CVector &pos = ped->GetPosition();
  out->x = pos.x;
  out->y = pos.y;
  out->z = pos.z;
  return 1;
}

int GtasamfPlayerStatus(float *health, float *armour, gtasamf_i32 *money,
                        gtasamf_i32 *wanted) {
  CPlayerPed *ped = GtasamfPlayer();
  if (!ped)
    return 0;
  *health = ped->m_nHealth;
  *armour = ped->m_nArmour;
  *money = CWorld::Players[CWorld::PlayerInFocus].Score; // the money
  CPlayerPedData *data = ped->GetPlayerData();
  *wanted = data && data->m_Wanted ? data->m_Wanted->GetWantedLevel() : 0;
  return 1;
}

gtasamf_i32 GtasamfPlayerVehicleModel() {
  CPlayerPed *ped = GtasamfPlayer();
  if (!ped || !ped->m_nPedFlags.bInVehicle || !ped->m_pMyVehicle)
    return -1;
  return ped->m_pMyVehicle->GetModelIndex();
}

int GtasamfScriptGlobal(gtasamf_i32 index, gtasamf_i32 *out) {
  if (index < 0 || index >= SIZE_MAIN_SCRIPT / 4)
    return 0;
  memcpy(out, &CTheScripts::ScriptSpace[index * 4], 4);
  return 1;
}

int GtasamfStatGet(gtasamf_i32 id, float *out) {
  // the float stats, then the integer ones (Stats.h)
  if (!((id >= 0 && id < MAX_FLOAT_STATS) ||
        (id >= FIRST_INT_STAT && id < FIRST_INT_STAT + MAX_INT_STATS)))
    return 0;
  *out = CStats::GetStatValue((UInt16)id);
  return 1;
}

gtasamf_i32 GtasamfZoneCount() {
  return CTheZones::TotalNumberOfNavigationZones;
}

int GtasamfZoneInfo(gtasamf_i32 zone, float centre[2], gtasamf_u8 densities[10],
                    gtasamf_i32 *owner) {
  if (zone < 0 || zone >= CTheZones::TotalNumberOfNavigationZones)
    return 0;
  const CZone &z = CTheZones::NavigationZoneArray[zone];
  centre[0] = (z.x1 + z.x2) * 0.5f;
  centre[1] = (z.y1 + z.y2) * 0.5f;
  const CZoneInfo &info = CTheZones::ZoneInfoArray[z.ZoneInfoIndex];
  *owner = -1;
  int best = 0;
  for (int gang = 0; gang < 10; gang++) {
    densities[gang] = info.aGangStrengths[gang];
    if (info.aGangStrengths[gang] > best) {
      best = info.aGangStrengths[gang];
      *owner = gang;
    }
  }
  return 1;
}

// the pickups of a collectible's model, in the pool's order
UInt16 GtasamfPickupModel(gtasamf_i32 kind) {
  switch (kind) {
  case 1:
    return MI_PICKUP_CAMERA;
  case 2:
    return MI_HORSESHOE;
  case 3:
    return MI_OYSTER;
  default:
    return 0xffff;
  }
}

CPickup *GtasamfPickup(gtasamf_i32 kind, gtasamf_i32 index) {
  UInt16 model = GtasamfPickupModel(kind);
  gtasamf_i32 seen = 0;
  for (int i = 0; i < NUMPICKUPS; i++)
    if (CPickups::aPickUps[i].MI == model && seen++ == index)
      return &CPickups::aPickUps[i];
  return nullptr;
}

CStuntJump *GtasamfJump(gtasamf_i32 index) {
  CStuntJumpPool *pool = CStuntJumpManager::mp_poolStuntJumps;
  if (!pool)
    return nullptr;
  gtasamf_i32 seen = 0;
  for (int i = 0; i < pool->GetSize(); i++)
    if (!pool->GetIsFree(i) && seen++ == index)
      return pool->GetSlot(i);
  return nullptr;
}

gtasamf_i32 GtasamfCollectibleCount(gtasamf_i32 kind) {
  gtasamf_i32 n = 0;
  if (kind == 0)
    return (gtasamf_i32)CTagManager::GetNumTags();
  if (kind == 4) {
    while (GtasamfJump(n))
      n++;
    return n;
  }
  while (GtasamfPickup(kind, n))
    n++;
  return n;
}

int GtasamfCollectibleGet(gtasamf_i32 kind, gtasamf_i32 i, gtasamf_cvector *out,
                          gtasamf_i32 *collected) {
  CVector pos;
  if (i < 0)
    return 0;
  if (kind == 0) {
    if ((uint32)i >= CTagManager::GetNumTags())
      return 0;
    pos = CTagManager::GetTagPos(i);
    // the tag at that place: CTagManager keeps its table private
    CEntity *tag = CTagManager::GetNearestTag(pos);
    *collected = tag && CTagManager::GetAlpha(tag) > TAG_SPRAYED_ALPHA;
  } else if (kind == 4) {
    CStuntJump *jump = GtasamfJump(i);
    if (!jump)
      return 0;
    pos = (jump->m_bbStart.m_vecMin + jump->m_bbStart.m_vecMax) * 0.5f;
    *collected = jump->m_bPassed;
  } else {
    CPickup *pickup = GtasamfPickup(kind, i);
    if (!pickup)
      return 0;
    pos = pickup->GetCoors();
    *collected = pickup->Type == PICKUP_NONE; // removed once collected
  }
  out->x = pos.x;
  out->y = pos.y;
  out->z = pos.z;
  return 1;
}

// Radar blips. CRadar has no call to move a coordinate blip or change its
// range, so a blip is made again: the ids gtasamf holds stay the same
struct GtasamfBlip {
  int32 game;
  CVector pos;
  gtasamf_i32 icon;
  UInt32 colour;
  bool always;
};
std::map<gtasamf_i32, GtasamfBlip> gtasamfBlips;
gtasamf_i32 gtasamfNextBlip = 1;

// the icons SA has no radar sprite for: coloured blips (RGBA)
UInt32 GtasamfIconColour(gtasamf_i32 icon, UInt32 rgba) {
  switch (icon) {
  case 2:
    return 0x4fa3ffff; // camera
  case 3:
    return 0xffd200ff; // horseshoe
  case 4:
    return 0xf0f0f0ff; // oyster
  case 5:
    return 0xff5a3cff; // unique jump
  default:
    return rgba;
  }
}

bool GtasamfBlipCreate(GtasamfBlip &b) {
  b.game =
      b.always
          ? CRadar::SetCoordBlip(BLIPTYPE_COORDS, b.pos, b.colour,
                                 BLIPDISPLAY_BLIPONLY, nullptr)
          : CRadar::SetShortRangeCoordBlip(BLIPTYPE_COORDS, b.pos, b.colour,
                                           BLIPDISPLAY_BLIPONLY, nullptr);
  if (b.game < 0)
    return false;
  // not PC's: SetCoordBlip ignores its colour (every new blip is
  // BLIP_COLOUR_DESTINATION, light yellow); scripts recolour it, and so does
  // gtasamf
  CRadar::ChangeBlipColour(b.game, b.colour);
  if (b.icon == 1) // a tag
    CRadar::SetBlipSprite(b.game, RADAR_SPRITE_SPRAY);
  return true;
}

gtasamf_i32 GtasamfBlipAdd(const gtasamf_cvector *at, gtasamf_i32 icon,
                           gtasamf_u32 rgba) {
  GtasamfBlip b;
  b.pos = CVector(at->x, at->y, at->z);
  b.icon = icon;
  b.colour = GtasamfIconColour(icon, rgba);
  b.always = false;
  if (!GtasamfBlipCreate(b))
    return -1; // the radar is full
  gtasamf_i32 id = gtasamfNextBlip++;
  gtasamfBlips[id] = b;
  return id;
}

void GtasamfBlipRemake(gtasamf_i32 id, const CVector *pos, int always) {
  std::map<gtasamf_i32, GtasamfBlip>::iterator it = gtasamfBlips.find(id);
  if (it == gtasamfBlips.end())
    return;
  CRadar::ClearBlip(it->second.game);
  if (pos)
    it->second.pos = *pos;
  if (always >= 0)
    it->second.always = always != 0;
  if (!GtasamfBlipCreate(it->second))
    gtasamfBlips.erase(it);
}

void GtasamfBlipMove(gtasamf_i32 id, const gtasamf_cvector *at) {
  CVector pos(at->x, at->y, at->z);
  GtasamfBlipRemake(id, &pos, -1);
}

void GtasamfBlipAlwaysVisible(gtasamf_i32 id, gtasamf_i32 on) {
  std::map<gtasamf_i32, GtasamfBlip>::iterator it = gtasamfBlips.find(id);
  if (it != gtasamfBlips.end() && it->second.always != (on != 0))
    GtasamfBlipRemake(id, nullptr, on != 0);
}

void GtasamfBlipRemove(gtasamf_i32 id) {
  std::map<gtasamf_i32, GtasamfBlip>::iterator it = gtasamfBlips.find(id);
  if (it == gtasamfBlips.end())
    return;
  CRadar::ClearBlip(it->second.game);
  gtasamfBlips.erase(it);
}

void GtasamfHelpMessage(const char *utf8) {
  // the game copies the text into its own buffer (CHud::SetHelpMessage)
  CHud::SetHelpMessage(utf8, false, false, false);
}

// --- the gang-war functions' table (gtasamf runs its own versions of the five
// while a mod's gang-war policy differs from the game's rules): the game's own
// statics, and thin calls to the game's own functions with gtasamf's types ---
static_assert(sizeof(CZone) == 0x20 && sizeof(CZoneInfo) == 0x11,
              "gtasamf reads CZone and CZoneInfo in PC's layout");

gtasamf_bool8 GTASAMF_CDECL GtasamfIsPlayerOnAMission() {
  return CTheScripts::IsPlayerOnAMission();
}
void GTASAMF_CDECL GtasamfInitSequence(gtasamf_i32 n) {
  CCarCtrl::InitSequence(n);
}
gtasamf_i32 GTASAMF_CDECL GtasamfFindSequenceElement(gtasamf_i32 e) {
  return CCarCtrl::FindSequenceElement(e);
}
float GTASAMF_CDECL GtasamfCalc2DDistanceBetween2Zones(gtasamf_czone *a,
                                                       gtasamf_czone *b) {
  return CTheZones::Calc2DDistanceBetween2Zones(reinterpret_cast<CZone *>(a),
                                                reinterpret_cast<CZone *>(b));
}
gtasamf_cvector GTASAMF_CDECL GtasamfFindPlayerCoors(gtasamf_i32 player) {
  CVector v = FindPlayerCoors(player);
  gtasamf_cvector out = {v.x, v.y, v.z};
  return out;
}
gtasamf_czone_info *GTASAMF_CDECL GtasamfGetZoneInfo(const gtasamf_cvector *at,
                                                     gtasamf_czone **zone) {
  CVector pos(at->x, at->y, at->z);
  return reinterpret_cast<gtasamf_czone_info *>(
      CTheZones::GetZoneInfo(&pos, reinterpret_cast<CZone **>(zone)));
}
gtasamf_bool8 GTASAMF_CDECL
GtasamfCanPlayerStartAGangWarHere(gtasamf_czone_info *info) {
  return CGangWars::CanPlayerStartAGangWarHere(
      reinterpret_cast<CZoneInfo *>(info));
}
float GTASAMF_CDECL GtasamfGetStatValue(gtasamf_u16 index) {
  return CStats::GetStatValue(index);
}
void GTASAMF_CDECL GtasamfSetStatValue(gtasamf_u16 index, float value) {
  CStats::SetStatValue(index, value);
}
char *GTASAMF_CDECL GtasamfTextGet(const char *key) { return TheText.Get(key); }
void GTASAMF_CDECL GtasamfAddMessage(char *text, gtasamf_u32 duration,
                                     gtasamf_u16 flag, gtasamf_bool8 brief) {
  CMessages::AddMessage(text, duration, flag, brief != 0);
}
void GTASAMF_CDECL GtasamfAddToPreviousBriefArray(
    char *text, gtasamf_i32 n1, gtasamf_i32 n2, gtasamf_i32 n3, gtasamf_i32 n4,
    gtasamf_i32 n5, gtasamf_i32 n6, char *string) {
  CMessages::AddToPreviousBriefArray(text, n1, n2, n3, n4, n5, n6, string);
}
void GTASAMF_CDECL GtasamfClearTheStreets() { CGangWars::ClearTheStreets(); }
void GTASAMF_CDECL GtasamfTellGangMembersTo(gtasamf_i32 command) {
  CGangWars::TellGangMembersTo(command);
}

gtasamf_embed_gang_wars GtasamfGangWarsTable() {
  gtasamf_embed_gang_wars t;
  memset(&t, 0, sizeof t);
  t.struct_size = sizeof t;
  t.NavigationZoneArray =
      reinterpret_cast<gtasamf_czone *>(CTheZones::NavigationZoneArray);
  t.TotalNumberOfNavigationZones = &CTheZones::TotalNumberOfNavigationZones;
  t.ZoneInfoArray =
      reinterpret_cast<gtasamf_czone_info *>(CTheZones::ZoneInfoArray);
  t.TotalNumberOfZoneInfos = &CTheZones::TotalNumberOfZoneInfos;
  t.bCanTriggerGangWarWhenOnAMission = reinterpret_cast<gtasamf_bool8 *>(
      &CGangWars::bCanTriggerGangWarWhenOnAMission);
  t.Provocation = &CGangWars::Provocation;
  t.NumSpecificZones = &CGangWars::NumSpecificZones;
  t.aSpecificZones = CGangWars::aSpecificZones;
  t.Gang1 = &CGangWars::Gang1;
  t.Gang2 = &CGangWars::Gang2;
  t.pZoneInfoToFightOver =
      reinterpret_cast<gtasamf_czone_info **>(&CGangWars::pZoneInfoToFightOver);
  t.pZoneToFightOver =
      reinterpret_cast<gtasamf_czone **>(&CGangWars::pZoneToFightOver);
  t.PointOfAttack =
      reinterpret_cast<gtasamf_cvector *>(&CGangWars::PointOfAttack);
  t.CoorsOfPlayerAtStartOfWar = reinterpret_cast<gtasamf_cvector *>(
      &CGangWars::CoorsOfPlayerAtStartOfWar);
  t.Difficulty = &CGangWars::Difficulty;
  t.TerritoryUnderControlPercentage =
      &CGangWars::TerritoryUnderControlPercentage;
  t.State = &CGangWars::State;
  t.State2 = &CGangWars::State2;
  t.TimeStarted = &CGangWars::TimeStarted;
  t.WarFerocity = &CGangWars::WarFerocity;
  t.bTrainingMission =
      reinterpret_cast<gtasamf_bool8 *>(&CGangWars::bTrainingMission);
  t.pDriveByCar = reinterpret_cast<gtasamf_cautomobile **>(&pDriveByCar);
  t.GangRatings = CGangWars::GangRatings;
  t.GangRatingStrength = CGangWars::GangRatingStrength;
  t.gaGangColoursR = gaGangColoursR;
  t.gaGangColoursG = gaGangColoursG;
  t.gaGangColoursB = gaGangColoursB;
  t.m_snTimeInMilliseconds = &CTimer::m_snTimeInMilliseconds;
  t.IsPlayerOnAMission = GtasamfIsPlayerOnAMission;
  t.InitSequence = GtasamfInitSequence;
  t.FindSequenceElement = GtasamfFindSequenceElement;
  t.Calc2DDistanceBetween2Zones = GtasamfCalc2DDistanceBetween2Zones;
  t.FindPlayerCoors = GtasamfFindPlayerCoors;
  t.GetZoneInfo = GtasamfGetZoneInfo;
  t.CanPlayerStartAGangWarHere = GtasamfCanPlayerStartAGangWarHere;
  t.GetStatValue = GtasamfGetStatValue;
  t.SetStatValue = GtasamfSetStatValue;
  t.text_get = GtasamfTextGet;
  t.AddMessage = GtasamfAddMessage;
  t.AddToPreviousBriefArray = GtasamfAddToPreviousBriefArray;
  t.ClearTheStreets = GtasamfClearTheStreets;
  t.TellGangMembersTo = GtasamfTellGangMembersTo;
  return t;
}

} // namespace

const gtasamf_embed_game *GtasamfGameTable() {
  static const gtasamf_embed_gang_wars gangWars = GtasamfGangWarsTable();
  static const gtasamf_embed_game table = {sizeof(gtasamf_embed_game),
                                           GtasamfPlayerPosition,
                                           GtasamfPlayerStatus,
                                           GtasamfPlayerVehicleModel,
                                           GtasamfScriptGlobal,
                                           GtasamfStatGet,
                                           GtasamfZoneCount,
                                           GtasamfZoneInfo,
                                           GtasamfCollectibleCount,
                                           GtasamfCollectibleGet,
                                           GtasamfBlipAdd,
                                           GtasamfBlipMove,
                                           GtasamfBlipAlwaysVisible,
                                           GtasamfBlipRemove,
                                           GtasamfHelpMessage,
                                           &gangWars};
  return &table;
}
