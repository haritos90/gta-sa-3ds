// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Animation/AnimManagerData.h"
#include "../Core/dma.h"

class CPedClothesDesc;
class CPlayerPed;

enum ePlayerClothesModels
{
    CLOTHES_SHIRT,
    CLOTHES_HEAD,
    CLOTHES_HANDS,
    CLOTHES_TROUSERS,
    CLOTHES_SHOES,
    CLOTHES_NECKLACE,
    CLOTHES_WATCH,
    CLOTHES_GLASSES,
    CLOTHES_HAT,
    CLOTHES_EXTRA1,
    CLOTHES_MAX_MODELS,
};

enum ePlayerClothesTextures
{
    CLOTHES_TEX_SHIRT,
    CLOTHES_TEX_HEAD,
    CLOTHES_TEX_TROUSERS,
    CLOTHES_TEX_SHOES,
    CLOTHES_TEX_TATTOOS1,
    CLOTHES_TEX_TATTOOS2,
    CLOTHES_TEX_TATTOOS3,
    CLOTHES_TEX_TATTOOS4,
    CLOTHES_TEX_TATTOOS5,
    CLOTHES_TEX_TATTOOS6,
    CLOTHES_TEX_TATTOOS7,
    CLOTHES_TEX_TATTOOS8,
    CLOTHES_TEX_TATTOOS9,
    CLOTHES_TEX_NECKLACE,
    CLOTHES_TEX_WATCH,
    CLOTHES_TEX_GLASSES,
    CLOTHES_TEX_HAT,
    CLOTHES_TEX_EXTRA1,
    CLOTHES_MAX_TEXTURES,
};

enum ePlayerClothesRules
{
    CUTSCENE_REPLACE,
    CLOTHES_REPLACE,
    CLOTHES_TEXTURE,
    HIDE_CLOTHES,
    IGNORE_REMOVE,
    IGNORE_ADD,
    EXCLUSIVE_REMOVE,
    EXCLUSIVE_ADD,
};

// the rules clothes.dat can give (CClothes::ms_clothesRules' words)
#define MAX_CLOTHES_RULES 600  // real name unknown

// GetPlayerMotionGroupToLoad: the fat or muscle stat past which the player walks fat or muscular
#define CLOTHES_MOTION_STAT_THRESHOLD 500.0f  // real name unknown

class CPedClothesDesc
{
    friend class CSaveLayoutCheck;  // saved whole: its layout is PC's (SaveLayout.cpp)

    uint32 modelsKeyArray[CLOTHES_MAX_MODELS];
    uint32 texturesKeyArray[CLOTHES_MAX_TEXTURES];
    float m_fatStat;
    float m_strengthStat;
public:
    CPedClothesDesc();
    void Initialise();
    void SetTextureAndModel(uint32 tex, uint32 model, int32 texType);
    void SetTextureAndModel(const char *pTex, const char *pModel, int32 texType);
    void SetModel(uint32 model, int32 modelType);
    void SetModel(const char *pModel, int32 modelType);
    uint32 GetModel(int32 model) const { return modelsKeyArray[model]; }
    uint32 GetTexture(int32 tex) const { return texturesKeyArray[tex]; }
    uint32 *GetModelKeyArray() { return modelsKeyArray; }
    uint32 *GetTextureKeyArray() { return texturesKeyArray; }
    void SetFatStat(float value) { m_fatStat = value; }
    float GetFatStat() const { return m_fatStat; }
    void SetStrengthStat(float value) { m_strengthStat = value; }
    float GetStrengthStat() const { return m_strengthStat; }
    bool GetIsWearingBalaclava();
    bool HasVisibleNewHairCut(int nType);
    bool HasVisibleTattoo();
    bool operator!=(const CPedClothesDesc &) const;
};

class CClothesBuilder;

class CClothes
{
    // not in the DWARF (friends never are): CClothesBuilder reads the rules and the image id
    friend class CClothesBuilder;

    static uint32 ms_clothesRules[MAX_CLOTHES_RULES];
    static uint32 ms_numRuleTags;
    static int32 ms_clothesImageId;
public:
    static void RebuildPlayer(CPlayerPed *pPlayer, bool bForReplay);
    static void RebuildCutscenePlayer(CPlayerPed *pPlayer, int32 modelId);
    static void ConstructPedModel(uint32 modelId, CPedClothesDesc &clothesDesc, const CPedClothesDesc *pOldClothesDesc,
                                  bool bCutsceneVersion);
    static void Test();
    static void RenderTest();
    static void RebuildPlayerIfNeeded(CPlayerPed *pPlayer);
    static void Init();
    static AssocGroupId GetDefaultPlayerMotionGroup();
    static AssocGroupId GetPlayerMotionGroupToLoad();
    static void RequestMotionGroupAnims();
    static ePlayerClothesModels GetTextureDependency(int32 tex);
    static ePlayerClothesTextures GetDependentTexture(int32 model);
    static void LoadClothesFile();
#ifdef PLATFORM_3DS
    static void LoadWaitingTextures();
    // The archive has no number before Init, and 0 is another archive's.
    static bool IsClothesImage(int32 imageId) { return ms_clothesImageId != 0 && imageId == ms_clothesImageId; }
#endif
};
