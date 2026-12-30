#include <stdio.h>
#include <string.h>

#include "FrontEnd/Menus.h"

namespace {

#include "screen_overrides.inc"

int failures = 0;

void Check(bool ok, const char *what, int line)
{
    if (!ok) {
        fprintf(stderr, "FAIL line %d: %s\n", line, what);
        failures++;
    }
}

#define CHECK(expr) Check((expr), #expr, __LINE__)

const sMenuScreen *FindOverride(int screenId)
{
    const size_t count = sizeof(kScreenOverrides) / sizeof(kScreenOverrides[0]);
    for (size_t i = 0; i < count; i++) {
        if ((int)kScreenOverrides[i].screen == screenId)
            return &kScreenOverrides[i].page;
    }
    return NULL;
}

int CountActiveEntries(const sMenuScreen *page)
{
    int count = 0;
    for (int i = 0; i < NUM_MENU_ENTRIES; i++) {
        if (page->m_aEntries[i].m_nAction == MENUOPT_NONE)
            break;
        count++;
    }
    return count;
}

bool HasOptionOnScreen(const sMenuScreen *page, int opt)
{
    if (!page)
        return false;
    for (int i = 0; i < NUM_MENU_ENTRIES; i++) {
        if (page->m_aEntries[i].m_nAction == MENUOPT_NONE)
            break;
        if (page->m_aEntries[i].m_nAction == opt)
            return true;
    }
    return false;
}

void CheckParentLink(int childScreenId, int expectedParentScreen, int expectedParentOption)
{
    const sMenuScreen *child = FindOverride(childScreenId);
    const sMenuScreen *parent = FindOverride(expectedParentScreen);
    CHECK(child != NULL && parent != NULL);
    if (!child || !parent)
        return;
    CHECK((int)child->m_nParentScreen == expectedParentScreen);
    CHECK((int)child->m_nParentOption == expectedParentOption);
    CHECK(expectedParentOption >= 0 && expectedParentOption < NUM_MENU_ENTRIES);
    if (expectedParentOption >= 0 && expectedParentOption < NUM_MENU_ENTRIES) {
        CHECK((int)parent->m_aEntries[expectedParentOption].m_nTargetMenu == childScreenId);
    }
}

void CheckReachabilityFromOptions()
{
    bool visitedScreen[NUM_MENU_SCREENS];
    bool seenOption[256];
    memset(visitedScreen, 0, sizeof(visitedScreen));
    memset(seenOption, 0, sizeof(seenOption));

    int queue[NUM_MENU_SCREENS];
    int qHead = 0;
    int qTail = 0;
    visitedScreen[SCR_OPTIONS] = true;
    queue[qTail++] = SCR_OPTIONS;

    while (qHead < qTail) {
        const int screenId = queue[qHead++];
        const sMenuScreen *page = FindOverride(screenId);
        if (!page)
            continue;

        const int entryCount = CountActiveEntries(page);
        const bool isCustomScreen =
            (screenId == SCR_UPDATE || screenId == SCR_3DS_BUTTON_MAP || screenId == SCR_3DS_GYRO ||
             screenId == SCR_3DS_CHEATS);
        if (isCustomScreen)
            CHECK(entryCount == 0);
        else
            CHECK(entryCount > 0 && entryCount <= NUM_MENU_ENTRIES);

        int prevY = -1;
        for (int i = 0; i < entryCount; i++) {
            const sMenuEntry &e = page->m_aEntries[i];
            seenOption[e.m_nAction] = true;

            // Verify key fits within 7 chars + NUL and non-zero Y rows advance strictly downward.
            CHECK(strlen(e.m_szName) < MENU_TEXT_KEY_LENGTH);
            if (e.m_nY > 0) {
                if (prevY > 0)
                    CHECK(e.m_nY - prevY >= 26);
                prevY = e.m_nY;
            }

            if (e.m_nAction == MENUOPT_JUMP || e.m_nAction == MENUOPT_3DS_BUTTON_MAP ||
                e.m_nAction == MENUOPT_GYRO_CALIBRATE || e.m_nAction == MENUOPT_UPDATE_OPEN) {
                const int target = (int)e.m_nTargetMenu;
                if (target >= 0 && target < NUM_MENU_SCREENS && !visitedScreen[target]) {
                    visitedScreen[target] = true;
                    queue[qTail++] = target;
                }
            }
        }
    }

    // All Settings pages must be reachable from SCR_OPTIONS.
    const int requiredScreens[] = {
        SCR_OPTIONS,
        SCR_DISPLAY,
        SCR_DEFAULT_DISPLAY,
        SCR_DISPLAY_ADVANCED,
        SCR_DEFAULT_GRAPHICS,
        SCR_3DS_EFFECTS,
        SCR_3DS_WORLD,
        SCR_3DS_PERF,
        SCR_AUDIO,
        SCR_AUDIO_MP3,
        SCR_CONTROLLER_CONFIG_PC,
        SCR_CONTROLLER_JOYPADSETTINGS,
        SCR_3DS_STICK_MAP,
        SCR_3DS_BUTTON_MAP,
        SCR_3DS_GYRO,
        SCR_LANGUAGE,
        SCR_UPDATE,
    };
    for (size_t i = 0; i < sizeof(requiredScreens) / sizeof(requiredScreens[0]); i++)
        CHECK(visitedScreen[requiredScreens[i]]);

    // Every setting from the previous pages plus every new preset/graphics/world/perf row must be reachable.
    const int requiredOptions[] = {
        // Display & HUD
        MENUOPT_SLIDER_BRIGHTNESS,
        MENUOPT_3DS_BOTTOM_BRIGHTNESS,
        MENUOPT_3DS_BOTTOM_SCREEN,
        MENUOPT_3DS_TOP_HUD,
        MENUOPT_RADAR_MODE,
        MENUOPT_HUD_MODE,
        MENUOPT_ONOFF_SUBTITLES,
        MENUOPT_ONOFF_LEGEND,
        MENUOPT_ONOFF_GALLERY,
        // Graphics Hub
        MENUOPT_3DS_GFX_PRESET,
        MENUOPT_3DS_GAME_PRESET,
        MENUOPT_SLIDER_LOD,
        MENUOPT_ONOFF_FRAME,
        MENUOPT_ONOFF_FPS_COUNTER,
        MENUOPT_3DS_GFX_CANCEL,
        // Effects & Shadows
        MENUOPT_3DS_LIGHTING,
        MENUOPT_ONOFF_SHADOWS,
        MENUOPT_ONOFF_RT_SHADOW,
        MENUOPT_3DS_WORLD_SHADOWS,
        MENUOPT_ONOFF_BLOOM,
        MENUOPT_ONOFF_FRAG_LIGHT,
        MENUOPT_ONOFF_MATFX_ENV,
        MENUOPT_ONOFF_HEAT_HAZE,
        MENUOPT_3DS_SKY_CUT,
        // World Limits
        MENUOPT_3DS_WORLD_LIMITS,
        MENUOPT_SLIDER_PED_DENSITY,
        MENUOPT_SLIDER_VEH_DENSITY,
        MENUOPT_ONOFF_FAR_STAGGER,
        MENUOPT_3DS_GAME_RESET_PC,
        MENUOPT_3DS_GAME_RESET_PS2,
        // Graphics Options
        MENUOPT_ONOFF_STEREO_3D,
        MENUOPT_3DS_TOP_2D,
        MENUOPT_FX_QUALITY,
        MENUOPT_3DS_MIP_FILTER,
        MENUOPT_3DS_BOTTOM_RATE,
        MENUOPT_3DS_FONT_OUTLINE,
        MENUOPT_ONOFF_HQ_TEXTURES,
        MENUOPT_ONOFF_GPU_SKIN,
        // Audio
        MENUOPT_SLIDER_MUSICVOLUME,
        MENUOPT_SLIDER_SFXVOLUME,
        MENUOPT_ONOFF_BASS,
        MENUOPT_AUTO_RETUNE,
        MENUOPT_CHANNEL,
        MENUOPT_PLAY_MODE,
        MENUOPT_ONOFF_MP3_MEDIA_SCAN,
        MENUOPT_SCAN,
        // Controls
        MENUOPT_3DS_BUTTON_MAP,
        MENUOPT_3DS_STICK_PRESET,
        MENUOPT_3DS_SWAP_CSTICK_DPAD,
        MENUOPT_3DS_CIRCLE_PAD_PRO,
        MENUOPT_3DS_TOUCH_DEBOUNCE,
        MENUOPT_SLIDER_CPAD_SENS,
        MENUOPT_SLIDER_CSTICK_SENS,
        MENUOPT_SLIDER_CSTICK_DEADZONE,
        MENUOPT_STICK_CURVE,
        MENUOPT_3DS_VEHICLE_CAMERA,
        MENUOPT_3DS_FOOT_CAMERA,
        MENUOPT_GYRO_AIM,
        MENUOPT_SLIDER_GYRO_SENS,
        MENUOPT_GYRO_LOCK_BREAK,
        MENUOPT_GYRO_CALIBRATE,
    };
    for (size_t i = 0; i < sizeof(requiredOptions) / sizeof(requiredOptions[0]); i++)
        CHECK(seenOption[requiredOptions[i]]);
}

void CheckFourPageStructureAndLinks()
{
    const sMenuScreen *gfx = FindOverride(SCR_DISPLAY_ADVANCED);
    const sMenuScreen *vfx = FindOverride(SCR_3DS_EFFECTS);
    const sMenuScreen *world = FindOverride(SCR_3DS_WORLD);
    const sMenuScreen *perf = FindOverride(SCR_3DS_PERF);
    CHECK(gfx != NULL && vfx != NULL && world != NULL && perf != NULL);
    if (!gfx || !vfx || !world || !perf)
        return;

    // Each of the 4 grouped pages stays cleanly bounded within NUM_MENU_ENTRIES.
    CHECK(CountActiveEntries(gfx) == 11);
    CHECK(CountActiveEntries(vfx) == 10);
    CHECK(CountActiveEntries(world) == 7);
    CHECK(CountActiveEntries(perf) == 9);

    // Exact parent/return indices keep B-button navigation anchored on the triggering row.
    CheckParentLink(SCR_CONTROLLER_CONFIG_PC, SCR_OPTIONS, 0);
    CheckParentLink(SCR_AUDIO, SCR_OPTIONS, 1);
    CheckParentLink(SCR_AUDIO_MP3, SCR_AUDIO, 4);
    CheckParentLink(SCR_DISPLAY, SCR_OPTIONS, 2);
    CheckParentLink(SCR_DEFAULT_DISPLAY, SCR_DISPLAY, 9);
    CheckParentLink(SCR_DISPLAY_ADVANCED, SCR_OPTIONS, 3);
    CheckParentLink(SCR_UPDATE, SCR_OPTIONS, 5);
    CheckParentLink(SCR_3DS_PERF, SCR_DISPLAY_ADVANCED, 1);
    CheckParentLink(SCR_3DS_EFFECTS, SCR_DISPLAY_ADVANCED, 2);
    CheckParentLink(SCR_3DS_WORLD, SCR_DISPLAY_ADVANCED, 4);
    CheckParentLink(SCR_DEFAULT_GRAPHICS, SCR_DISPLAY_ADVANCED, 8);
    CheckParentLink(SCR_3DS_BUTTON_MAP, SCR_CONTROLLER_CONFIG_PC, 0);
    CheckParentLink(SCR_3DS_STICK_MAP, SCR_CONTROLLER_CONFIG_PC, 1);
    CheckParentLink(SCR_CONTROLLER_JOYPADSETTINGS, SCR_CONTROLLER_CONFIG_PC, 2);
    CheckParentLink(SCR_3DS_GYRO, SCR_CONTROLLER_JOYPADSETTINGS, 9);
    CheckParentLink(SCR_DEFAULT_CONTROLS, SCR_CONTROLLER_CONFIG_PC, 6);
    const sMenuScreen *controls = FindOverride(SCR_CONTROLLER_CONFIG_PC);
    CHECK(controls != NULL && CountActiveEntries(controls) == 8);
    CHECK(HasOptionOnScreen(controls, MENUOPT_3DS_CIRCLE_PAD_PRO));
    CHECK(HasOptionOnScreen(controls, MENUOPT_3DS_TOUCH_DEBOUNCE));

    // Spot-check grouping placement across the 4 pages.
    CHECK(HasOptionOnScreen(gfx, MENUOPT_3DS_GFX_PRESET));
    CHECK(HasOptionOnScreen(gfx, MENUOPT_3DS_GAME_PRESET));
    CHECK(HasOptionOnScreen(gfx, MENUOPT_ONOFF_FRAME));
    CHECK(HasOptionOnScreen(gfx, MENUOPT_SLIDER_LOD));
    CHECK(HasOptionOnScreen(gfx, MENUOPT_ONOFF_FPS_COUNTER));
    CHECK(HasOptionOnScreen(gfx, MENUOPT_3DS_GFX_CANCEL));

    CHECK(HasOptionOnScreen(vfx, MENUOPT_3DS_LIGHTING));
    CHECK(HasOptionOnScreen(vfx, MENUOPT_3DS_WORLD_SHADOWS));
    CHECK(HasOptionOnScreen(vfx, MENUOPT_ONOFF_HEAT_HAZE));
    CHECK(HasOptionOnScreen(vfx, MENUOPT_3DS_SKY_CUT));

    CHECK(HasOptionOnScreen(world, MENUOPT_3DS_WORLD_LIMITS));
    CHECK(HasOptionOnScreen(world, MENUOPT_SLIDER_PED_DENSITY));
    CHECK(HasOptionOnScreen(world, MENUOPT_SLIDER_VEH_DENSITY));
    CHECK(HasOptionOnScreen(world, MENUOPT_ONOFF_FAR_STAGGER));

    CHECK(perf->m_aEntries[0].m_nAction == MENUOPT_ONOFF_STEREO_3D);
    CHECK(perf->m_aEntries[1].m_nAction == MENUOPT_3DS_TOP_2D);
    CHECK(HasOptionOnScreen(perf, MENUOPT_ONOFF_STEREO_3D));
    CHECK(HasOptionOnScreen(perf, MENUOPT_3DS_TOP_2D));
    CHECK(HasOptionOnScreen(perf, MENUOPT_FX_QUALITY));
    CHECK(HasOptionOnScreen(perf, MENUOPT_3DS_MIP_FILTER));
    CHECK(HasOptionOnScreen(perf, MENUOPT_3DS_BOTTOM_RATE));
    CHECK(HasOptionOnScreen(perf, MENUOPT_3DS_FONT_OUTLINE));
    CHECK(HasOptionOnScreen(perf, MENUOPT_ONOFF_HQ_TEXTURES));
    CHECK(HasOptionOnScreen(perf, MENUOPT_ONOFF_GPU_SKIN));
}

}  // namespace

int main()
{
    CheckReachabilityFromOptions();
    CheckFourPageStructureAndLinks();
    if (failures) {
        fprintf(stderr, "menu_reachability_3ds: %d failure(s)\n", failures);
        return 1;
    }
    printf("PASS menu_reachability_3ds\n");
    return 0;
}
