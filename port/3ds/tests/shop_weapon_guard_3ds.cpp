// Host test: out-of-range weapon types, shop lookups, and closed script menus stay bounded.
#include "Animation/AnimManager.h"
#include "Clothes/clothes.h"
#include "Control/shopping.h"
#include "Core/Pad.h"
#include "Core/Stats.h"
#include "Core/Timer.h"
#include "Core/zones.h"
#include "FrontEnd/Frontend.h"
#include "FrontEnd/hud.h"
#include "FrontEnd/hud_colour.h"
#include "FrontEnd/menusystem.h"
#include "ModelInfo/VehicleModelInfo.h"
#include "Peds/Ped.h"
#include "Renderer/Streaming.h"
#include "Renderer/font.h"
#include "Renderer/sprite2d.h"
#include "Text/messages.h"
#include "Text/text.h"
#include "Weapons/Weapon.h"
#include "Weapons/WeaponInfo.h"
#include "menu_place_3ds.h"
#include "view_aspect_3ds.h"

#include <stdio.h>
#include <string.h>

extern CSelectableMenu *MenuNumber[MAX_NUM_MENUS];

namespace {

int failures;
#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            printf("FAIL line %d: %s\n", __LINE__, #condition);                                                        \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

int statCalls;
int animDeletableCalls;
int weaponAddCalls;
int weaponRemoveCalls;
int goggleRemoveCalls;
int weaponInitCalls;
int weaponShutdownCalls;

}  // namespace

// Minimal stand-ins for MenuSystem.cpp, shopping.cpp, and extracted CPed weapon methods.
RsGlobalType RsGlobal;
CHudColours HudColour;
CMenuManager FrontEndMenuManager;
bool CTimer::m_UserPause;
bool CTimer::m_CodePause;
CKeyboardState CPad::NewKeyState;
CKeyboardState CPad::OldKeyState;
RwRGBA CVehicleModelInfo::ms_vehicleColourTable[NUM_VEHICLE_COLOURS];

CMenuManager::CMenuManager() {}
CMenuManager::~CMenuManager() {}
void CMenuManager::DrawWindow(const CRect &, const char *, uint8, const CRGBA &, uint8, bool8) {}
CHudColours::CHudColours() {}
CRGBA::CRGBA(UInt8 r, UInt8 g, UInt8 b, UInt8 a) { red = r, green = g, blue = b, alpha = a; }
CPad *CPad::GetPad(int32) { return NULL; }
bool CPad::GetAnaloguePadUp() { return false; }
bool CPad::GetAnaloguePadDown() { return false; }
bool CPad::GetAnaloguePadLeft() { return false; }
bool CPad::GetAnaloguePadRight() { return false; }
bool CHud::GetHelpBox(CRect *) { return false; }
bool PortHudFrontendActive() { return false; }
float PortMenusHelpShift(const PortScreenBox *, int, PortScreenBox, float) { return 0.0f; }

CSprite2d::CSprite2d() : mpTexture(NULL) {}
CSprite2d::~CSprite2d() {}

struct CAudioEngine {
    void ReportFrontendAudioEvent(int, float, float);
};
void CAudioEngine::ReportFrontendAudioEvent(int, float, float) {}
extern "C" {
CAudioEngine AudioEngine;
}

CText TheText;
CText::CText() {}
CText::~CText() {}
void CKeyArray::Unload() {}
void CData::Unload() {}
char *CText::Get(const char *)
{
    static char text[] = "ITEM";
    return text;
}
void CMessages::InsertNumberInString(char *text, Int32, Int32, Int32, Int32, Int32, Int32, char *out)
{
    strcpy(out, text);
}
void CMessages::InsertPlayerControlKeysInString(char *) {}
void CSprite2d::DrawRect(const CRect &, const CRGBA &) {}
void CFont::SetFontStyle(uint8) {}
void CFont::SetScale(float, float) {}
void CFont::SetDropShadowPosition(int8) {}
void CFont::SetDropColor(CRGBA) {}
void CFont::SetOrientation(uint8) {}
void CFont::SetColor(CRGBA) {}
void CFont::PrintString(float, float, char *) {}
float CFont::GetStringWidth(char *, bool8, bool8) { return 0.0f; }
bool8 CFont::PortFitPixelLetters(char *, float) { return false; }

int32 CAnimManager::GetAnimationBlockIndex(const char *pName)
{
    if (!pName || strcmp(pName, "None") == 0)
        return -1;
    return 4;
}
void CStreaming::SetModelIsDeletable(int32) { animDeletableCalls++; }
void CStats::ModifyStat(uint16, float) { statCalls++; }
eLevelName CTheZones::m_CurrLevel = (eLevelName)0;

// Minimal CWeapon and CPed stand-ins needed by the extracted CPed weapon functions.
void CWeapon::Initialise(eWeaponType type, int32 ammo, CPed *)
{
    m_eWeaponType = type;
    m_nAmmoTotal = ammo;
    m_nAmmoInClip = ammo;
    m_eState = WEAPONSTATE_READY;
    weaponInitCalls++;
}
void CWeapon::Shutdown()
{
    m_eWeaponType = WEAPONTYPE_UNARMED;
    m_nAmmoTotal = 0;
    m_nAmmoInClip = 0;
    m_eState = WEAPONSTATE_READY;
    weaponShutdownCalls++;
}
void CWeapon::Reload(CPed *) {}

void CPed::AddWeaponModel(int32) { weaponAddCalls++; }
void CPed::RemoveWeaponModel(int32) { weaponRemoveCalls++; }
void CPed::RemoveGogglesModel() { goggleRemoveCalls++; }

#include "ped_weapons_source.inc"

// Shopping table definitions and extracted guarded lookups from shopping.cpp.
int32 CShopping::ms_numItemsInShop;
char CShopping::ms_shopLoaded[SHOPPING_SHOP_NAME_SIZE];
int32 CShopping::ms_shopType;
int32 CShopping::ms_numPriceModifiers;
int32 CShopping::ms_numPrices;
int32 CShopping::ms_priceSectionLoaded;
uint32 CShopping::ms_shopContents[SHOPPING_MAX_ITEMS_IN_SHOP];
uint32 CShopping::ms_numBuyableItems;
CShopping::ItemPrice CShopping::ms_prices[SHOPPING_MAX_PRICES];
CShopping::PriceModifier CShopping::ms_priceModifiers[SHOPPING_MAX_PRICE_MODIFIERS];
uint32 CShopping::ms_keys[SHOPPING_MAX_BUYABLE_ITEMS];
CShopping::StatModifier CShopping::ms_statModifiers[SHOPPING_MAX_BUYABLE_ITEMS];
bool CShopping::ms_bHasBought[SHOPPING_MAX_BUYABLE_ITEMS];
const char *CShopping::ms_sectionNames[] = {
    "None",    "CarMods", "CarPaintJobs", "Furniture", "Clothes", "Haircuts",
    "Tattoos", "Gifts",   "Food",         "Weapons",   "Property"};
static float gPriceMultipliers[MAX_LEVELS] = {1.0f, 1.0f, 1.0f, 1.2f};

#include "shopping_guard_source.inc"

// Use CShopping member hooks to seed private tables cleanly for host testing.
void CShopping::Init()
{
    ms_numItemsInShop = 0;
    ms_shopLoaded[0] = '\0';
    ms_numPriceModifiers = 0;
    ms_numPrices = 0;
    ms_priceSectionLoaded = NoPrices;
    ms_numBuyableItems = 0;
    memset(ms_shopContents, 0, sizeof(ms_shopContents));
    memset(ms_prices, 0, sizeof(ms_prices));
    memset(ms_keys, 0, sizeof(ms_keys));
    memset(ms_statModifiers, 0, sizeof(ms_statModifiers));
    memset(ms_bHasBought, 0, sizeof(ms_bHasBought));
}

void CShopping::LoadStats()
{
    Init();
    strcpy(ms_shopLoaded, "AMMUN1");
    ms_priceSectionLoaded = WeaponsPrices;
    ms_numPrices = 1;
    ms_prices[0].key = WEAPONTYPE_PISTOL;
    ms_prices[0].price = 200;
    ms_prices[0].general.extra1 = 17;
    ms_prices[0].general.extra2 = 99;
    strcpy(ms_prices[0].nameTag, "PISTOL");
    ms_numItemsInShop = 1;
    ms_shopContents[0] = WEAPONTYPE_PISTOL;
    ms_numBuyableItems = 1;
    ms_keys[0] = WEAPONTYPE_PISTOL;
    ms_statModifiers[0].stat1 = 1;
    ms_statModifiers[0].stat1Change = 5;
    ms_statModifiers[0].stat2 = -1;
    ms_statModifiers[0].stat2Change = 0;
}

void CShopping::LoadPrices(const char *pSectionName)
{
    ms_priceSectionLoaded = pSectionName ? -1 : NoPrices;
}

int32 CShopping::GetPriceSectionFromName(const char *)
{
    return ms_priceSectionLoaded;
}

namespace {

void InitWeaponTable()
{
    memset(aWeaponInfo, 0, sizeof(aWeaponInfo));
    for (int i = 0; i < NUM_WEAPON_INFOS; i++) {
        aWeaponInfo[i].m_modelId = -1;
        aWeaponInfo[i].m_modelId2 = -1;
        aWeaponInfo[i].m_nWeaponSlot = -1;
    }
    aWeaponInfo[WEAPONTYPE_UNARMED].m_nWeaponSlot = WEAPONSLOT_TYPE_UNARMED;
    aWeaponInfo[WEAPONTYPE_PISTOL].m_nWeaponSlot = WEAPONSLOT_TYPE_HANDGUN;
    aWeaponInfo[WEAPONTYPE_PISTOL].m_modelId = 346;
    aWeaponInfo[WEAPONTYPE_PISTOL + WEAPONTYPE_LAST_WEAPONTYPE - WEAPONTYPE_PISTOL].m_nWeaponSlot =
        WEAPONSLOT_TYPE_HANDGUN;
    aWeaponInfo[WEAPONTYPE_TEC9 + WEAPONTYPE_LAST_WEAPONTYPE - WEAPONTYPE_PISTOL + 2 * NUM_WEAPON_TYPES_WITH_SKILL]
        .m_nWeaponSlot = WEAPONSLOT_TYPE_SMG;
    aWeaponInfo[WEAPONTYPE_PARACHUTE].m_nWeaponSlot = WEAPONSLOT_TYPE_PARACHUTE;
}

void TestWeaponInfoBounds()
{
    InitWeaponTable();

    // Valid weapon types and skill levels map to their expected slots.
    CHECK(CWeaponInfo::GetWeaponInfo(WEAPONTYPE_UNARMED, WEAPONSKILL_STD) == &aWeaponInfo[WEAPONTYPE_UNARMED]);
    CHECK(CWeaponInfo::GetWeaponInfo(WEAPONTYPE_PISTOL, WEAPONSKILL_STD) == &aWeaponInfo[WEAPONTYPE_PISTOL]);
    CHECK(CWeaponInfo::GetWeaponInfo(WEAPONTYPE_PISTOL, WEAPONSKILL_POOR) ==
          &aWeaponInfo[WEAPONTYPE_LAST_WEAPONTYPE]);
    CHECK(CWeaponInfo::GetWeaponInfo(WEAPONTYPE_TEC9, WEAPONSKILL_SPECIAL) == &aWeaponInfo[NUM_WEAPON_INFOS - 1]);

    // Out-of-range, negative, and 32-bit hash values fall back without indexing past aWeaponInfo.
    const int32 badTypes[] = {
        -1, -99, -32768, NUM_WEAPON_INFOS, 19396, 32767, 0x755B75B4, (int32)0xA8C36F12u, 0x12340016,
    };
    const int8 skills[] = {WEAPONSKILL_POOR, WEAPONSKILL_STD, WEAPONSKILL_PRO, WEAPONSKILL_SPECIAL, 99};
    for (size_t i = 0; i < sizeof(badTypes) / sizeof(badTypes[0]); i++) {
        for (size_t s = 0; s < sizeof(skills) / sizeof(skills[0]); s++) {
            CWeaponInfo *info = CWeaponInfo::GetWeaponInfo((eWeaponType)badTypes[i], skills[s]);
            CHECK(info == &aWeaponInfo[WEAPONTYPE_UNARMED]);
        }
    }

    // Valid weapon types paired with an out-of-range skill offset also stay inside aWeaponInfo.
    CHECK(CWeaponInfo::GetWeaponInfo(WEAPONTYPE_PARACHUTE, WEAPONSKILL_SPECIAL) == &aWeaponInfo[WEAPONTYPE_UNARMED]);
    CHECK(CWeaponInfo::GetWeaponInfo(WEAPONTYPE_UNARMED, WEAPONSKILL_POOR) >= &aWeaponInfo[0] &&
          CWeaponInfo::GetWeaponInfo(WEAPONTYPE_UNARMED, WEAPONSKILL_POOR) < &aWeaponInfo[NUM_WEAPON_INFOS]);
}

struct TestPed : CPed {
    void SetPlayerData(CPlayerPedData *data) { m_pPlayerData = data; }
};

void TestPedWeaponGuards()
{
    InitWeaponTable();
    alignas(CPed) unsigned char pedStorage[sizeof(CPed)];
    memset(pedStorage, 0, sizeof(pedStorage));
    TestPed *ped = reinterpret_cast<TestPed *>(pedStorage);
    alignas(CPlayerPedData) unsigned char playerDataStorage[sizeof(CPlayerPedData)];
    memset(playerDataStorage, 0, sizeof(playerDataStorage));
    CPlayerPedData *playerData = reinterpret_cast<CPlayerPedData *>(playerDataStorage);
    ped->SetPlayerData(playerData);
    ped->m_nCurrentWeapon = WEAPONSLOT_TYPE_UNARMED;

    // Valid weapons resolve their slot and equip cleanly.
    CHECK(ped->GetWeaponSlot(WEAPONTYPE_UNARMED) == WEAPONSLOT_TYPE_UNARMED);
    CHECK(ped->GetWeaponSlot(WEAPONTYPE_PISTOL) == WEAPONSLOT_TYPE_HANDGUN);
    CHECK(ped->GetWeaponSlot(WEAPONTYPE_PARACHUTE) == WEAPONSLOT_TYPE_PARACHUTE);

    const int32 slot = ped->GiveWeapon(WEAPONTYPE_PISTOL, 50, false);
    CHECK(slot == WEAPONSLOT_TYPE_HANDGUN);
    CHECK(ped->m_WeaponSlots[WEAPONSLOT_TYPE_HANDGUN].m_eWeaponType == WEAPONTYPE_PISTOL);
    CHECK(ped->DoWeHaveWeaponAvailable(WEAPONTYPE_PISTOL));
    ped->SetCurrentWeapon(WEAPONTYPE_PISTOL);
    CHECK(ped->m_nCurrentWeapon == WEAPONSLOT_TYPE_HANDGUN);
    CHECK(playerData->m_nChosenWeapon == WEAPONSLOT_TYPE_HANDGUN);

    // Non-inventory and corrupted weapon types return -1 and leave slots intact.
    const int32 invalidTypes[] = {
        -1, -99, WEAPONTYPE_LAST_WEAPONTYPE, WEAPONTYPE_ARMOUR, WEAPONTYPE_UNIDENTIFIED, 19396, 0x755B75B4, 0x12340016,
    };
    const int initBefore = weaponInitCalls;
    const int addBefore = weaponAddCalls;
    const int removeBefore = weaponRemoveCalls;
    for (size_t i = 0; i < sizeof(invalidTypes) / sizeof(invalidTypes[0]); i++) {
        const eWeaponType bad = (eWeaponType)invalidTypes[i];
        CHECK(ped->GetWeaponSlot(bad) == -1);
        CHECK(ped->GiveWeapon(bad, 99, false) == -1);
        ped->SetCurrentWeapon(bad);
        ped->GrantAmmo(bad, 10);
        ped->SetAmmo(bad, 10);
        ped->ClearWeapon(bad);
        CHECK(!ped->DoWeHaveWeaponAvailable(bad));
    }

    // Invalid slot indices passed to SetCurrentWeapon(int) are ignored.
    ped->SetCurrentWeapon(-1);
    ped->SetCurrentWeapon(-99);
    ped->SetCurrentWeapon(NUM_WEAPON_SLOTS);
    ped->SetCurrentWeapon(127);

    CHECK(ped->m_nCurrentWeapon == WEAPONSLOT_TYPE_HANDGUN);
    CHECK(playerData->m_nChosenWeapon == WEAPONSLOT_TYPE_HANDGUN);
    CHECK(ped->m_WeaponSlots[WEAPONSLOT_TYPE_HANDGUN].m_eWeaponType == WEAPONTYPE_PISTOL);
    CHECK(ped->m_WeaponSlots[WEAPONSLOT_TYPE_HANDGUN].m_nAmmoTotal == 50);
    CHECK(ped->m_WeaponSlots[WEAPONSLOT_TYPE_UNARMED].m_eWeaponType == WEAPONTYPE_UNARMED);
    CHECK(weaponInitCalls == initBefore);
    CHECK(weaponAddCalls == addBefore);
    CHECK(weaponRemoveCalls == removeBefore);
}

void TestShoppingGuards()
{
    CShopping::LoadStats();
    statCalls = 0;
    animDeletableCalls = 0;

    // Valid weapon key lookups return their stored shop entries.
    CHECK(CShopping::GetItemInShop(0) == WEAPONTYPE_PISTOL);
    CHECK(CShopping::GetPrice(WEAPONTYPE_PISTOL) == 200);
    CHECK(strcmp(CShopping::GetNameTag(WEAPONTYPE_PISTOL), "PISTOL") == 0);
    CHECK(CShopping::GetExtraInfo(WEAPONTYPE_PISTOL, 0) == 17);
    CHECK(CShopping::GetExtraInfo(WEAPONTYPE_PISTOL, 1) == 99);
    CHECK(!CShopping::HasPlayerBought(WEAPONTYPE_PISTOL));
    CShopping::SetPlayerHasBought(WEAPONTYPE_PISTOL);
    CHECK(CShopping::HasPlayerBought(WEAPONTYPE_PISTOL));

    // Out-of-range shop indices (such as MENU_NONE = -99) and missing keys stay safe.
    const uint32 haircutHash = 0x755B75B4u;
    CHECK(CShopping::GetItemInShop(-99) == 0);
    CHECK(CShopping::GetItemInShop(-1) == 0);
    CHECK(CShopping::GetItemInShop(1) == 0);
    CHECK(CShopping::GetPrice(haircutHash) == 0);
    CHECK(strcmp(CShopping::GetNameTag(haircutHash), "") == 0);
    CHECK(CShopping::GetExtraInfo(haircutHash, 0) == 0);
    CHECK(CShopping::GetExtraInfo(haircutHash, 1) == 0);
    CHECK(!CShopping::HasPlayerBought(haircutHash));
    CShopping::SetPlayerHasBought(haircutHash);
    CHECK(!CShopping::HasPlayerBought(haircutHash));

    CShopping::UpdateStats(-1, true);
    CShopping::UpdateStats(SHOPPING_MAX_BUYABLE_ITEMS, true);
    CHECK(statCalls == 0);
    CShopping::UpdateStats(0, true);
    CHECK(statCalls == 1);

    // Removing a loaded shop clears its name and handles invalid or empty sections cleanly.
    CShopping::RemoveLoadedShop();
    CHECK(CShopping::GetShopLoaded()[0] == '\0');
    CHECK(CShopping::GetPriceSectionFromName(NULL) == NoPrices);
    CHECK(animDeletableCalls == 1);
    CShopping::RemoveLoadedPrices();
    CHECK(animDeletableCalls == 1);
    CShopping::LoadPrices("invalid");
    CShopping::RemoveLoadedPrices();
    CHECK(CShopping::GetPriceSectionFromName(NULL) == NoPrices);
    CHECK(animDeletableCalls == 1);
}

void TestMenuSystemGuards()
{
    CMenuSystem::Initialise();
    CHECK(CMenuSystem::NumMenusInUse() == 0);

    // Two open menus exhaust MAX_NUM_MENUS and return MENU_NONE for a third.
    const uint8 first = CMenuSystem::CreateNewMenu(MENU_TYPE_STANDARD, "BARB", 29.0f, 95.0f, 180.0f, 1, true, true, 0);
    const uint8 second = CMenuSystem::CreateNewMenu(MENU_TYPE_STANDARD, "COST", 29.0f, 145.0f, 180.0f, 2, false, true, 0);
    const uint8 overflow = CMenuSystem::CreateNewMenu(MENU_TYPE_STANDARD, "AMMU", 29.0f, 95.0f, 180.0f, 1, true, true, 0);
    CHECK(first == 0);
    CHECK(second == 1);
    CHECK(overflow == (uint8)MENU_NONE);
    CHECK(CMenuSystem::CheckForSelected(overflow) == MENU_NONE);
    CHECK(CMenuSystem::CheckForAccept(overflow) == MENU_NONE);

    // Closing a slot nulls its pointer and rejects later mutations on closed slots.
    CMenuSystem::SwitchOffMenu(first);
    CHECK(!CMenuSystem::MenuInUse[first]);
    CHECK(MenuNumber[first] == NULL);

    char label[] = "DOLLAR";
    const uint8 badIds[] = {first, overflow, (uint8)MAX_NUM_MENUS};
    for (size_t i = 0; i < sizeof(badIds) / sizeof(badIds[0]); i++) {
        const uint8 id = badIds[i];
        CMenuSystem::ActivateOneItem(id, 0, true);
        CMenuSystem::HighlightOneItem(id, 0, true);
        CMenuSystem::InsertOneMenuItemWithNumber(id, 0, 0, label, 100, -1);
        CMenuSystem::InsertMenu(id, 0, "HDR", "A", NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL);
        CMenuSystem::SetColumnWidth(id, 0, 120);
        CMenuSystem::SetColumnOrientation(id, 0, 1);
        CMenuSystem::SetActiveMenuItem(id, 0);
        CHECK(CMenuSystem::GetCarColourFromGrid(id, 0) == 0);
    }

    // Out-of-bounds column, row, and grid colour indices on an active menu are ignored safely.
    CMenuSystem::ActivateOneItem(second, MAX_MENU_ITEMS, true);
    CMenuSystem::HighlightOneItem(second, MAX_MENU_ITEMS, true);
    CMenuSystem::InsertOneMenuItemWithNumber(second, MAX_MENU_COLUMNS, 0, label, 100, -1);
    CMenuSystem::InsertOneMenuItemWithNumber(second, 0, MAX_MENU_ITEMS, label, 100, -1);
    CMenuSystem::InsertMenu(second, MAX_MENU_COLUMNS, "HDR", "A", NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
                            NULL, NULL);
    CMenuSystem::SetColumnWidth(second, MAX_MENU_COLUMNS, 120);
    CMenuSystem::SetColumnOrientation(second, MAX_MENU_COLUMNS, 1);
    CHECK(CMenuSystem::GetCarColourFromGrid(second, NUM_GRID_CAR_COLOURS) == 0);

    // Initialise clears leaked menus so subsequent shop menus can open normally.
    CMenuSystem::Initialise();
    CHECK(CMenuSystem::NumMenusInUse() == 0);
    CHECK(MenuNumber[second] == NULL);
    const uint8 reopened =
        CMenuSystem::CreateNewMenu(MENU_TYPE_STANDARD, "AMMU", 29.0f, 95.0f, 180.0f, 1, true, true, 0);
    CHECK(reopened == 0);
    CMenuSystem::SwitchOffMenu(reopened);
    CHECK(CMenuSystem::NumMenusInUse() == 0);
}

}  // namespace

int main()
{
    TestWeaponInfoBounds();
    TestPedWeaponGuards();
    TestShoppingGuards();
    TestMenuSystemGuards();
    if (failures) {
        printf("shop_weapon_guard_3ds: %d failures\n", failures);
        return 1;
    }
    printf("shop_weapon_guard_3ds: OK\n");
    return 0;
}
