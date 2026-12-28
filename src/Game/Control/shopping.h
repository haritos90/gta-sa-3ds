// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"

// The shopping tables' sizes: the prices of the section loaded, the price
// modifiers the script sets, the loaded shop's name and items, and the buyable
// items LoadStats reads (their keys, stat changes and bought flags); a price's
// name tag is a text key. Real names unknown: Android has the literals
#define SHOPPING_MAX_PRICES 300         // real name unknown
#define SHOPPING_MAX_PRICE_MODIFIERS 20 // real name unknown
#define SHOPPING_SHOP_NAME_SIZE 24      // real name unknown
#define SHOPPING_MAX_ITEMS_IN_SHOP 300  // real name unknown
#define SHOPPING_MAX_BUYABLE_ITEMS 560  // real name unknown
#define SHOPPING_NAME_TAG_SIZE 8        // real name unknown

class CMultiBuilding;
class CVehicle;

enum ObjectPriceSection {
  NoPrices,
  CarModsPrices,
  CarPaintJobPrices,
  FurniturePrices,
  ClothesPrices,
  HaircutPrices,
  TattoosPrices,
  GiftsPrices,
  FoodPrices,
  WeaponsPrices,
  PropertyPrices,
  NumberOfPrices,
};

class CShopping {
  static int32 ms_priceSectionLoaded;
  static int32 ms_numPrices;

public:
  struct ItemPrice {
    uint32 key;
    uint32 price;
    union {
      struct {
        uint32 ammo;
      } weapon;
      struct {
        uint32 modelKey;
        uint32 type;
      } clothes;
      struct {
        uint32 type1;
        uint32 texKey;
      } tattoos;
      struct {
        int32 extra1;
        int32 extra2;
      } general;
    };
    char nameTag[SHOPPING_NAME_TAG_SIZE];
  };

private:
  static CShopping::ItemPrice ms_prices[SHOPPING_MAX_PRICES];
  static int32 ms_numPriceModifiers;

public:
  struct PriceModifier {
    uint32 key;
    uint32 price;
  };

private:
  static CShopping::PriceModifier
      ms_priceModifiers[SHOPPING_MAX_PRICE_MODIFIERS];
  static int32 ms_shopType;
  static char ms_shopLoaded[SHOPPING_SHOP_NAME_SIZE];
  static int32 ms_numItemsInShop;
  static uint32 ms_shopContents[SHOPPING_MAX_ITEMS_IN_SHOP];
  static const char *ms_sectionNames[];
  static uint32 ms_numBuyableItems;
  static uint32 ms_keys[SHOPPING_MAX_BUYABLE_ITEMS];

public:
  struct StatModifier {
    int8 stat1;
    int8 stat1Change;
    int8 stat2;
    int8 stat2Change;
  };

private:
  static CShopping::StatModifier ms_statModifiers[SHOPPING_MAX_BUYABLE_ITEMS];
  static bool ms_bHasBought[SHOPPING_MAX_BUYABLE_ITEMS];

public:
  static void Init();
  static void ShutdownForRestart();
  static void LoadPrices(const char *pSectionName);
  static void LoadShop(const char *pShopName);
  static void LoadStats();
  static int32 GetPrice(uint32 key);
  static void Buy(uint32 key, int32 extraInfo);
  static void IncrementStat(int32 statIndex, int32 change);
  static void IncrementStat2(int32 stat, int32 change);
  static void UpdateStats(int32 index, bool bIncrement);
  static int32 GetExtraInfo(uint32 key, int32 index);
  static const char *GetNameTag(uint32 key);
  // inline: script10.cpp's copies are at shopping.h:95 and :96
  static int32 GetNumItemsInShop() { return ms_numItemsInShop; }
  static int32 GetItemInShop(int32 index) {
#ifdef PLATFORM_3DS
    if (index < 0 || index >= ms_numItemsInShop)
      return 0;
#endif
    return ms_shopContents[index];
  }
  static const char *GetShopLoaded() { return ms_shopLoaded; }
  static void RemoveLoadedShop();
  static void RemoveLoadedPrices();
  static int32 GetPriceSectionFromName(const char *pSectionName);
  // inline: its users' copies are at shopping.h:103
  static const char *GetPriceSectionName(int32 i) { return ms_sectionNames[i]; }
  static void SetCurrentProperty(CMultiBuilding *pProperty);
  static void StoreClothesState();
  static void RestoreClothesState();
  static void StoreVehicleMods();
  static void RestoreVehicleMods();
  static void SetPlayerHasBought(uint32 key);
  static bool HasPlayerBought(uint32 key);
  static void AddPriceModifier(const char *pName, const char *pSection,
                               int32 price);
  static void AddPriceModifier(uint32 key, int32 price);
  static void RemovePriceModifier(const char *pName, const char *pSection);
  static void RemovePriceModifier(uint32 key);
  static bool Save();
  static bool Load();

private:
  static uint32 GetKey(const char *pTag, int32 section);
  static int32 FindItem(uint32 key);
  static int32 GetItemIndex(uint32 key);
  static bool FindSection(s_native fid, const char *pSectionName);
  static const char *GetNextSection(s_native fid);
  static bool FindSectionInSection(s_native fid, const char *pParentSectionName,
                                   const char *pSectionName);
};

int32 GetStatFromChangingStatIndex(int32 index);
int32 GetChangingStatIndex(const char *pString);
bool IsValidModForVehicle(uint32 modelId, CVehicle *pVehicle);
