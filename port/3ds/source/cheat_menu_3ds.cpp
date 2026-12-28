#include "cheat_menu_3ds.h"

#include <string.h>

namespace {

const char *const kCategoryKeys[PORT_CHEAT_CAT_COUNT] = {
    "cheat.cat.player",
    "cheat.cat.weapons",
    "cheat.cat.vehicles",
    "cheat.cat.driving",
    "cheat.cat.weather",
    "cheat.cat.world",
};

// Working cheat catalog excluding empty stub 59 and unused slot 90.
// Button tokens use default 3DS bindings: A/B/X/Y, L/R, ZL/ZR, UP/DN/LT/RT.
const PortCheatMenuItem kCheatCatalog[] = {
    // Player (20 cheats)
    {3, PORT_CHEAT_CAT_PLAYER, false, "cheat.item.health_armor_money", "HESOYAM",
     "R ZR L A LT DN RT UP LT DN RT UP"},
    {4, PORT_CHEAT_CAT_PLAYER, false, "cheat.item.wanted_up", "OSRBLHH", "R R B ZR LT RT LT RT LT RT"},
    {5, PORT_CHEAT_CAT_PLAYER, false, "cheat.item.wanted_down", "ASNAEB", "R R B ZR UP DN UP DN UP DN"},
    {65, PORT_CHEAT_CAT_PLAYER, true, "cheat.item.never_wanted", "AEZAKMI", "B RT B RT LT X Y UP"},
    {66, PORT_CHEAT_CAT_PLAYER, false, "cheat.item.six_star_wanted", "LJSPQK", "B RT B RT LT X A DN"},
    {61, PORT_CHEAT_CAT_PLAYER, true, "cheat.item.invincible", "BAGUVIX", "DN A RT LT RT R RT DN UP Y"},
    {62, PORT_CHEAT_CAT_PLAYER, true, "cheat.item.infinite_oxygen", "CVWKXAM", "DN LT L DN DN ZR DN ZL DN"},
    {68, PORT_CHEAT_CAT_PLAYER, true, "cheat.item.never_hungry", "AEDUWNV", "X ZL R Y UP X ZL UP A"},
    {60, PORT_CHEAT_CAT_PLAYER, true, "cheat.item.super_jump", "LFGMHAL", "UP UP Y Y UP UP LT RT X ZR ZR"},
    {67, PORT_CHEAT_CAT_PLAYER, true, "cheat.item.super_punch", "IAVENJQ", "UP LT A Y R B B B ZL"},
    {71, PORT_CHEAT_CAT_PLAYER, true, "cheat.item.adrenaline", "MUNASEF", "A A X R L A DN LT A"},
    {63, PORT_CHEAT_CAT_PLAYER, false, "cheat.item.parachute", "AIYPWZQP", "LT RT L ZL R ZR ZR UP DN RT L"},
    {64, PORT_CHEAT_CAT_PLAYER, false, "cheat.item.jetpack", "ROCKETMAN", "LT RT L ZL R ZR UP DN LT RT"},
    {36, PORT_CHEAT_CAT_PLAYER, false, "cheat.item.max_fat", "BTCDBCB", "Y UP UP LT RT X B DN"},
    {37, PORT_CHEAT_CAT_PLAYER, false, "cheat.item.max_muscle", "JYSDSOD", "Y UP UP LT RT X B LT"},
    {38, PORT_CHEAT_CAT_PLAYER, false, "cheat.item.skinny", "KVGYZQK", "Y UP UP LT RT X B RT"},
    {79, PORT_CHEAT_CAT_PLAYER, true, "cheat.item.max_respect", "OGXSDAG", "L R Y DN ZR A L UP ZL ZL L L"},
    {80, PORT_CHEAT_CAT_PLAYER, true, "cheat.item.max_sex_appeal", "EHIBXQS", "B Y Y UP B R ZL UP Y L L L"},
    {81, PORT_CHEAT_CAT_PLAYER, false, "cheat.item.max_stamina", "VKYPQCF", NULL},
    {29, PORT_CHEAT_CAT_PLAYER, false, "cheat.item.suicide", "SZCMAWO", "RT ZL DN R LT LT R L ZL L"},

    // Weapons (9 cheats)
    {0, PORT_CHEAT_CAT_WEAPONS, false, "cheat.item.weapon_set_1", "LXGIWYL", "R ZR L ZR LT DN RT UP LT DN RT UP"},
    {1, PORT_CHEAT_CAT_WEAPONS, false, "cheat.item.weapon_set_2", "KJKSZPJ", "R ZR L ZR LT DN RT UP LT DN DN LT"},
    {2, PORT_CHEAT_CAT_WEAPONS, false, "cheat.item.weapon_set_3", "UZUMYMW", "R ZR L ZR LT DN RT UP LT DN DN DN"},
    {72, PORT_CHEAT_CAT_WEAPONS, true, "cheat.item.infinite_ammo", "WANRLTW", "L R X R LT ZR R LT X DN L L"},
    {82, PORT_CHEAT_CAT_WEAPONS, false, "cheat.item.hitman_skills", "NCSGDAG", "DN X A LT R ZR LT DN DN L L L"},
    {73, PORT_CHEAT_CAT_WEAPONS, true, "cheat.item.full_driveby", "OUIQDMW", "UP UP X ZL RT A R DN ZR B"},
    {76, PORT_CHEAT_CAT_WEAPONS, true, "cheat.item.recruit_9mm", "SJMAHPE", "DN X UP ZR ZR UP RT RT UP"},
    {77, PORT_CHEAT_CAT_WEAPONS, true, "cheat.item.recruit_ak47", "BMTPWHR", NULL},
    {78, PORT_CHEAT_CAT_WEAPONS, true, "cheat.item.recruit_rocket", "ZSOXFSQ", "ZR ZR ZR A ZL L ZR L DN A"},

    // Vehicles (17 cheats)
    {17, PORT_CHEAT_CAT_VEHICLES, false, "cheat.item.spawn_rhino", "AIWPRTON", "B B L B B B L ZL R Y B Y"},
    {50, PORT_CHEAT_CAT_VEHICLES, false, "cheat.item.spawn_hydra", "JUMPJET", "Y Y X B A L L DN UP"},
    {84, PORT_CHEAT_CAT_VEHICLES, false, "cheat.item.spawn_hunter", "OHDUDE", "B A L B B L B R ZR ZL L L"},
    {51, PORT_CHEAT_CAT_VEHICLES, false, "cheat.item.spawn_vortex", "KGGGDKP", "Y Y X B A L ZL DN DN"},
    {88, PORT_CHEAT_CAT_VEHICLES, false, "cheat.item.spawn_stuntplane", "URKQSRK", "B UP L ZL DN R L L LT LT A Y"},
    {89, PORT_CHEAT_CAT_VEHICLES, false, "cheat.item.spawn_monster", "AGBDLCID", "RT UP R R R DN Y Y A B L L"},
    {85, PORT_CHEAT_CAT_VEHICLES, false, "cheat.item.spawn_quad", "AKJJYGLC", "LT LT DN DN UP UP X B Y R ZR"},
    {86, PORT_CHEAT_CAT_VEHICLES, false, "cheat.item.spawn_tanker", "AMOMHRER", "R UP LT RT ZR UP RT X RT ZL L L"},
    {87, PORT_CHEAT_CAT_VEHICLES, false, "cheat.item.spawn_dozer", "EEGCYXT", "ZR L L RT RT UP UP A L LT"},
    {18, PORT_CHEAT_CAT_VEHICLES, false, "cheat.item.spawn_bloodring", "CQZIJMB", "DN R B ZL ZL A R L LT LT"},
    {19, PORT_CHEAT_CAT_VEHICLES, false, "cheat.item.spawn_rancher", NULL, "UP RT RT L RT UP X ZL"},
    {20, PORT_CHEAT_CAT_VEHICLES, false, "cheat.item.spawn_hotring_a", "PDNEJOH", "R B ZR RT L ZL A A X R"},
    {21, PORT_CHEAT_CAT_VEHICLES, false, "cheat.item.spawn_hotring_b", "VPJTQWV", "ZR L B RT L R RT UP B ZR"},
    {22, PORT_CHEAT_CAT_VEHICLES, false, "cheat.item.spawn_romero", "AQTBCODX", "DN ZR DN R ZL LT R L LT RT"},
    {23, PORT_CHEAT_CAT_VEHICLES, false, "cheat.item.spawn_stretch", "KRIJEBR", "ZR UP ZL LT LT R L B RT"},
    {24, PORT_CHEAT_CAT_VEHICLES, false, "cheat.item.spawn_trashmaster", "UBHYZHQ", "B R B R LT LT R L B RT"},
    {25, PORT_CHEAT_CAT_VEHICLES, false, "cheat.item.spawn_caddy", "RZHSUEW", "B L UP R ZL A R L B A"},

    // Driving (16 cheats)
    {26, PORT_CHEAT_CAT_DRIVING, false, "cheat.item.blow_up_cars", "CPKTNWT", "ZR ZL R L ZL ZR X Y B Y ZL L"},
    {27, PORT_CHEAT_CAT_DRIVING, true, "cheat.item.invisible_cars", "XICWMD", "Y L Y ZR X L L"},
    {28, PORT_CHEAT_CAT_DRIVING, true, "cheat.item.perfect_handling", "PGGOMOY", "Y R R LT R L ZR L"},
    {48, PORT_CHEAT_CAT_DRIVING, true, "cheat.item.flying_cars", "RIPAZHA", NULL},
    {35, PORT_CHEAT_CAT_DRIVING, true, "cheat.item.flying_boats", "AFSNMSMW", "ZR B UP L RT R RT UP X Y"},
    {34, PORT_CHEAT_CAT_DRIVING, true, "cheat.item.cars_on_water", NULL, "RT ZR B R ZL X R ZR"},
    {53, PORT_CHEAT_CAT_DRIVING, true, "cheat.item.all_nitro", "COXEFGU", "LT Y R L UP X Y DN B ZL L L"},
    {91, PORT_CHEAT_CAT_DRIVING, true, "cheat.item.taxi_nitro", NULL, "UP A Y A Y A X ZR RT"},
    {52, PORT_CHEAT_CAT_DRIVING, true, "cheat.item.smash_cars", "JCNRUAD", NULL},
    {54, PORT_CHEAT_CAT_DRIVING, true, "cheat.item.floating_cars", "BSXSGGC", NULL},
    {49, PORT_CHEAT_CAT_DRIVING, true, "cheat.item.super_bunny_hop", "JHJOECW", "Y X B B X B B L ZL ZL R ZR"},
    {83, PORT_CHEAT_CAT_DRIVING, false, "cheat.item.max_veh_skills", "VQIMAHA", "X ZL A R ZL ZL LT R RT L L L"},
    {32, PORT_CHEAT_CAT_DRIVING, true, "cheat.item.pink_cars", "LLQPFBN", "B L DN ZL LT A R L RT B"},
    {33, PORT_CHEAT_CAT_DRIVING, true, "cheat.item.black_cars", "IOWDLAC", "B ZL UP R LT A R L LT B"},
    {46, PORT_CHEAT_CAT_DRIVING, true, "cheat.item.junk_cars", "BGKGTJH", NULL},
    {47, PORT_CHEAT_CAT_DRIVING, true, "cheat.item.sports_cars", "GUSNHDE", "UP L R UP RT UP A ZL A L"},

    // Weather (12 cheats)
    {6, PORT_CHEAT_CAT_WEATHER, false, "cheat.item.weather_sunny", "AFZLLQLL", "ZR A L L ZL ZL ZL Y"},
    {7, PORT_CHEAT_CAT_WEATHER, false, "cheat.item.weather_very_sunny", "ICIKPYH", "ZR A L L ZL ZL ZL DN"},
    {8, PORT_CHEAT_CAT_WEATHER, false, "cheat.item.weather_overcast", "ALNSFMZO", "ZR A L L ZL ZL ZL X"},
    {9, PORT_CHEAT_CAT_WEATHER, false, "cheat.item.weather_rainy", "AUIFRVQS", "ZR A L L ZL ZL ZL B"},
    {10, PORT_CHEAT_CAT_WEATHER, false, "cheat.item.weather_foggy", "CFVFGMJ", "ZR A L L ZL ZL ZL A"},
    {57, PORT_CHEAT_CAT_WEATHER, false, "cheat.item.weather_storm", "MGHXYRM", NULL},
    {58, PORT_CHEAT_CAT_WEATHER, false, "cheat.item.weather_sandstorm", "CWJXUOC", "UP DN L L ZL ZL L ZL R ZR"},
    {55, PORT_CHEAT_CAT_WEATHER, true, "cheat.item.always_midnight", "XJVSNAJ", "X L R RT A UP L LT LT"},
    {56, PORT_CHEAT_CAT_WEATHER, true, "cheat.item.always_dusk", "OFVIAC", "LT LT ZL R RT X X L ZL A"},
    {11, PORT_CHEAT_CAT_WEATHER, true, "cheat.item.faster_clock", "YSOHNUL", "B B L X L X X X L Y B Y"},
    {12, PORT_CHEAT_CAT_WEATHER, false, "cheat.item.faster_gameplay", "PPGWJHT", "Y UP RT DN ZL L X"},
    {13, PORT_CHEAT_CAT_WEATHER, false, "cheat.item.slower_gameplay", "LIYOAAY", "Y UP RT DN X ZR R"},

    // World (16 cheats)
    {69, PORT_CHEAT_CAT_WORLD, true, "cheat.item.riot_mode", "IOJUFZN", NULL},
    {14, PORT_CHEAT_CAT_WORLD, true, "cheat.item.peds_riot", "AJLOJYQY", "DN LT UP LT A ZR R ZL L"},
    {15, PORT_CHEAT_CAT_WORLD, true, "cheat.item.peds_attack", "BAGOWPG", "DN UP UP UP A ZR R ZL ZL"},
    {16, PORT_CHEAT_CAT_WORLD, true, "cheat.item.armed_peds", "FOOOXFT", "ZR R A Y A Y UP DN"},
    {30, PORT_CHEAT_CAT_WORLD, true, "cheat.item.green_lights", "ZEIIVG", "RT R UP ZL ZL LT R L R R"},
    {31, PORT_CHEAT_CAT_WORLD, true, "cheat.item.mad_drivers", "YLTEICZ", "RT ZR UP UP ZR B X ZR L RT DN L"},
    {39, PORT_CHEAT_CAT_WORLD, true, "cheat.item.elvis_peds", "ASBHGRB", "L B Y L L X ZL UP DN LT"},
    {40, PORT_CHEAT_CAT_WORLD, true, "cheat.item.village_bounty", "BGLUAWML", NULL},
    {41, PORT_CHEAT_CAT_WORLD, true, "cheat.item.beach_party", "CIKGCGX", "UP UP DN DN X B L R Y DN"},
    {42, PORT_CHEAT_CAT_WORLD, true, "cheat.item.gangs_everywhere", "MROEMZH", NULL},
    {43, PORT_CHEAT_CAT_WORLD, true, "cheat.item.gang_control", "BIFBUZZ", "ZL UP R R LT R R ZR RT DN"},
    {44, PORT_CHEAT_CAT_WORLD, true, "cheat.item.ninja_theme", "AFPHULTL", NULL},
    {45, PORT_CHEAT_CAT_WORLD, true, "cheat.item.babe_magnet", "BEKKNQV", "X RT X X ZL A Y A Y"},
    {70, PORT_CHEAT_CAT_WORLD, true, "cheat.item.funhouse", "PRIEBJ", "Y Y L X X B X DN B"},
    {74, PORT_CHEAT_CAT_WORLD, true, "cheat.item.ghost_town", "THGLOJ", "A DN UP ZR DN Y L Y LT"},
    {75, PORT_CHEAT_CAT_WORLD, true, "cheat.item.country_theme", "FVTMNBZ", "L L R R ZL L ZR DN LT UP"},
};

const int kCheatCatalogCount = (int)(sizeof(kCheatCatalog) / sizeof(kCheatCatalog[0]));

bool RectContains(const PortBottomRect &r, int x, int y)
{
    return x >= r.x0 && x < r.x1 && y >= r.y0 && y < r.y1;
}

int MaxScrollTopForCategory(int cat)
{
    const int count = PortCheatMenuCategoryCount(cat);
    const int maxTop = count - PORT_CHEAT_PICKER_VISIBLE_ROWS;
    return maxTop > 0 ? maxTop : 0;
}

void EnsureSelectionVisible(PortCheatPickerState *state)
{
    const int count = PortCheatMenuCategoryCount(state->category);
    if (count <= 0) {
        state->selectedIndex = 0;
        state->scrollTop = 0;
        return;
    }
    if (state->selectedIndex < 0)
        state->selectedIndex = 0;
    if (state->selectedIndex >= count)
        state->selectedIndex = count - 1;

    if (state->selectedIndex < state->scrollTop)
        state->scrollTop = state->selectedIndex;
    const int visibleEnd = state->scrollTop + PORT_CHEAT_PICKER_VISIBLE_ROWS - 1;
    if (state->selectedIndex > visibleEnd)
        state->scrollTop = state->selectedIndex - (PORT_CHEAT_PICKER_VISIBLE_ROWS - 1);

    const int maxTop = MaxScrollTopForCategory(state->category);
    if (state->scrollTop < 0)
        state->scrollTop = 0;
    if (state->scrollTop > maxTop)
        state->scrollTop = maxTop;
}

void ClearPressed(PortCheatPickerState *state)
{
    state->pressedRegion = PORT_CHEAT_PICKER_REGION_NONE;
    state->pressedIndex = -1;
}

void MixHash(uint32_t *h, uint32_t v)
{
    *h ^= v;
    *h *= 16777619u;
}

}  // namespace

int PortCheatMenuCount()
{
    return kCheatCatalogCount;
}

const PortCheatMenuItem *PortCheatMenuItemAt(int idx)
{
    if (idx < 0 || idx >= kCheatCatalogCount)
        return NULL;
    return &kCheatCatalog[idx];
}

const PortCheatMenuItem *PortCheatMenuFindByCheatId(uint8_t cheatId)
{
    for (int i = 0; i < kCheatCatalogCount; i++) {
        if (kCheatCatalog[i].cheatId == cheatId)
            return &kCheatCatalog[i];
    }
    return NULL;
}

int PortCheatMenuCategoryCount(int cat)
{
    if (cat < 0 || cat >= PORT_CHEAT_CAT_COUNT)
        return 0;
    int count = 0;
    for (int i = 0; i < kCheatCatalogCount; i++) {
        if ((int)kCheatCatalog[i].category == cat)
            count++;
    }
    return count;
}

const PortCheatMenuItem *PortCheatMenuCategoryItem(int cat, int indexInCat)
{
    if (cat < 0 || cat >= PORT_CHEAT_CAT_COUNT || indexInCat < 0)
        return NULL;
    int cur = 0;
    for (int i = 0; i < kCheatCatalogCount; i++) {
        if ((int)kCheatCatalog[i].category != cat)
            continue;
        if (cur == indexInCat)
            return &kCheatCatalog[i];
        cur++;
    }
    return NULL;
}

const char *PortCheatMenuCategoryKey(int cat)
{
    if (cat < 0 || cat >= PORT_CHEAT_CAT_COUNT)
        return "";
    return kCategoryKeys[cat];
}

void PortCheatPickerBuildLayout(PortCheatPickerLayout *out)
{
    if (!out)
        return;
    memset(out, 0, sizeof(*out));

    // Two rows of three 106x20 tabs spanning the 320px top bar.
    for (int r = 0; r < PORT_CHEAT_PICKER_TAB_ROWS; r++) {
        const int y0 = (r == 0) ? 0 : 22;
        const int y1 = y0 + 20;
        for (int c = 0; c < PORT_CHEAT_PICKER_TAB_COLS; c++) {
            const int x0 = c * 107;
            const int x1 = x0 + 106;
            const int idx = r * PORT_CHEAT_PICKER_TAB_COLS + c;
            out->tabRects[idx].x0 = x0;
            out->tabRects[idx].y0 = y0;
            out->tabRects[idx].x1 = x1;
            out->tabRects[idx].y1 = y1;
        }
    }

    // Five 31px list rows plus a right-side scroll strip.
    out->listAreaRect.x0 = 6;
    out->listAreaRect.y0 = 46;
    out->listAreaRect.x1 = 288;
    out->listAreaRect.y1 = 46 + PORT_CHEAT_PICKER_VISIBLE_ROWS * PORT_CHEAT_PICKER_ROW_HEIGHT;
    for (int i = 0; i < PORT_CHEAT_PICKER_VISIBLE_ROWS; i++) {
        out->rowRects[i].x0 = 6;
        out->rowRects[i].y0 = 46 + i * PORT_CHEAT_PICKER_ROW_HEIGHT;
        out->rowRects[i].x1 = 288;
        out->rowRects[i].y1 = out->rowRects[i].y0 + PORT_CHEAT_PICKER_ROW_HEIGHT;
    }

    out->scrollUpRect.x0 = 292;
    out->scrollUpRect.y0 = 46;
    out->scrollUpRect.x1 = 314;
    out->scrollUpRect.y1 = 82;

    out->scrollTrackRect.x0 = 292;
    out->scrollTrackRect.y0 = 84;
    out->scrollTrackRect.x1 = 314;
    out->scrollTrackRect.y1 = 164;

    out->scrollDownRect.x0 = 292;
    out->scrollDownRect.y0 = 166;
    out->scrollDownRect.x1 = 314;
    out->scrollDownRect.y1 = 202;

    // Footer actions: BACK, KEYBOARD, ACTIVATE.
    out->backRect.x0 = 4;
    out->backRect.y0 = 206;
    out->backRect.x1 = 94;
    out->backRect.y1 = 238;

    out->keyboardRect.x0 = 98;
    out->keyboardRect.y0 = 206;
    out->keyboardRect.x1 = 214;
    out->keyboardRect.y1 = 238;

    out->activateRect.x0 = 218;
    out->activateRect.y0 = 206;
    out->activateRect.x1 = 316;
    out->activateRect.y1 = 238;
}

void PortCheatPickerComputeThumbRect(const PortCheatPickerLayout &layout, const PortCheatPickerState &state,
                                     PortBottomRect *outThumb)
{
    if (!outThumb)
        return;
    const PortBottomRect &track = layout.scrollTrackRect;
    const int trackH = track.y1 - track.y0;
    const int count = PortCheatMenuCategoryCount(state.category);
    if (trackH <= 0 || count <= PORT_CHEAT_PICKER_VISIBLE_ROWS) {
        *outThumb = track;
        return;
    }

    int thumbH = (trackH * PORT_CHEAT_PICKER_VISIBLE_ROWS) / count;
    if (thumbH < 14)
        thumbH = 14;
    if (thumbH > trackH)
        thumbH = trackH;

    const int maxTop = count - PORT_CHEAT_PICKER_VISIBLE_ROWS;
    int top = state.scrollTop;
    if (top < 0)
        top = 0;
    if (top > maxTop)
        top = maxTop;

    const int travel = trackH - thumbH;
    const int y0 = track.y0 + (maxTop > 0 ? (travel * top) / maxTop : 0);
    outThumb->x0 = track.x0 + 2;
    outThumb->y0 = y0;
    outThumb->x1 = track.x1 - 2;
    outThumb->y1 = y0 + thumbH;
}

void PortCheatPickerInit(PortCheatPickerState *state)
{
    if (!state)
        return;
    memset(state, 0, sizeof(*state));
    state->pressedRegion = PORT_CHEAT_PICKER_REGION_NONE;
    state->pressedIndex = -1;
    state->pendingActivateCheatId = -1;
}

void PortCheatPickerResetOnOpen(PortCheatPickerState *state)
{
    if (!state)
        return;
    state->category = PORT_CHEAT_CAT_PLAYER;
    state->selectedIndex = 0;
    state->scrollTop = 0;
    ClearPressed(state);
    state->touchDown = false;
    state->pendingActivateCheatId = -1;
    state->pendingSwitchKeyboard = false;
    state->pendingBack = false;
    state->editCounter++;
}

bool PortCheatPickerSetCategory(PortCheatPickerState *state, int cat)
{
    if (!state || cat < 0 || cat >= PORT_CHEAT_CAT_COUNT)
        return false;
    if (state->category == cat && state->selectedIndex == 0 && state->scrollTop == 0)
        return false;
    state->category = cat;
    state->selectedIndex = 0;
    state->scrollTop = 0;
    state->editCounter++;
    return true;
}

bool PortCheatPickerStepCategory(PortCheatPickerState *state, int delta)
{
    if (!state || delta == 0)
        return false;
    int next = (state->category + delta) % PORT_CHEAT_CAT_COUNT;
    if (next < 0)
        next += PORT_CHEAT_CAT_COUNT;
    state->category = next;
    state->selectedIndex = 0;
    state->scrollTop = 0;
    state->editCounter++;
    return true;
}

bool PortCheatPickerMoveSelection(PortCheatPickerState *state, int delta)
{
    if (!state || delta == 0)
        return false;
    const int count = PortCheatMenuCategoryCount(state->category);
    if (count <= 0)
        return false;
    int next = (state->selectedIndex + delta) % count;
    if (next < 0)
        next += count;
    if (next == state->selectedIndex)
        return false;
    state->selectedIndex = next;
    EnsureSelectionVisible(state);
    state->editCounter++;
    return true;
}

bool PortCheatPickerScroll(PortCheatPickerState *state, int delta)
{
    if (!state || delta == 0)
        return false;
    const int count = PortCheatMenuCategoryCount(state->category);
    const int maxTop = MaxScrollTopForCategory(state->category);
    int nextTop = state->scrollTop + delta;
    if (nextTop < 0)
        nextTop = 0;
    if (nextTop > maxTop)
        nextTop = maxTop;
    if (nextTop == state->scrollTop)
        return false;
    state->scrollTop = nextTop;

    // Keep selection inside the visible window so ACTIVATE never hits a hidden row.
    if (state->selectedIndex < state->scrollTop)
        state->selectedIndex = state->scrollTop;
    const int lastVisible = state->scrollTop + PORT_CHEAT_PICKER_VISIBLE_ROWS - 1;
    const int clampedLast = (lastVisible < count) ? lastVisible : (count - 1);
    if (clampedLast >= 0 && state->selectedIndex > clampedLast)
        state->selectedIndex = clampedLast;
    state->editCounter++;
    return true;
}

PortCheatPickerRegion PortCheatPickerHitTest(const PortCheatPickerLayout &layout, int x, int y, int *outIndex)
{
    if (outIndex)
        *outIndex = -1;
    if (x < 0 || x >= PORT_CHEAT_MENU_WIDTH || y < 0 || y >= PORT_CHEAT_MENU_HEIGHT)
        return PORT_CHEAT_PICKER_REGION_NONE;

    for (int i = 0; i < PORT_CHEAT_PICKER_TAB_COUNT; i++) {
        if (RectContains(layout.tabRects[i], x, y)) {
            if (outIndex)
                *outIndex = i;
            return PORT_CHEAT_PICKER_REGION_TAB;
        }
    }

    for (int i = 0; i < PORT_CHEAT_PICKER_VISIBLE_ROWS; i++) {
        if (RectContains(layout.rowRects[i], x, y)) {
            if (outIndex)
                *outIndex = i;
            return PORT_CHEAT_PICKER_REGION_ROW;
        }
    }

    if (RectContains(layout.scrollUpRect, x, y))
        return PORT_CHEAT_PICKER_REGION_SCROLL_UP;
    if (RectContains(layout.scrollTrackRect, x, y))
        return PORT_CHEAT_PICKER_REGION_SCROLL_TRACK;
    if (RectContains(layout.scrollDownRect, x, y))
        return PORT_CHEAT_PICKER_REGION_SCROLL_DOWN;

    if (RectContains(layout.backRect, x, y))
        return PORT_CHEAT_PICKER_REGION_BACK;
    if (RectContains(layout.keyboardRect, x, y))
        return PORT_CHEAT_PICKER_REGION_KEYBOARD;
    if (RectContains(layout.activateRect, x, y))
        return PORT_CHEAT_PICKER_REGION_ACTIVATE;

    return PORT_CHEAT_PICKER_REGION_NONE;
}

void PortCheatPickerTouchDown(const PortCheatPickerLayout &layout, PortCheatPickerState *state, int x, int y)
{
    if (!state)
        return;
    int hitIdx = -1;
    const PortCheatPickerRegion region = PortCheatPickerHitTest(layout, x, y, &hitIdx);
    state->touchDown = true;
    state->pressedRegion = region;
    state->pressedIndex = hitIdx;
    state->editCounter++;
}

void PortCheatPickerTouchMove(const PortCheatPickerLayout &layout, PortCheatPickerState *state, int x, int y)
{
    if (!state || !state->touchDown)
        return;
    int hitIdx = -1;
    const PortCheatPickerRegion region = PortCheatPickerHitTest(layout, x, y, &hitIdx);
    if (region != state->pressedRegion || hitIdx != state->pressedIndex) {
        state->pressedRegion = region;
        state->pressedIndex = hitIdx;
        state->editCounter++;
    }
}

PortCheatPickerEvent PortCheatPickerTouchUp(const PortCheatPickerLayout &layout, PortCheatPickerState *state, int x,
                                            int y)
{
    if (!state || !state->touchDown)
        return PORT_CHEAT_PICKER_EVENT_NONE;
    state->touchDown = false;
    int hitIdx = -1;
    const PortCheatPickerRegion region = PortCheatPickerHitTest(layout, x, y, &hitIdx);
    ClearPressed(state);
    state->editCounter++;

    switch (region) {
    case PORT_CHEAT_PICKER_REGION_TAB:
        if (PortCheatPickerSetCategory(state, hitIdx))
            return PORT_CHEAT_PICKER_EVENT_CATEGORY;
        return PORT_CHEAT_PICKER_EVENT_NONE;

    case PORT_CHEAT_PICKER_REGION_ROW: {
        const int targetIdx = state->scrollTop + hitIdx;
        const PortCheatMenuItem *item = PortCheatMenuCategoryItem(state->category, targetIdx);
        if (!item)
            return PORT_CHEAT_PICKER_EVENT_NONE;
        state->selectedIndex = targetIdx;
        EnsureSelectionVisible(state);
        state->pendingActivateCheatId = (int)item->cheatId;
        return PORT_CHEAT_PICKER_EVENT_ACTIVATE;
    }

    case PORT_CHEAT_PICKER_REGION_SCROLL_UP:
        return PortCheatPickerScroll(state, -1) ? PORT_CHEAT_PICKER_EVENT_SCROLL : PORT_CHEAT_PICKER_EVENT_NONE;

    case PORT_CHEAT_PICKER_REGION_SCROLL_DOWN:
        return PortCheatPickerScroll(state, 1) ? PORT_CHEAT_PICKER_EVENT_SCROLL : PORT_CHEAT_PICKER_EVENT_NONE;

    case PORT_CHEAT_PICKER_REGION_SCROLL_TRACK: {
        PortBottomRect thumb;
        PortCheatPickerComputeThumbRect(layout, *state, &thumb);
        const int thumbCenter = (thumb.y0 + thumb.y1) / 2;
        const int step = (y < thumbCenter) ? -PORT_CHEAT_PICKER_VISIBLE_ROWS : PORT_CHEAT_PICKER_VISIBLE_ROWS;
        return PortCheatPickerScroll(state, step) ? PORT_CHEAT_PICKER_EVENT_SCROLL : PORT_CHEAT_PICKER_EVENT_NONE;
    }

    case PORT_CHEAT_PICKER_REGION_BACK:
        state->pendingBack = true;
        return PORT_CHEAT_PICKER_EVENT_BACK;

    case PORT_CHEAT_PICKER_REGION_KEYBOARD:
        state->pendingSwitchKeyboard = true;
        return PORT_CHEAT_PICKER_EVENT_KEYBOARD;

    case PORT_CHEAT_PICKER_REGION_ACTIVATE: {
        const PortCheatMenuItem *item = PortCheatMenuCategoryItem(state->category, state->selectedIndex);
        if (!item)
            return PORT_CHEAT_PICKER_EVENT_NONE;
        state->pendingActivateCheatId = (int)item->cheatId;
        return PORT_CHEAT_PICKER_EVENT_ACTIVATE;
    }

    default:
        return PORT_CHEAT_PICKER_EVENT_NONE;
    }
}

void PortCheatPickerTouchCancel(PortCheatPickerState *state)
{
    if (!state)
        return;
    state->touchDown = false;
    ClearPressed(state);
    state->editCounter++;
}

uint32_t PortCheatPickerRenderHash(const PortCheatPickerState &state, uint64_t activeMaskLo, uint64_t activeMaskHi,
                                   bool statusVisible)
{
    uint32_t h = 2166136261u;
    MixHash(&h, (uint32_t)(state.category + 1));
    MixHash(&h, (uint32_t)(state.selectedIndex + 17));
    MixHash(&h, (uint32_t)(state.scrollTop + 31));
    MixHash(&h, (uint32_t)state.pressedRegion);
    MixHash(&h, (uint32_t)(state.pressedIndex + 13));
    MixHash(&h, state.touchDown ? 1u : 0u);
    MixHash(&h, state.editCounter);
    MixHash(&h, (uint32_t)(activeMaskLo & 0xFFFFFFFFu));
    MixHash(&h, (uint32_t)(activeMaskLo >> 32));
    MixHash(&h, (uint32_t)(activeMaskHi & 0xFFFFFFFFu));
    MixHash(&h, (uint32_t)(activeMaskHi >> 32));
    MixHash(&h, statusVisible ? 1u : 0u);
    return h;
}
