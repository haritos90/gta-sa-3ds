#include <3ds.h>

#include <windows.h>
#include <d3d9.h>
#include <prerelease/dinput.h>

#include <rwcore.h>
#include <rwplcore.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "platform/platform.h"
#include "../../linux/platform/pads.h"
#include "banner_builder_3ds.h"
#include "build_id_3ds.h"
#include "bottom_ui_3ds.h"
#include "cheat_pad_3ds.h"
#include "control_map_3ds.h"
#include "controls_3ds.h"
#include "counters_3ds.h"
#include "cpp_3ds.h"
#include "cpu_clock_3ds.h"
#include "data_root_3ds.h"
#include "diagnostics_3ds.h"
#include "draw_distance_3ds.h"
#include "frontend_3ds.h"
#include "gamma_3ds.h"
#include "gyro_3ds.h"
#include "loc_3ds.h"
#include "vehicle_lod_3ds.h"
#include "diagnostics_screen_3ds.h"
#include "early_screen_3ds.h"
#include "frame_split_3ds.h"
#include "gpu_release_3ds.h"
#include "grass_3ds.h"
#include "memory_3ds.h"
#include "mission_retry_3ds.h"
#include "heap_split_3ds.h"
#include "heap_rescue_3ds.h"
#include "input_3ds.h"
#include "paths_3ds.h"
#include "persistence_3ds.h"
#include "playercache_3ds.h"
#include "pool_ui_3ds.h"
#include "progress_screen_3ds.h"
#include "registry_3ds.h"
#include "render_3ds.h"
#include "updater_3ds.h"
#include "startup_3ds.h"
#include "stream_counters_3ds.h"
#include "suspend_3ds.h"
#include "repeatable_3ds.h"
#include "test_harness_3ds.h"
#include "test_queue_3ds.h"
#include "texcache_3ds.h"
#include "texcache_generate_3ds.h"
#include "update_stage_3ds.h"
#include "vfx_settings_3ds.h"
#include "Audio/AECutsceneTrackManager.h"
#include "Audio/AudioEngine.h"
#include "Audio/PC/GameAudioEvents.h"
#include "Animation/AnimBlendAssociation.h"
#include "Animation/AnimManager.h"
#include "Animation/CutsceneMgr.h"
#include "Animation/RpAnimBlend.h"
#include "Control/cheat.h"
#include "Control/gamelogic.h"
#include "Control/gangwars.h"
#include "Control/script.h"
#include "Core/Camera.h"
#include "Core/FileMgr.h"
#include "Core/Game.h"
#include "Core/Main.h"
#include "Core/Pad.h"
#include "Core/Timer.h"
#include "Core/UserSettings.h"
#include "Core/World.h"
#include "Core/controllerconfig.h"
#include "Core/player.h"
#include "Core/Pools.h"
#include "Peds/copped.h"
#include "Peds/PedIntelligence.h"
#include "Peds/PlayerPed.h"
#include "Vehicles/Heli.h"
#include "Vehicles/Vehicle.h"
#include "Task/Task.h"
#include "FrontEnd/Frontend.h"
#include "FrontEnd/Menus.h"
#include "FrontEnd/loadingscreen.h"
#include "Renderer/PostEffects.h"
#include "RwStuff/MemoryMgr.h"
#include "RwStuff/setup.h"
#include "SaveLoad/pcsave.h"
#include "Text/text.h"
#include "skeleton/platform.h"
#include "skeleton/skeleton.h"
#include "win/GameState.h"
#include "win/osw.h"
#include "win/win.h"

psGlobalType PsGlobal;
CJoySticks AllValidWinJoys;
CGamma gamma;
bool8 bGammaSaved;
int32 PC_Scratch[4096];
uint32 gGameState;
RwBool dontCreateVideoPlayer = TRUE;

bool PortHudFrontendActive()
{
    // Progress screen and interactive pause map fill the full 400x240 widescreen display.
    if (PortProgressScreenActive())
        return false;
    if (FrontEndMenuManager.m_bMenuActive && FrontEndMenuManager.PortCurrentScreen() == SCR_MAP &&
        FrontEndMenuManager.InOptionsMenu)
        return false;
    return FrontEndMenuManager.m_bMenuActive != false || CLoadingScreen::IsActive();
}

extern "C" {
D3DGAMMARAMP savedGamma;
uint32_t __stacksize__ __attribute__((used, section(".data.__stacksize__"))) = GTASA_3DS_MAIN_STACK_SIZE;
}

namespace {

// RenderWare passes a memory hint, which must not be read as a PortMemoryNeed.
void *RwMalloc3ds(size_t size, RwUInt32)
{
    return PortMemoryMalloc(size, PORT_MEMORY_RETRIED);
}

RwMemoryFunctions memoryFunctions = {RwMalloc3ds, CMemoryMgr::Free, CMemoryMgr::Realloc, CMemoryMgr::Calloc};
char dataPath[64] = GTASA_3DS_ROOT_PATH;
char userPath[64];
char modeName[] = "400 X 240 X 32";
char *videoModes[] = {modeName};
int nullWindow;
const char *exitReason;
bool resumedFromSuspend;
bool suppressCheatEdgesOnResume;
uint32_t lastSeenResumeGen;
bool touchActive;
bool diagTouchPass;
bool retryChordTriggered;
bool holdSettingsForExitDiscard;
Port3dsInputState nativeInput;
// Raw post-harness physical button mask and suppression mask for pad cheat detection.
uint32_t rawCheatPadButtons;
uint32_t suppressedCheatPadButtons;
typedef char CheatBtnCheckA[(static_cast<unsigned>(PORT3DS_CHEAT_BTN_A) == static_cast<unsigned>(PORT3DS_BUTTON_A)) ? 1 : -1];
typedef char CheatBtnCheckB[(static_cast<unsigned>(PORT3DS_CHEAT_BTN_B) == static_cast<unsigned>(PORT3DS_BUTTON_B)) ? 1 : -1];
typedef char CheatBtnCheckX[(static_cast<unsigned>(PORT3DS_CHEAT_BTN_X) == static_cast<unsigned>(PORT3DS_BUTTON_X)) ? 1 : -1];
typedef char CheatBtnCheckY[(static_cast<unsigned>(PORT3DS_CHEAT_BTN_Y) == static_cast<unsigned>(PORT3DS_BUTTON_Y)) ? 1 : -1];
typedef char CheatBtnCheckUp[(static_cast<unsigned>(PORT3DS_CHEAT_BTN_DPAD_UP) == static_cast<unsigned>(PORT3DS_BUTTON_DPAD_UP)) ? 1 : -1];
typedef char CheatBtnCheckDown[(static_cast<unsigned>(PORT3DS_CHEAT_BTN_DPAD_DOWN) == static_cast<unsigned>(PORT3DS_BUTTON_DPAD_DOWN)) ? 1 : -1];
typedef char CheatBtnCheckLeft[(static_cast<unsigned>(PORT3DS_CHEAT_BTN_DPAD_LEFT) == static_cast<unsigned>(PORT3DS_BUTTON_DPAD_LEFT)) ? 1 : -1];
typedef char CheatBtnCheckRight[(static_cast<unsigned>(PORT3DS_CHEAT_BTN_DPAD_RIGHT) == static_cast<unsigned>(PORT3DS_BUTTON_DPAD_RIGHT)) ? 1 : -1];
typedef char CheatBtnCheckL[(static_cast<unsigned>(PORT3DS_CHEAT_BTN_L) == static_cast<unsigned>(PORT3DS_BUTTON_L)) ? 1 : -1];
typedef char CheatBtnCheckZL[(static_cast<unsigned>(PORT3DS_CHEAT_BTN_ZL) == static_cast<unsigned>(PORT3DS_BUTTON_ZL)) ? 1 : -1];
typedef char CheatBtnCheckR[(static_cast<unsigned>(PORT3DS_CHEAT_BTN_R) == static_cast<unsigned>(PORT3DS_BUTTON_R)) ? 1 : -1];
typedef char CheatBtnCheckZR[(static_cast<unsigned>(PORT3DS_CHEAT_BTN_ZR) == static_cast<unsigned>(PORT3DS_BUTTON_ZR)) ? 1 : -1];
Port3dsRemapState inputRemapState = {};
unsigned swappedDpadHeld = 0;
bool resetInputChordPending;
unsigned previousActions;
// Lower-screen chord action bits held on the previous frame.
unsigned previousScreenActions;
int startupControlFrames;

struct NativeButton
{
    u32 native;
    unsigned port;
};

const NativeButton nativeButtons[] = {
    {KEY_A, PORT3DS_BUTTON_A},           {KEY_B, PORT3DS_BUTTON_B},
    {KEY_SELECT, PORT3DS_BUTTON_SELECT}, {KEY_START, PORT3DS_BUTTON_START},
    {KEY_DRIGHT, PORT3DS_BUTTON_DPAD_RIGHT}, {KEY_DLEFT, PORT3DS_BUTTON_DPAD_LEFT},
    {KEY_DUP, PORT3DS_BUTTON_DPAD_UP},   {KEY_DDOWN, PORT3DS_BUTTON_DPAD_DOWN},
    {KEY_R, PORT3DS_BUTTON_R},           {KEY_L, PORT3DS_BUTTON_L},
    {KEY_X, PORT3DS_BUTTON_X},           {KEY_Y, PORT3DS_BUTTON_Y},
    {KEY_ZL, PORT3DS_BUTTON_ZL},         {KEY_ZR, PORT3DS_BUTTON_ZR},
};

uint64_t MonotonicMs()
{
    const u64 ticks = svcGetSystemTick();
    const u64 freq = (u64)SYSCLOCK_ARM11;
    return (ticks / freq) * 1000ULL + ((ticks % freq) * 1000ULL) / freq;
}

void ScanNativeInput()
{
    u32 held = hidKeysHeld();
    nativeInput.buttons = 0;
    for (unsigned i = 0; i < sizeof(nativeButtons) / sizeof(nativeButtons[0]); i++)
        if (held & nativeButtons[i].native)
            nativeInput.buttons |= nativeButtons[i].port;

    circlePosition circle;
    hidCircleRead(&circle);
    nativeInput.circleX = circle.dx;
    nativeInput.circleY = circle.dy;
    circlePosition cStick;
    hidCstickRead(&cStick);
    nativeInput.cStickX = cStick.dx;
    nativeInput.cStickY = cStick.dy;
    if (GetCirclePadPro())
        PortCppPoll(MonotonicMs(), &nativeInput);
}

void SendNativeActions(unsigned actions)
{
    const unsigned actionBits[] = {PORT3DS_ACTION_ESCAPE, PORT3DS_ACTION_WALK, PORT3DS_ACTION_RADIO_TRACK_SKIP};
    const RsKeyCodes keyCodes[] = {rsESC, rsLALT, rsF5};
    unsigned changed = actions ^ previousActions;
    for (int i = 0; i < 3; i++) {
        if (!(changed & actionBits[i]))
            continue;
        RsKeyStatus key = {keyCodes[i]};
        RsKeyboardEventHandler(actions & actionBits[i] ? rsKEYDOWN : rsKEYUP, &key);
    }
    previousActions = actions;
}

// Handle lower-screen diagnostic actions on initial chord press.
void ScreenActions(unsigned actions)
{
    unsigned pressed = actions & ~previousScreenActions;
    if (pressed & PORT3DS_ACTION_SCREEN_PAGE)
        PortDiagScreenNextPage();
    if (pressed & PORT3DS_ACTION_SCREEN_LOG)
        PortDiagScreenLogPages();
    previousScreenActions = actions;
}

// The cleared pad would read a button held through the menu as pressed again:
// - put it into the last frame, which the pad update takes as old
void ResumeHeldInputs(unsigned functions)
{
    Port3dsMappedState mapped;
    memset(&mapped, 0, sizeof(mapped));
    Port3dsRunFunctions(functions, &mapped);
    const DIJOYSTATE2 last = ControlsManager.m_NewJoyState;
    memcpy(ControlsManager.m_NewJoyState.rgbButtons, mapped.buttons, sizeof(mapped.buttons));
    int padID = 0;
    RsPadEventHandler(rsPADBUTTONDOWN, &padID);
    ControlsManager.m_NewJoyState = last;
    CPad *pad = CPad::GetPad(0);
    pad->NewState = pad->PCTempJoyState;
    pad->PCTempJoyState.Clear();
}

// Keep the build configuration marker in the binary for release checks.
extern "C" const char gPortBuildConfig[] __attribute__((used)) = GTASA_3DS_BUILD_CONFIG;

bool DescribeSystem()
{
    char text[48];
    // Our CIA's title id; anything else ran the 3dsx
    u64 program = 0;
    const u64 titleId = 0x0004000000000000ULL | ((u64)GTASA_3DS_CIA_UNIQUE_ID << 8);
    bool installed = R_SUCCEEDED(APT_GetProgramID(&program)) && program == titleId;
    snprintf(text, sizeof(text), "%s %s", GTASA_3DS_BUILD_ID, installed ? "cia" : "3dsx");
    PortDiagScreenText(PORT_TEXT_BUILD, text);
    PortDiagEvent("build", text);
    PortDiagEvent("build config", gPortBuildConfig);
    u32 limit = 0;
    if (R_SUCCEEDED(APT_GetAppCpuTimeLimit(&limit)))
        snprintf(text, sizeof(text), "main on %d, core 1 limit %lu%%", svcGetProcessorID(), (unsigned long)limit);
    else
        snprintf(text, sizeof(text), "main on %d", svcGetProcessorID());
    PortDiagScreenText(PORT_TEXT_CORES, text);
    return installed;
}

void InitialiseNativeControls()
{
    // ReinitControls has no native DirectInput device.
    AllValidWinJoys.JoyStickNum[0].bJoyAttachedToPort = false;
    // Reset to joypad defaults so saved bindings never override the port's native mapping:
    // - chords send keyboard events while joypad bindings cover all physical buttons
    FrontEndMenuManager.m_ControlMethod = CONTROL_METHOD_JOYPAD;
    ControlsManager.ReinitControls();
    AllValidWinJoys.JoyStickNum[0].bZAxisPresent = true;
    AllValidWinJoys.JoyStickNum[0].bZRotPresent = true;
    ControlsManager.InitDefaultControlConfigJoyPad(JOYBUTTON_SIXTEEN);
    ControlsManager.SetControllerKeyAssociatedWithAction(PED_CENTER_CAMERA_BEHIND_PLAYER, JOYBUTTON_SEVEN, JOY_STICK);
    ControlsManager.SetControllerKeyAssociatedWithAction(PED_CYCLE_TARGET_LEFT, JOYBUTTON_FIVE, JOY_STICK);
    ControlsManager.SetControllerKeyAssociatedWithAction(PED_CYCLE_TARGET_RIGHT, JOYBUTTON_SIX, JOY_STICK);
    FrontEndMenuManager.m_ControlMethod = CONTROL_METHOD_JOYPAD;
    CCamera::m_bUseMouse3rdPerson = false;
}

// Game axis directions of stick actions, which have no JOY button.
struct StickControl
{
    e_ControllerAction action;
    int axis;
    // Right and down are the positive pad directions.
    bool positive;
};

const StickControl stickControls[] = {
    {GO_FORWARD, PORT3DS_AXIS_MOVE_Y, false},
    {GO_BACK, PORT3DS_AXIS_MOVE_Y, true},
    {GO_LEFT, PORT3DS_AXIS_MOVE_X, false},
    {GO_RIGHT, PORT3DS_AXIS_MOVE_X, true},
    {VEHICLE_STEER_UP, PORT3DS_AXIS_MOVE_Y, false},
    {VEHICLE_STEER_DOWN, PORT3DS_AXIS_MOVE_Y, true},
    {VEHICLE_STEER_LEFT, PORT3DS_AXIS_MOVE_X, false},
    {VEHICLE_STEER_RIGHT, PORT3DS_AXIS_MOVE_X, true},
    {VEHICLE_TURRETLEFT, PORT3DS_AXIS_CAMERA_X, false},
    {VEHICLE_TURRETRIGHT, PORT3DS_AXIS_CAMERA_X, true},
    {VEHICLE_TURRETUP, PORT3DS_AXIS_CAMERA_Y, true},
    {VEHICLE_TURRETDOWN, PORT3DS_AXIS_CAMERA_Y, false},
    {PED_1RST_PERSON_LOOK_LEFT, PORT3DS_AXIS_CAMERA_X, false},
    {PED_1RST_PERSON_LOOK_RIGHT, PORT3DS_AXIS_CAMERA_X, true},
    {PED_1RST_PERSON_LOOK_UP, PORT3DS_AXIS_CAMERA_Y, true},
    {PED_1RST_PERSON_LOOK_DOWN, PORT3DS_AXIS_CAMERA_Y, false},
};

// Function of an action, which either has a virtual joypad button or a keyboard key.
int ActionFunction(e_ControllerAction action, Int32 joyButton)
{
    if (action == PED_WALK)
        return PORT3DS_FUNCTION_WALK;
    if (action == VEHICLE_RADIO_TRACK_SKIP)
        return PORT3DS_FUNCTION_SKIP_TRACK;
    return Port3dsJoyButtonFunction(joyButton);
}

// Button set that an action belongs to, whatever the player does at the moment.
int ActionSet(e_ControllerAction action)
{
    switch (action) {
    case PED_FIREWEAPON:
    case PED_FIREWEAPON_ALT:
    case PED_LOOKBEHIND:
        // Mission texts name these for vehicles as well.
    case VEHICLE_ENTER_EXIT:
    case CAMERA_CHANGE_VIEW_ALL_SITUATIONS:
    case NETWORK_TALK:
    case CONVERSATION_YES:
    case CONVERSATION_NO:
        return PortControlSet();
    case TOGGLE_SUBMISSIONS:
    case VEHICLE_FIREWEAPON:
    case VEHICLE_FIREWEAPON_ALT:
    case VEHICLE_ACCELERATE:
    case VEHICLE_BRAKE:
    case VEHICLE_RADIO_STATION_UP:
    case VEHICLE_RADIO_STATION_DOWN:
    case VEHICLE_RADIO_TRACK_SKIP:
    case VEHICLE_HORN:
    case VEHICLE_HANDBRAKE:
    case VEHICLE_LOOKLEFT:
    case VEHICLE_LOOKRIGHT:
    case VEHICLE_LOOKBEHIND:
    case VEHICLE_STEER_UP:
    case VEHICLE_STEER_DOWN:
    case VEHICLE_STEER_LEFT:
    case VEHICLE_STEER_RIGHT:
    case VEHICLE_TURRETLEFT:
    case VEHICLE_TURRETRIGHT:
    case VEHICLE_TURRETUP:
    case VEHICLE_TURRETDOWN:
        return PORT3DS_SET_IN_VEHICLE;
    default:
        return PORT3DS_SET_ON_FOOT;
    }
}

// Tuned percentage of the physical stick that drives a game axis.
int AxisStickSensitivity(const Port3dsControlMap &map, int axis)
{
    return map.axes[axis] >= PORT3DS_SOURCE_CSTICK_X ? PortTestHarnessCStickSensitivity(GetCStickSensitivity())
                                                     : GetCirclePadSensitivity();
}

// Emit the startup timing table once sustained player control is reached.
void StartupControlUpdate()
{
    if (!PortStartupOpen())
        return;
    bool control = PortTestControlLogged();
    if (!PortTestSkipEnabled()) {
        bool disabled = CPad::GetPad(0)->IsDisabled();
        bool held = !CCutsceneMgr::IsCutsceneRunning() && !CCutsceneMgr::IsCutsceneProcessing() &&
                    !PortScriptedCutsceneScript() && !disabled && TheCamera.GetScreenFadeStatus() == CLEAR_SCREEN &&
                    CWorld::Players[0].PlayerState == CPlayerInfo::PLAYERSTATE_PLAYING && FindPlayerPed();
        startupControlFrames = held ? startupControlFrames + 1 : 0;
        control = startupControlFrames == PORT_CONTROL_FRAMES;
    }
    if (control)
        PortStartupReport();
}

Port3dsRhythmChallenge RunningRhythmChallenge()
{
    if (FrontEndMenuManager.m_bMenuActive || gGameState != GS_PLAYING_GAME)
        return PORT3DS_CHALLENGE_NONE;
    CPlayerPed *ped = FindPlayerPed();
    if (!ped)
        return PORT3DS_CHALLENGE_NONE;
    const bool driving = ped->m_nPedFlags.bInVehicle && ped->m_pMyVehicle;
    if (driving && AECutsceneTrackManager.IsLowriderBeatTrackPlaying())
        return PORT3DS_CHALLENGE_LOWRIDER;
    if (!driving && AECutsceneTrackManager.IsDanceBeatTrackPlaying())
        return PORT3DS_CHALLENGE_DANCE;
    return PORT3DS_CHALLENGE_NONE;
}

}  // namespace

void PortRequestExit(const char *reason)
{
    exitReason = reason;
    PortDiagEvent("exit requested", exitReason);
    RsGlobal.quit = TRUE;
}

void PortResetInputChordState()
{
    memset(&inputRemapState.held, 0, sizeof(inputRemapState.held));
    inputRemapState.held.selectUsed = true;
    inputRemapState.carried = 0;
    inputRemapState.menuPressed = 0;
    inputRemapState.suppressed = 0;
    inputRemapState.resumed = 0;
    memset(inputRemapState.active, 0, sizeof(inputRemapState.active));
    memset(&inputRemapState.sideShot, 0, sizeof(inputRemapState.sideShot));
    swappedDpadHeld = 0;
    resetInputChordPending = true;
}

// Report draw distance and vehicle LOD scales; startup triggers the draw distance event once.
void PortDescribeScales(bool startup)
{
    char drawDistance[48], vehicleLod[48], text[96];
    PortDrawDistanceDescribe(drawDistance, sizeof(drawDistance));
    PortVehicleLodDescribe(vehicleLod, sizeof(vehicleLod));
    if (startup)
        PortDiagEvent("draw distance", drawDistance);
    PortDiagEvent("vehicle lod", vehicleLod);
    snprintf(text, sizeof(text), "%s, cars %s", drawDistance, vehicleLod);
    PortDiagScreenDrawDistance(text);
}

// Leaves the time in the HOME Menu or with the lid closed out of the game clock.
void PortClockSuspend()
{
    CTimer::StartWindowAway();
}

void PortClockResume()
{
    CTimer::EndWindowAway();
}

// Ends the process from inside a load, whose world is neither complete nor safe to tear down:
// - the workers rest, and the settings are written, before this is called
static void EndDuringLoad()
{
    PortRequestExit("Home");
    PortCppShutdown();
    PortUpdateShutdown();
    PortTestHarnessShutdown();
    ndspExit();
    PortDiagEvent("clean exit", exitReason);
    PortDiagFlush();
    PortDiagScreenShutdown();
    PortTestQueueFinish(exitReason);
    gfxExit();
    _exit(0);
}

CRunningScript *PortScriptedCutsceneScript()
{
    for (CRunningScript *script = CTheScripts::pActiveScripts; script; script = script->pNext)
        if (script->EndOfScriptedCutscenePC)
            return script;
    return NULL;
}

#ifdef GTASA_3DS_COUNTERS
namespace {

// Track per-slot airborne ped episode state and diagnostic line budget.
bool thrownAbove[NUM_PEDS];
uint8 thrownGrounded[NUM_PEDS];
uint8 thrownReferences[NUM_PEDS];
unsigned thrownLines;

// Log details for a newly detected airborne ped episode near player.
void LogThrownPed(CPed *ped, float distance, float height)
{
    const CVector &position = ped->GetPosition();
    CVehicle *nearestVehicle = NULL;
    float vehicleDistanceSqr = 36.0f;
    CVehiclePool &vehicles = CPools::GetVehiclePool();
    for (int slot = 0; slot < vehicles.GetSize(); slot++) {
        CVehicle *vehicle = vehicles.GetSlot(slot);
        if (!vehicle)
            continue;
        float distanceSqr = (vehicle->GetPosition() - position).MagnitudeSqr();
        if (distanceSqr < vehicleDistanceSqr) {
            nearestVehicle = vehicle;
            vehicleDistanceSqr = distanceSqr;
        }
    }

    CPedIntelligence *intelligence = ped->GetPedIntelligence();
    CTask *primary = intelligence ? intelligence->GetTaskPrimary() : NULL;
    CTask *simplest = CTaskManager::GetSimplestTask(primary);
    const char *anim = "-";
    if (ped->GetRwObject()) {
        CAnimBlendAssociation *association =
            RpAnimBlendClumpGetMainAssociation((RpClump *)ped->GetRwObject(), NULL, NULL);
        if (association && association->IsFlagSet(ABA_FLAG_ISPLAYING)) {
            const char *name = CAnimManager::GetAnimName((AssocGroupId)association->GetAnimGrp(),
                                                         (AnimationId)association->GetAnimId());
            if (name)
                anim = name;
        }
    }
    const char *by = "none";
    int byModel = -1;
    CEntity *damageEntity = ped->pLastDamageEntity;
    if (damageEntity) {
        if (damageEntity->GetIsTypePed()) {
            by = "ped";
            byModel = damageEntity->GetModelIndex();
        } else if (damageEntity->GetIsTypeVehicle()) {
            by = "vehicle";
            byModel = damageEntity->GetModelIndex();
        } else if (damageEntity->GetIsTypeObject()) {
            by = "object";
            byModel = damageEntity->GetModelIndex();
        }
    }

    char detail[384];
    const CVector &move = ped->m_vecMoveSpeed;
    int used = snprintf(detail, sizeof(detail),
                        "frame=%u model=%u player=%d dist=%.2f pos=%.2f,%.2f,%.2f speed=%.3f,%.3f,%.3f "
                        "mag=%.3f height=%.2f state=%d move=%d task=%d/%d",
                        (unsigned)CTimer::m_FrameCounter, (unsigned)ped->GetModelIndex(), ped->IsPlayer() ? 1 : 0,
                        distance, position.x, position.y, position.z, move.x, move.y, move.z, move.Magnitude(), height,
                        ped->GetPedState(), (int)ped->GetMoveState(), primary ? primary->GetTaskType() : -1,
                        simplest ? simplest->GetTaskType() : -1);
    used += snprintf(detail + used, sizeof(detail) - used, " anim=%s weapon=%d by=%s byModel=%d health=%.1f", anim,
                     (int)ped->LastDamagedWeaponType, by, byModel, ped->GetHealth());
    if (nearestVehicle)
        used += snprintf(detail + used, sizeof(detail) - used, " veh=%u vehDist=%.2f vehSpeed=%.3f",
                         (unsigned)nearestVehicle->GetModelIndex(), sqrtf(vehicleDistanceSqr),
                         nearestVehicle->m_vecMoveSpeed.Magnitude());
    else
        used += snprintf(detail + used, sizeof(detail) - used, " veh=- vehDist=- vehSpeed=-");
    snprintf(detail + used, sizeof(detail) - used, " snap=%d", PortTestSnapFrames());
    PortDiagEvent("thrown ped", detail);
}

}  // namespace
#endif

// Count airborne ped episodes occurring within range of the player.
void PortThrownPedsUpdate()
{
#ifdef GTASA_3DS_COUNTERS
    CPlayerPed *player = FindPlayerPed();
    CPedPool &peds = CPools::GetPedPool();
    for (int slot = 0; slot < peds.GetSize(); slot++) {
        CPed *ped = peds.GetSlot(slot);
        if (!ped) {
            thrownAbove[slot] = false;
            thrownGrounded[slot] = 0;
            continue;
        }
        uint8 reference = (uint8)peds.GetReference(slot);
        if (thrownReferences[slot] != reference) {
            thrownReferences[slot] = reference;
            thrownAbove[slot] = false;
            thrownGrounded[slot] = 0;
        }
        float distanceSqr = player ? (ped->GetPosition() - player->GetPosition()).MagnitudeSqr() : 0.0f;
        bool above = false;
        float height = 0.0f;
        if (player && !ped->m_nPedFlags.bInVehicle && distanceSqr <= 1600.0f && !ped->GetIsStanding()) {
            // Query ground height only when a nearby ped is not standing.
            bool foundGround = false;
            const CVector &position = ped->GetPosition();
            float ground = CWorld::FindGroundZFor3DCoord(position.x, position.y, position.z, &foundGround, NULL);
            height = position.z - ground;
            above = foundGround && height > 1.6f;
        }
        if (above) {
            thrownGrounded[slot] = 0;
            if (!thrownAbove[slot]) {
                PortCountersThrown();
                if (thrownLines < 48) {
                    thrownLines++;
                    LogThrownPed(ped, sqrtf(distanceSqr), height);
                }
            }
            thrownAbove[slot] = true;
        } else if (thrownAbove[slot] && ++thrownGrounded[slot] >= 10) {
            thrownAbove[slot] = false;
            thrownGrounded[slot] = 0;
        } else if (!thrownAbove[slot]) {
            thrownGrounded[slot] = 0;
        }
    }
#endif
}

// The set follows the game's own test for vehicle controls, with two differences:
// - a script that locks the controls for a moment leaves the set as it is
// - a remote-controlled vehicle counts as a vehicle, though its driver stands outside
int PortControlSet()
{
    const CPlayerInfo &player = CWorld::Players[CWorld::PlayerInFocus];
    if (gGameState != GS_PLAYING_GAME || !player.pPed)
        return PORT3DS_SET_ON_FOOT;
    if (player.pRemoteVehicle)
        return PORT3DS_SET_IN_VEHICLE;
    return FindPlayerVehicle() && player.pPed->GetPedState() == PED_DRIVING ? PORT3DS_SET_IN_VEHICLE
                                                                           : PORT3DS_SET_ON_FOOT;
}

// Return the New 3DS control label for a controller action.
const char *PortControlName(e_ControllerAction action, Int32 joyButton)
{
    // Looking behind holds both side-look inputs at once, so two names have to fit.
    static char name[2 * PORT3DS_INPUT_NAME];
    const Port3dsControlMap &map = PortControlMap();
    if (joyButton == JOYBUTTON_TWELVE)
        return "Start";
    const unsigned short *const inputs = map.sets[ActionSet(action)].inputs;
    const int function = ActionFunction(action, joyButton);
    if (function >= 0)
        return inputs[function] ? Port3dsInputName(inputs[function], name, sizeof(name)) : "no button";
    if (action == VEHICLE_LOOKBEHIND) {
        const unsigned lookBack = inputs[PORT3DS_FUNCTION_LOOK_BACK];
        if (lookBack || !inputs[PORT3DS_FUNCTION_LEFT] || !inputs[PORT3DS_FUNCTION_RIGHT])
            return lookBack ? Port3dsInputName(lookBack, name, sizeof(name)) : "no button";
        Port3dsInputName(inputs[PORT3DS_FUNCTION_LEFT], name, sizeof(name));
        const size_t used = strlen(name);
        name[used] = '+';
        Port3dsInputName(inputs[PORT3DS_FUNCTION_RIGHT], name + used + 1, sizeof(name) - used - 1);
        return name;
    }
    for (unsigned i = 0; i < sizeof(stickControls) / sizeof(stickControls[0]); i++)
        if (stickControls[i].action == action)
            return Port3dsAxisDirectionName(map, ActionSet(action), stickControls[i].axis, stickControls[i].positive);
    return NULL;
}

CGamma::CGamma() {}
CGamma::~CGamma() {}
void CGamma::init() { m_bCanSetGamma = 0; }
void CGamma::setGamma(float fGamma, bool bApply) { PortGammaSet(fGamma, bApply); }

CJoySticks::CJoySticks()
{
    for (int i = 0; i < 2; i++)
        ClearJoyInfo(i);
}

void CJoySticks::ClearJoyInfo(int index)
{
    JoyStickNum[index].wDeviceID = 0;
    JoyStickNum[index].bJoyAttachedToPort = false;
    JoyStickNum[index].bZAxisPresent = false;
    JoyStickNum[index].bZRotPresent = false;
}

char *InitUserDirectories()
{
    snprintf(userPath, sizeof(userPath), "%s", PortGameUserDirectory());
    // Once a run; the game calls this often
    // - a later save recovers its own file first
    static bool prepared;
    if (!prepared) {
        prepared = true;
        PortMakeUserDirectories();
        PortPersistRecoverUserFiles();
        // Discard any retry snapshot left behind by a prior session.
        PortMissionRetryClearSnapshot();
    }
    return userPath;
}

char *getDvdGamePath()
{
    return dataPath;
}

LONG ReadRegistryValue(const char *name, void *data, DWORD *type, DWORD size)
{
    if (!PortSettingsGetString("GTA:San Andreas", name, (char *)data, size))
        return -1;
    if (type)
        *type = 1;
    return 0;
}

bool ReadRegistryNumber(const char *name, int32 *value)
{
    char data[16] = "";

    *value = 0;
    if (ReadRegistryValue(name, data, NULL, sizeof(data) - 1) != 0)
        return false;
    *value = atoi(data);
    return true;
}

bool UserSettingsHeld()
{
    return FrontEndMenuManager.m_bMenuActive != 0 || holdSettingsForExitDiscard;
}

void CancelBottomUiTouch()
{
    touchActive = false;
    diagTouchPass = false;
    PortBottomUiTouchCancel();
}

void PortSettingsSuspend()
{
    // Leave sa.ini untouched while uncommitted Graphics submenu edits remain open.
    if (PortFrontendHasPendingGraphicsEdit())
        return;
    UserSettingsSave();
}

LONG WriteRegistryString(const char *name, const char *value)
{
    PortSettingsSetString("GTA:San Andreas", name, value);
    return 0;
}

LONG WriteRegistryDword(const char *name, DWORD value)
{
    PortSettingsSetInt("GTA:San Andreas", name, (int)value);
    return 0;
}

RwUInt32 psTimer()
{
    return GetTickCount();
}

RwImage *psGrabScreen(RwCamera *)
{
    const int width = 400;
    const int height = 240;
    RwImage *image = RwImageCreate(width, height, 32);
    if (!image)
        return NULL;
    if (!RwImageAllocatePixels(image)) {
        RwImageDestroy(image);
        return NULL;
    }
    if (!PortRenderGrabTopScreen(image->cpPixels, width, height)) {
        RwImageDestroy(image);
        return NULL;
    }
    return image;
}

void psMouseSetVisibility(RwBool) {}
void psMouseSetPos(RwV2d *pos)
{
    if (pos)
        PSGLOBAL(lastMousePos) = *pos;
}

RwMemoryFunctions *psGetMemoryFunctions()
{
    return &memoryFunctions;
}

RwBool psInstallFileSystem()
{
    return TRUE;
}

RwBool psNativeTextureSupport()
{
    return RwD3D9DeviceSupportsDXTTexture();
}

RwBool psInitialize()
{
    memset(&PsGlobal, 0, sizeof(PsGlobal));
    PsGlobal.hWnd = &nullWindow;
    RsGlobal.ps = &PsGlobal;
    CFileMgr::Initialise();
    C_PcSave::SetSaveDirectory(InitUserDirectories());
    int32 osLanguage = LANG_ENGLISH;
    int32 gameLanguage = LANGUAGE_ENGLISH;
    if (!PortRepeatable() && R_SUCCEEDED(cfguInit())) {
        u8 sysLang = CFG_LANGUAGE_EN;
        if (R_SUCCEEDED(CFGU_GetSystemLanguage(&sysLang))) {
            switch (sysLang) {
            case CFG_LANGUAGE_FR:
                osLanguage = LANG_FRENCH;
                gameLanguage = LANGUAGE_FRENCH;
                break;
            case CFG_LANGUAGE_DE:
                osLanguage = LANG_GERMAN;
                gameLanguage = LANGUAGE_GERMAN;
                break;
            case CFG_LANGUAGE_IT:
                osLanguage = LANG_ITALIAN;
                gameLanguage = LANGUAGE_ITALIAN;
                break;
            case CFG_LANGUAGE_ES:
                osLanguage = LANG_SPANISH;
                gameLanguage = LANGUAGE_SPANISH;
                break;
            default:
                osLanguage = LANG_ENGLISH;
                gameLanguage = LANGUAGE_ENGLISH;
                break;
            }
        }
        cfguExit();
    }
    FrontEndMenuManager.OS_Language = osLanguage;
    FrontEndMenuManager.m_PrefsKeyboardLanguage = gameLanguage;
    InitialiseLanguages(gameLanguage);
    TheText.Unload(false);
    TheText.Load(false);
    gGameState = GS_START_UP;
    FrontEndMenuManager.LoadSettings();
    TheText.Unload(false);
    return TRUE;
}

void psTerminate() {}
void psErrorMessage(const RwChar *) {}
void psWarningMessage(const RwChar *) {}
void psWindowSetText(const RwChar *) {}

void psFatalErrorMessage(const RwChar *message)
{
    static bool handlingFatal = false;
    const char *text = (message && message[0]) ? message : "Fatal error";
    if (handlingFatal)
        svcExitProcess();
    handlingFatal = true;

    PortDiagFailure("fatal error", text, 0);
    PortDiagFlush();
    fprintf(stderr, "fatal: %s\n", text);
    fflush(stderr);

    // Quiesce GPU and background workers before drawing the framebuffer error card.
    PortRenderSuspend(true);
    PortAudioSuspend();
    PortStreamThreadSuspend();
    PortCdStreamSuspend();
    PortGeoCacheSuspend();
    PortPlayerCacheSuspend();
    PortGyroShutdown();
    PortCppShutdown();

    char copy[512];
    snprintf(copy, sizeof(copy), "%s", text);
    const char *lines[12];
    int lineCount = 0;
    char *cursor = copy;
    while (lineCount < 12) {
        lines[lineCount++] = cursor;
        char *nl = strchr(cursor, '\n');
        if (!nl)
            break;
        *nl = '\0';
        cursor = nl + 1;
    }

    uint64_t timeoutMs = PortTestHarnessNewGameActive() ? 5000 : 0;
    PortEarlyErrorScreen("Fatal Error", lines, lineCount, "Press any button to exit.", timeoutMs);

    PortSuspendShutdown();
    PortDiagScreenShutdown();
    gfxExit();
    _exit(1);
}

static void StopOnBrokenAudioFile()
{
    char name[64];
    if (!PortFindBrokenAudioFile(name, sizeof(name)))
        return;
    char text[256];
    snprintf(text, sizeof(text),
             "The game's sound file %s is missing or incomplete.\n\nCheck the game's files (or copy them again).", name);
    psFatalErrorMessage(text);
}

RwChar psPathGetSeparator()
{
    return '\\';
}

RwChar *psPathnameCreate(const RwChar *source)
{
    if (!source)
        return NULL;
    size_t size = strlen(source) + 1;
    RwChar *copy = (RwChar *)CMemoryMgr::Malloc(size, 0);
    if (!copy)
        return NULL;
    memcpy(copy, source, size);
    for (RwChar *c = copy; *c; c++)
        if (*c == '/')
            *c = '\\';
    return copy;
}

void psPathnameDestroy(RwChar *buffer)
{
    CMemoryMgr::Free(buffer);
}

RwBool psSelectDevice()
{
    if (!RwEngineGetNumSubSystems() || !RwEngineSetSubSystem(0) || !RwEngineSetVideoMode(0))
        return FALSE;
    RsGlobal.screenWidth = 400;
    RsGlobal.screenHeight = 240;
    PsGlobal.fullScreen = TRUE;
    FrontEndMenuManager.m_PrefsResolution = 0;
    FrontEndMenuManager.m_PrefsResolutionDisp = 0;
    FrontEndMenuManager.CurrentOption = 0;
    return TRUE;
}

RwInt32 j__RwEngineGetNumVideoModes()
{
    return RwEngineGetNumVideoModes();
}

extern "C" char **GetVideoModeStringArray_()
{
    return videoModes;
}

extern "C" void CSettings__SetCurrentVideoMode(RwInt32 mode)
{
    if (mode != 0)
        return;
    RwD3D9ChangeVideoMode(0);
    RsGlobal.screenWidth = 400;
    RsGlobal.screenHeight = 240;
    RwRect rect = {0, 0, 400, 240};
    RsEventHandler(rsCAMERASIZE, &rect);
    CPostEffects::m_HeatHazeFXTypeLast = -1;
    CPostEffects::SetupBackBufferVertex();
}

RwUInt8 isCurrentModeFullscreen()
{
    return 1;
}

RwBool psAlwaysOnTop(RwBool)
{
    return TRUE;
}

RwBool psCameraBeginUpdate(RwCamera *camera)
{
    if (RwCameraBeginUpdate(camera))
        return TRUE;
    RsEventHandler(rsACTIVATE, (void *)FALSE);
    return FALSE;
}

void psCameraShowRaster(RwCamera *camera)
{
    RwCameraShowRaster(camera, PsGlobal.hWnd, rwRASTERFLIPWAITVSYNC);
}

bool IsForeground()
{
    return aptIsActive();
}

bool isForegroundWindow()
{
    return IsForeground();
}

void MessageLoop()
{
    if (!PortSuspendPumpApt()) {
        PortSuspendOnExit();
        PortRequestExit("Home");
        return;
    }
    const bool resumed = PortSuspendOnResumeFrame();
    const uint32_t resumeGen = PortSuspendResumeGeneration();
    if (resumed || resumeGen != lastSeenResumeGen) {
        lastSeenResumeGen = resumeGen;
        resumedFromSuspend = true;
        suppressCheatEdgesOnResume = true;
        PortResetInputChordState();
        CancelBottomUiTouch();
    }
    if (!IsForeground()) {
        suppressCheatEdgesOnResume = true;
        PortGyroSyncActive(false);
        CancelBottomUiTouch();
        return;
    }
    PortTestFrameRead();
    hidScanInput();
    ScanNativeInput();

    bool uiReady = false;
    bool inMenu = false;
    bool inGameplay = false;
    if (gGameState == GS_PLAYING_GAME) {
        uiReady = true;
        inMenu = FrontEndMenuManager.m_bMenuActive != 0;
        const bool darkHold = TheCamera.GetScreenFadeStatus() == DARK_SCREEN &&
                              TheCamera.GetFadingDirection() != FADING_IN;
        inGameplay = FindPlayerPed() != NULL && !inMenu && !darkHold && !CCutsceneMgr::IsCutsceneProcessing() &&
                     !TheCamera.m_WideScreenOn;
    } else if (gGameState == GS_FRONTEND) {
        uiReady = true;
        inMenu = true;
    }
    const int activeBottomMode = PortTestHarnessBottomScreenMode(GetBottomScreenMode());
    const int activeTopHudMode = PortTestHarnessTopHudMode(GetTopHudMode());
    PortBottomUiSyncState(uiReady, inMenu, inGameplay, activeBottomMode, activeTopHudMode);

    // Keep gyroscope hardware powered only during active unpaused gameplay.
    const bool gyroGameplay = inGameplay && !CTimer::m_UserPause && !CTimer::m_CodePause;
    PortFrontendSyncGyroCalibration(inMenu);
    PortGyroSyncActive(gyroGameplay);
    PortGyroSample();
    // A settings write takes several frames, which only a menu can hide.
    if (inMenu)
        PortFrontendStoreGyroBias();

    static touchPosition lastTouch = {0, 0};
    u32 touchKeysDown = hidKeysDown();
    u32 touchKeysHeld = hidKeysHeld();
    u32 touchKeysUp = hidKeysUp();
    if (gGameState == GS_PLAYING_GAME) {
        const bool activityActive = CTheScripts::IsPlayerOnAMission() != 0 ||
                                    CTheScripts::bAlreadyRunningAMissionScript != 0 ||
                                    CTheScripts::bMiniGameInProgress != 0 ||
                                    (CGangWars::GangWarFightingGoingOn() && !CGangWars::bTrainingMission);
        if (PortMissionRetryUpdateOtherActivity(activityActive))
            PortBottomUiMarkDirty();
        PortMissionRetryTickInput retryTick;
        retryTick.nowMs = (uint32_t)osGetTime();
        retryTick.inGameplayState = CGameLogic::GameState == CGameLogic::GAMESTATE_PLAYING;
        retryTick.playerAliveAndPlaying =
            FindPlayerPed() != NULL && CWorld::Players[CWorld::PlayerInFocus].PlayerState == CPlayerInfo::PLAYERSTATE_PLAYING;
        retryTick.screenClear = TheCamera.GetScreenFadeStatus() == CLEAR_SCREEN;
        retryTick.inMenu = inMenu;
        retryTick.onMission = CTheScripts::IsPlayerOnAMission() != 0;
        retryTick.inCutscene = CCutsceneMgr::IsCutsceneRunning() || CCutsceneMgr::IsCutsceneProcessing();
        retryTick.widescreenOn = TheCamera.m_WideScreenOn != 0;
        if (PortMissionRetryTickPrompt(retryTick))
            PortBottomUiMarkDirty();
        if (!resumedFromSuspend && !suppressCheatEdgesOnResume &&
            PortBottomUiIsRetryBannerActive()) {
            // Confirm quick-retry with L+R+Select so it never collides with movement or Trip Skip.
            const u32 retryChord = KEY_L | KEY_R | KEY_SELECT;
            if ((touchKeysHeld & retryChord) == retryChord && (touchKeysDown & retryChord) != 0) {
                retryChordTriggered = true;
                if (!PortMissionRetryRequest())
                    AudioEngine.ReportFrontendAudioEvent(AUDIO_EVENT_FRONTEND_ERROR, 0.0f, 1.0f);
            }
        }
    }
    int scriptTouchX = 0;
    int scriptTouchY = 0;
    const bool scriptTouch = PortTestHarnessApplyTouch(&scriptTouchX, &scriptTouchY, KEY_TOUCH, &touchKeysDown,
                                                       &touchKeysHeld, &touchKeysUp);

    if (touchKeysDown & KEY_TOUCH) {
        hidTouchRead(&lastTouch);
        if (scriptTouch) {
            lastTouch.px = (u16)scriptTouchX;
            lastTouch.py = (u16)scriptTouchY;
        }
        touchActive = true;
        if (PortBottomUiIsDiagActive()) {
            if ((gGameState == GS_PLAYING_GAME || gGameState == GS_FRONTEND) &&
                PortBottomRectContains(PortBottomDiagExitRect(), lastTouch.px, lastTouch.py)) {
                diagTouchPass = false;
                PortBottomUiTouchDown(lastTouch.px, lastTouch.py);
            } else {
                diagTouchPass = true;
                PortDiagScreenTouch(lastTouch.px, lastTouch.py);
            }
        } else {
            diagTouchPass = false;
            PortBottomUiTouchDown(lastTouch.px, lastTouch.py);
        }
    } else if ((touchKeysHeld & KEY_TOUCH) && touchActive) {
        hidTouchRead(&lastTouch);
        if (scriptTouch) {
            lastTouch.px = (u16)scriptTouchX;
            lastTouch.py = (u16)scriptTouchY;
        }
        if (!diagTouchPass)
            PortBottomUiTouchMove(lastTouch.px, lastTouch.py);
    }

    if ((touchKeysUp & KEY_TOUCH) && touchActive) {
        // Use the last held coordinate because libctru zeros touchPosition on release.
        touchActive = false;
        if (!diagTouchPass)
            PortBottomUiTouchUp(lastTouch.px, lastTouch.py);
        diagTouchPass = false;
    }
}

long DInput_InitMouseDevice(bool)
{
    return 1;
}

long DInput8_GetMouseState(DIMOUSESTATE2 *state)
{
    if (state)
        memset(state, 0, sizeof(*state));
    return 1;
}

void DIReleaseMouse() {}
int CapturePad(unsigned int padID)
{
    if (padID != 0)
        return 0;
    // Restore defaults after shared control reset.
    if (ControlsManager.GetControllerKeyAssociatedWithAction(PED_FIREWEAPON, JOY_STICK) == NO_JOYBUTTONS)
        InitialiseNativeControls();

    Port3dsMappedState mapped;
    Port3dsInputState input = nativeInput;
    if (resetInputChordPending) {
        // Treat buttons still held across a reset as already down without arming Select tap.
        resetInputChordPending = false;
        inputRemapState.held.buttons = nativeInput.buttons;
        inputRemapState.held.selectUsed = true;
    }
    bool skipPress = false;
    PortTestHarnessApplyInput(&input, &skipPress);
    const unsigned physicalButtons = input.buttons;
    rawCheatPadButtons = (uint32_t)physicalButtons;
    uint32_t suppressed = 0u;
    // Suppress cheat edges on resume, retry chords, overlays, or SELECT modifier holds.
    if (suppressCheatEdgesOnResume || retryChordTriggered ||
        PortBottomUiIsDiagActive() || PortBottomUiIsPoolViewActive() ||
        (rawCheatPadButtons & PORT3DS_BUTTON_SELECT) != 0u) {
        suppressed = ~0u;
    }
    suppressCheatEdgesOnResume = false;
    retryChordTriggered = false;
    suppressedCheatPadButtons = suppressed;
    // Menus and input scripts always use the default layout, so neither depends on stored bindings.
    const bool inMenu = FrontEndMenuManager.m_bMenuActive != 0;
    const bool defaultLayout = inMenu || PortTestHarnessDefaultLayout();
    const Port3dsControlMap &controlMap = defaultLayout ? Port3dsDefaultControlMap() : PortControlMap();
    // The physical D-Pad plays the rhythm challenges, whatever functions its buttons have.
    const Port3dsRhythmChallenge challenge = RunningRhythmChallenge();
    const bool swapCStickDpad = !defaultLayout && GetSwapCStickDpad();
    const bool dpadTaken = challenge != PORT3DS_CHALLENGE_NONE;
    const bool yieldSwap = PortBottomUiIsPoolViewActive() || PortBottomUiIsDiagActive();
    Port3dsFilterSwappedSelectDpad(&input, &swappedDpadHeld, swapCStickDpad, inMenu, dpadTaken, yieldSwap);
    Port3dsSwapCStickDpad(&input, swapCStickDpad, inMenu, dpadTaken, yieldSwap);
    PortBottomUiMergeTouchSticks(&input.circleX, &input.circleY, &input.cStickX, &input.cStickY);
    const unsigned oldLayoutFunctions = PortBottomUiOldLayoutInput(&input);
    // Apply stick sensitivity to camera rates while keeping camera axes full-range.
    Port3dsSetCameraSensitivity(AxisStickSensitivity(controlMap, PORT3DS_AXIS_CAMERA_X),
                                AxisStickSensitivity(controlMap, PORT3DS_AXIS_CAMERA_Y));
    Port3dsCStickConfig cstickCfg;
    cstickCfg.sensitivityPct = PORT_3DS_CSTICK_SENS_DEFAULT;
    cstickCfg.deadzonePct = GetCStickDeadzone();
    const int stickCurve = GetStickCurve();
    // Keep menu stick navigation linear at full sensitivity regardless of gameplay tuning.
    Port3dsStickConfig circleCfg;
    circleCfg.sensitivityPct = inMenu ? PORT_3DS_CPAD_SENS_DEFAULT : GetCirclePadSensitivity();
    circleCfg.deadzonePct = PORT_3DS_CPAD_DEADZONE_DEFAULT;
    circleCfg.curveMode = inMenu ? PORT_3DS_STICK_CURVE_LINEAR : stickCurve;
    Port3dsMapInput(input, &mapped, NULL, NULL, stickCurve);
    PortControlCaptureFeed(physicalButtons);
    Port3dsStickConfig cstickAxisCfg;
    cstickAxisCfg.sensitivityPct = GetCStickSensitivity();
    cstickAxisCfg.deadzonePct = cstickCfg.deadzonePct;
    cstickAxisCfg.curveMode = stickCurve;
    const int controlSet = PortControlSet();
    Port3dsRouteSticks(input, controlMap, controlSet, circleCfg, cstickAxisCfg, &mapped);
    const unsigned dpad = Port3dsRemapButtons(controlMap, controlSet, input.buttons, inMenu,
                                              challenge != PORT3DS_CHALLENGE_NONE, &inputRemapState, &mapped);
    if (oldLayoutFunctions)
        Port3dsRunFunctions(Port3dsRunningFunctions(mapped) | oldLayoutFunctions, &mapped);
    PortTestHarnessLogControls(controlSet, input.buttons, mapped);
    Port3dsApplyRhythmDpad(&mapped, challenge, dpad);
    SendNativeActions(mapped.actions);
    ScreenActions(mapped.actions);

    DIJOYSTATE2 state;
    memset(&state, 0, sizeof(state));
    state.lX = mapped.leftX;
    state.lY = mapped.leftY;
    state.lZ = mapped.rightX;
    state.lRz = mapped.rightY;
    for (int i = 0; i < 4; i++)
        state.rgdwPOV[i] = 0xffffffffu;
    memcpy(state.rgbButtons, mapped.buttons, sizeof(mapped.buttons));
    // Press Cross (button index 1) to skip active cutscenes during scripted startup.
    if (skipPress)
        state.rgbButtons[1] = 0x80;

    if (inputRemapState.resumed)
        ResumeHeldInputs(inputRemapState.resumed);
    if (ControlsManager.m_bJoyJustInitialised) {
        ControlsManager.m_OldJoyState = state;
        ControlsManager.m_NewJoyState = state;
        ControlsManager.m_bJoyJustInitialised = false;
    } else {
        ControlsManager.m_OldJoyState = ControlsManager.m_NewJoyState;
        ControlsManager.m_NewJoyState = state;
    }

    padID = CPad::GetMapPadOneToPadTwo() != 0;
    RsPadEventHandler(rsPADBUTTONUP, &padID);
    RsPadEventHandler(rsPADBUTTONDOWN, &padID);

    CPad *pPad = CPad::GetPad(padID);
    float padX1 = state.lX * 0.0005f;
    float padY1 = state.lY * 0.0005f;
    float padX2 = state.lZ * 0.0005f;
    float padY2 = state.lRz * 0.0005f;

    if (padX1 != 0.0f)
        pPad->PCTempJoyState.LeftStickX = padX1 * PAD_STICK_RANGE;
    if (padY1 != 0.0f)
        pPad->PCTempJoyState.LeftStickY = padY1 * PAD_STICK_RANGE;
    if (padX2 != 0.0f)
        pPad->PCTempJoyState.RightStickX = padX2 * PAD_STICK_RANGE;
    if (padY2 != 0.0f)
        pPad->PCTempJoyState.RightStickY = padY2 * PAD_STICK_RANGE;
    PortPoolUiApplyPad(PortBottomUiIsPoolViewActive());
    return 0;
}
extern "C" void gtaTranslateShiftKey(RsKeyCodes *, int) {}

int PortWindowGetVideoModes(PortVideoMode *modes, int maxModes)
{
    if (maxModes <= 0)
        return 0;
    modes[0].width = 400;
    modes[0].height = 240;
    modes[0].depth = 32;
    modes[0].fullScreen = true;
    modes[0].refreshRate = 60;
    return 1;
}

void PortWindowSetVideoMode(const PortVideoMode &) {}
void PortWindowSwap(bool) {}
bool PortWindowIsHeadless() { return false; }

void PortDescribeAddress(const void *, char *text, unsigned size)
{
    if (size)
        text[0] = '\0';
}

extern "C" BOOL WINAPI ClientToScreen(HWND, LPPOINT)
{
    return TRUE;
}

extern "C" BOOL WINAPI SetCursorPos(int, int)
{
    return TRUE;
}

void ShowMissingDataScreen()
{
#ifdef GTASA_3DS_SEPARATE_ROOT
    const char *missingLines[] = {
        "Game files were not found on the SD card.",
        "",
        "Expected folder:",
        "  " GTASA_3DS_ROOT,
        "",
        "Copy game data (data/gta.dat and",
        "models/gta3.img) there and relaunch.",
    };
#else
    const char *missingLines[] = {
        "Game files were not found on the SD card.",
        "",
        "Expected folders:",
        "  " GTASA_3DS_ROOT " (PC 1.0)",
        "  " GTASA_3DS_PS2_ROOT " (PS2 disc)",
        "",
        "Copy data/gta.dat and models/gta3.img",
        "into either folder and relaunch.",
    };
#endif
    PortEarlyErrorScreen("Missing Game Files", missingLines,
                         (int)(sizeof(missingLines) / sizeof(missingLines[0])),
                         "Press any button to exit.", 0);
}

int main(int argc, char **argv)
{
    // Resolve the active PC or PS2 data root before logs, queues, or heap reports touch the card.
    hidScanInput();
    const bool holdPicker = (hidKeysHeld() & (KEY_L | KEY_SELECT)) != 0;
    const PortDataRootResolution bootResolution = PortDataResolveBoot(holdPicker);
    if (bootResolution == PORT_DATA_RES_PICKER_REQUIRED) {
        const PortDataRootChoice prev = PortDataGetRememberedChoice();
        bool chosenPs2 = (prev == PORT_DATA_CHOICE_PS2);
        bool remember = (prev != PORT_DATA_CHOICE_NONE);
        if (!PortEarlyBootPicker(chosenPs2, remember, &chosenPs2, &remember))
            return 0;
        PortDataSetActive(chosenPs2);
        PortDataSaveRememberedChoice(remember ? (chosenPs2 ? PORT_DATA_CHOICE_PS2 : PORT_DATA_CHOICE_PC)
                                              : PORT_DATA_CHOICE_NONE);
    } else if (bootResolution == PORT_DATA_RES_NONE_AVAILABLE) {
        ShowMissingDataScreen();
        gfxExit();
        return 1;
    }
    snprintf(dataPath, sizeof(dataPath), "%s", PortDataRootPath());
    PortLocRefreshDataRoot();
    PortVfxSetPs2DataSet(PortDataIsPs2());

    const PortTestQueueAction queueAction = PortTestQueueInit();
    if (queueAction == PORT_TEST_QUEUE_EXIT_NOW)
        return 0;
    const bool queueActive = (queueAction == PORT_TEST_QUEUE_RUN);
    (void)queueActive;
    PortCpuClockApply(false);
    PortStartupMark("system and data directory");
    bool firstRun = true;
    bool menuMemoryLogged = false;
    RwV2d pos;

    PortDiagScreenInit();
    PortDiagEvent("startup", "native citro3d");
    PortDiagEvent("data root", PortDataRoot());
    bool installedCia = DescribeSystem();
    PortCpuClockReport();
    PortTestQueueReport();
    PortVfxSetOldModelLimits(PortStreamOldLimitsActive());
    if (!PortHeapGrantReport()) {
        PortHeapGrantHalt();
        PortDiagScreenShutdown();
        PortTestQueueFinish("memory grant halt");
        return 1;
    }
    PortMemoryInit();
    PortGpuReleaseReserve(PORT_GPU_RELEASE_INITIAL_CAPACITY);
    if (!PortSelectDataDirectory(NULL, NULL)) {
        PortDiagEvent("startup failed", "data directory");
        ShowMissingDataScreen();
        PortGpuReleaseShutdown();
        PortDiagScreenShutdown();
        PortTestQueueFinish("data directory");
        gfxExit();
        return 1;
    }
    // Plan the texture cache before RenderWare starts and defer UI until rsCAMERASIZE.
    PortTexCachePlanResult texCachePlan = PortTexCachePlan();
    const bool detectedPs2 = (PortTexCacheDetectedDataSet() == PORT_TEXCACHE_DATASET_PS2);
    PortVfxSetPs2DataSet(PortDataIsPs2() || detectedPs2);
    // Re-apply full-grant PS2 pool budgets when PS2 data lives in the default folder.
    if (detectedPs2 && !PortDataIsPs2() && PortHeapGrantMode() == PORT_HEAP_FULL) {
        PortHeapSplit split = PortHeapSplitForGrant(PortHeapGrantGrantedKib() * 1024u);
        split.mode = PortHeapGrantMode();
        split.heap = PortHeapGrantHeapKib() * 1024u;
        split.linear = PortHeapGrantLinearKib() * 1024u;
        PortHeapSplitApplyPs2FullGrant(&split);
        char capsText[32];
        unsigned texCap = 0u, streamCap = 0u;
        if (PortReadMemoryCapsFile(capsText, sizeof(capsText)) >= 0 &&
            sscanf(capsText, "%u %u", &texCap, &streamCap) == 2 &&
            texCap >= 1u && texCap <= 64u && streamCap >= 1u && streamCap <= 64u) {
            PortHeapSplitSetCapsForDataSet(&split, texCap * 1024u * 1024u, streamCap * 1024u * 1024u, true);
        }
        PortMemorySetBudgets(split.texture, split.streaming);
        char detail[96];
        snprintf(detail, sizeof(detail), "ps2 detected texturePool=%lu KiB streaming=%lu KiB",
                 (unsigned long)(split.texture / 1024u), (unsigned long)(split.streaming / 1024u));
        PortDiagEvent("memory budget", detail);
    }
    if (texCachePlan == PORT_TEXCACHE_NEEDS_UI)
        PortTexCacheSetSuspended(true);
    // Record the installed version, package mode, and executable path for updates.
    PortUpdateInit(argc, argv, installedCia);
    // Apply production rendering defaults before optional test-harness overrides run.
    PortGpuSetExplicitFlush(true);
#ifdef GTASA_3DS_TEST_HARNESS
    PortGrassSetMode(PORT_GRASS_GROUPS);
#endif
    PortRenderSetDirectDraws(true);
    PortRenderSetIm2DBuffer(true);
    PortRenderSetCommandParts(true);
    PortVehicleLodSetFarWheels(false);
    PortVehicleLodSetWheelSets(true);
#ifdef GTASA_3DS_TEST_HARNESS
    PortRenderSetWorldApart(false);
#endif
    PortTestHarnessInit();
#ifdef GTASA_3DS_TEST_HARNESS
    if (RsGlobal.quit) {
        PortGpuReleaseShutdown();
        PortDiagFlush();
        PortDiagScreenShutdown();
        PortTestQueueFinish(exitReason ? exitReason : "script error");
        gfxExit();
        return 0;
    }
#endif
    PortStartupMark("rsINITIALIZE");
    if (RsEventHandler(rsINITIALIZE, NULL) == rsEVENTERROR) {
        PortDiagFailure("startup initialize", "rsINITIALIZE", 0);
        PortDiagFlush();
        PortGpuReleaseShutdown();
        PortDiagScreenShutdown();
        PortTestQueueFinish("rsINITIALIZE");
        return 1;
    }

    ControlsManager.MakeControllerActionsBlank();
    ControlsManager.InitDefaultControlConfiguration();
    ControlsManager.InitDefaultControlConfigMouse(MousePointerStateHelper.GetMouseSetUp(),
                                                  FrontEndMenuManager.m_ControlMethod == 0);
    PortStartupMark("rsRWINITIALIZE");
    if (!RsEventHandler(rsRWINITIALIZE, PsGlobal.hWnd)) {
        PortDiagFailure("startup initialize", "rsRWINITIALIZE", 0);
        RsEventHandler(rsTERMINATE, NULL);
        PortGpuReleaseShutdown();
        PortDiagFlush();
        PortDiagScreenShutdown();
        PortTestQueueFinish("rsRWINITIALIZE");
        return 1;
    }

    PortStartupMark("settings and controls");
    PortMemorySnapshot("renderer");
    RwRect rect = {0, 0, RsGlobal.screenWidth, RsGlobal.screenHeight};
    RsEventHandler(rsCAMERASIZE, &rect);
    // Run texture cache conversion or notice inside the native GTA SA UI.
    if (texCachePlan == PORT_TEXCACHE_NEEDS_UI) {
        bool texCacheOk = PortTexCacheRun();
        if (!texCacheOk) {
            RsEventHandler(rsRWTERMINATE, NULL);
            RsEventHandler(rsTERMINATE, NULL);
            PortGpuReleaseShutdown();
            CMemoryMgr::Shutdown();
            PortDiagEvent("clean exit", "Home");
            PortDiagScreenShutdown();
            PortTestQueueFinish("Home");
            return 0;
        }
        PortTexCacheSetSuspended(false);
    }
    {
        const u64 titleId = 0x0004000000000000ULL | ((u64)GTASA_3DS_CIA_UNIQUE_ID << 8);
        const bool bannerCia = installedCia && !envIsHomebrew();
        bool ranTestBannerRepack = false;
#ifdef GTASA_3DS_TEST_HARNESS
        char bannerTestBuf[32];
        if (PortConsumeTestBannerRepack(bannerTestBuf, sizeof(bannerTestBuf)) >= 0) {
            ranTestBannerRepack = true;
            int testPreset = PORT_BANNER_PRESET_GROVE_STREET;
            if (bannerTestBuf[0] >= '0' && bannerTestBuf[0] <= '4')
                testPreset = bannerTestBuf[0] - '0';
            PortDiagEvent("test switch", "banner repack test");
            uint32_t sysResult = 0u;
            int32_t status = PortProgressScreenApplyBanner(
                titleId, getDvdGamePath(), PortGameUserDirectory(), testPreset,
                PortUpdateCurrentVersion(), true, &sysResult);
            char detail[96];
            snprintf(detail, sizeof(detail), "preset=%d status=%d result=0x%08lX",
                     testPreset, (int)status, (unsigned long)sysResult);
            PortDiagEvent("banner repack test", detail);
            PortDiagFlush();
            if (status == PORT_BANNER_OK) {
                if (testPreset != PORT_BANNER_PRESET_DEFAULT)
                    testPreset = PORT_BANNER_PRESET_GROVE_STREET;
                SetBannerPreset(testPreset);
                UserSettingsSave();
                if (!queueActive)
                    PortUpdateRequestRestart();
                else
                    PortUpdateMarkRestartSkip();
                RsEventHandler(rsRWTERMINATE, NULL);
                RsEventHandler(rsTERMINATE, NULL);
                PortGpuReleaseShutdown();
                CMemoryMgr::Shutdown();
                PortDiagEvent("clean exit", "Banner");
                PortDiagFlush();
                PortDiagScreenShutdown();
                if (queueActive)
                    PortTestQueueFinish("Banner");
                else
                    PortUpdateFinishRestart(titleId);
                return 0;
            }
            if (queueActive) {
                RsEventHandler(rsRWTERMINATE, NULL);
                RsEventHandler(rsTERMINATE, NULL);
                PortGpuReleaseShutdown();
                CMemoryMgr::Shutdown();
                PortDiagEvent("clean exit", "BannerFail");
                PortDiagFlush();
                PortDiagScreenShutdown();
                PortTestQueueFinish("BannerFail");
                return 0;
            }
        }
#endif
        const bool canEvaluateBanner =
            bannerCia && PortBannerSysHasLumaPxi() &&
            !PortTestHarnessNewGameActive() && !PortTestTexCacheRequested() &&
            !PortTestTexCacheOffRequested() && !PortRepeatable() &&
            !PortUpdateSkipInitialBanner() && !queueActive && !ranTestBannerRepack;
        if (canEvaluateBanner) {
            PortBannerLaunchAction bannerAction = PortBannerEvaluateLaunch(
                bannerCia, GTASA_3DS_CUSTOM_BRANDING != 0, getDvdGamePath(),
                PortGameUserDirectory(), GetBannerPreset(), PortUpdateCurrentVersion());
            // Avoid prompting twice on dual-edition cards when the other edition already handled the banner.
            if (bannerAction == PORT_BANNER_LAUNCH_PROMPT && PortDataBothAvailable()) {
                const char *otherUserDir = PortDataIsPs2() ? GTASA_3DS_USER_PATH : GTASA_3DS_PS2_USER_PATH;
                PortBannerState otherState;
                if (PortBannerLoadState(otherUserDir, &otherState) && otherState.prompted &&
                    (otherState.declined ||
                     strcmp(otherState.appliedVersion, PortUpdateCurrentVersion()) == 0)) {
                    bannerAction = PORT_BANNER_LAUNCH_NONE;
                }
            }
            if (bannerAction != PORT_BANNER_LAUNCH_NONE) {
                bool apply = (bannerAction == PORT_BANNER_LAUNCH_RESUME);
                int chosenPreset = PORT_BANNER_PRESET_GROVE_STREET;
                if (bannerAction == PORT_BANNER_LAUNCH_PROMPT) {
                    apply = PortProgressScreenShowBannerChoice(&chosenPreset);
                    if (PortSuspendExiting()) {
                        RsEventHandler(rsRWTERMINATE, NULL);
                        RsEventHandler(rsTERMINATE, NULL);
                        PortGpuReleaseShutdown();
                        CMemoryMgr::Shutdown();
                        PortDiagEvent("clean exit", "Home");
                        PortDiagScreenShutdown();
                        PortTestQueueFinish("Home");
                        return 0;
                    }
                    if (!apply || chosenPreset == PORT_BANNER_PRESET_DEFAULT) {
                        PortBannerState state;
                        memset(&state, 0, sizeof(state));
                        state.prompted = true;
                        state.declined = true;
                        state.wantedPreset = PORT_BANNER_PRESET_DEFAULT;
                        state.appliedPreset = PORT_BANNER_PRESET_DEFAULT;
                        PortBannerSaveState(PortGameUserDirectory(), state);
                        apply = false;
                    }
                }
                if (apply) {
                    if (chosenPreset != PORT_BANNER_PRESET_DEFAULT)
                        chosenPreset = PORT_BANNER_PRESET_GROVE_STREET;
                    // Preserve prior applied metadata and clear stale failure markers before building.
                    PortBannerState pending;
                    PortBannerLoadState(PortGameUserDirectory(), &pending);
                    pending.prompted = false;
                    pending.declined = false;
                    pending.wantedPreset = chosenPreset;
                    pending.failedVersion[0] = '\0';
                    pending.failedAssetSig = 0u;
                    PortBannerSaveState(PortGameUserDirectory(), pending);

                    uint32_t sysResult = 0u;
                    int32_t status = PortProgressScreenApplyBanner(
                        titleId, getDvdGamePath(), PortGameUserDirectory(), chosenPreset,
                        PortUpdateCurrentVersion(), true, &sysResult);
                    if (status == PORT_BANNER_OK) {
                        SetBannerPreset(chosenPreset);
                        UserSettingsSave();
                        PortDiagEvent("banner",
                                      bannerAction == PORT_BANNER_LAUNCH_RESUME
                                          ? "resume applied"
                                          : "first launch applied");
                        PortUpdateRequestRestart();
                        RsEventHandler(rsRWTERMINATE, NULL);
                        RsEventHandler(rsTERMINATE, NULL);
                        PortGpuReleaseShutdown();
                        CMemoryMgr::Shutdown();
                        PortDiagEvent("clean exit", "Banner");
                        PortDiagFlush();
                        PortDiagScreenShutdown();
                        PortUpdateFinishRestart(titleId);
                        return 0;
                    }
                    char detail[96];
                    snprintf(detail, sizeof(detail), "preset=%d status=%d result=0x%08lX",
                             chosenPreset, (int)status, (unsigned long)sysResult);
                    PortDiagEvent("banner apply deferred", detail);
                    if (PortSuspendExiting()) {
                        PortBannerSaveState(PortGameUserDirectory(), pending);
                        RsEventHandler(rsRWTERMINATE, NULL);
                        RsEventHandler(rsTERMINATE, NULL);
                        PortGpuReleaseShutdown();
                        CMemoryMgr::Shutdown();
                        PortDiagEvent("clean exit", "Home");
                        PortDiagScreenShutdown();
                        PortTestQueueFinish("Home");
                        return 0;
                    }
                    PortBannerState reloaded;
                    if (PortBannerLoadState(PortGameUserDirectory(), &reloaded))
                        pending = reloaded;
                    pending.declined = false;
                    pending.wantedPreset = PORT_BANNER_PRESET_GROVE_STREET;
                    snprintf(pending.failedVersion, sizeof(pending.failedVersion), "%s",
                             PortUpdateCurrentVersion());
                    pending.failedAssetSig = PortBannerComputeAssetsSignature(getDvdGamePath());
                    PortBannerSaveState(PortGameUserDirectory(), pending);
                    if (bannerAction == PORT_BANNER_LAUNCH_PROMPT) {
                        const char *failLines[1] = {PortLocGet("prog.banner.failed_body")};
                        PortProgressScreenShowNotice(PortLocGet("prog.banner.failed_title"), failLines, 1,
                                                     PortLocGet("prog.press_continue"), 0);
                        if (PortSuspendExiting()) {
                            RsEventHandler(rsRWTERMINATE, NULL);
                            RsEventHandler(rsTERMINATE, NULL);
                            PortGpuReleaseShutdown();
                            CMemoryMgr::Shutdown();
                            PortDiagEvent("clean exit", "Home");
                            PortDiagScreenShutdown();
                            PortTestQueueFinish("Home");
                            return 0;
                        }
                    }
                }
            }
        }
    }
    InitialiseNativeControls();
    if (!UserSettingsHasMenuAndControls())
        FrontEndMenuManager.SaveSettings();
    PortBottomUiInit();

    for (;;) {
        PortResetInputChordState();
        pos.x = RsGlobal.screenWidth * 0.5f;
        pos.y = RsGlobal.screenHeight * 0.5f;
        RsMouseSetPos(&pos);
        gamma.init();

        while (!RsGlobal.quit && !FrontEndMenuManager.m_WantsToRestartGame) {
            unsigned long long frameStartNs = PortNanoseconds();
            PortCountersFrameStart();
            PORT_UPDATE(PORT_UPDATE_OTHER_INPUT, MessageLoop());
            if (RsGlobal.quit || FrontEndMenuManager.m_WantsToRestartGame)
                break;
            // Reap finished updater worker threads and release APT sleep locks.
            PortUpdatePoll();
            if (resumedFromSuspend) {
                resumedFromSuspend = false;
                suppressCheatEdgesOnResume = true;
                frameStartNs = PortNanoseconds();
                PortCountersFrameStart();
            }
            if (!IsForeground()) {
                suppressCheatEdgesOnResume = true;
                PortResetInputChordState();
                CancelBottomUiTouch();
                Sleep(100);
                continue;
            }

            switch (gGameState) {
            case GS_START_UP:
                PortStartupMark("movie states");
                gGameState = GS_INIT_LOGO_MPEG;
                break;
            case GS_INIT_LOGO_MPEG:
                gGameState = GS_LOGO_MPEG;
                break;
            case GS_LOGO_MPEG:
                CPad::UpdatePads();
                gGameState = GS_INIT_INTRO_MPEG;
                break;
            case GS_INIT_INTRO_MPEG:
                gGameState = GS_INTRO_MPEG;
                break;
            case GS_INTRO_MPEG:
                CPad::UpdatePads();
                gGameState = GS_INIT_ONCE;
                break;
            case GS_INIT_ONCE: {
                PortDiagEvent("state", "GS_INIT_ONCE");
                PortSuspendBeginLoad(EndDuringLoad);
                const bool skipBanner = PortUpdateSkipInitialBanner();
                if (!skipBanner) {
                    PortStartupMark("title splashes");
                    CLoadingScreen::Init(true);
                    PortStartupMark("title fade in");
                    CLoadingScreen::DoPCTitleFadeIn();
                } else {
                    PortProgressScreenBegin(true);
                    PortProgressState restartProg;
                    memset(&restartProg, 0, sizeof(restartProg));
                    restartProg.title = PortLocGet("prog.load.title");
                    restartProg.subtitle = PortLocGet("prog.load.init_data");
                    restartProg.fraction = 0.20f;
                    PortProgressScreenRender(restartProg);
                }
                PortStartupMark("essentials after RW");
                if (!CGame::InitialiseEssentialsAfterRW()) {
                    if (skipBanner && PortProgressScreenActive())
                        PortProgressScreenEnd();
                    PortSuspendEndLoad();
                    RsGlobal.quit = TRUE;
                    break;
                }
                if (skipBanner && PortProgressScreenActive()) {
                    PortProgressState restartProg;
                    memset(&restartProg, 0, sizeof(restartProg));
                    restartProg.title = PortLocGet("prog.load.title");
                    restartProg.subtitle = PortLocGet("prog.load.sub_loading");
                    restartProg.fraction = 0.55f;
                    PortProgressScreenRender(restartProg);
                }
                PortSuspendPumpLoad();
                PortStartupMark("core data after RW");
                // The sound engine reports no reason when one of its files is bad.
                StopOnBrokenAudioFile();
                CGame::InitialiseCoreDataAfterRW();
                if (skipBanner && PortProgressScreenActive()) {
                    PortProgressState restartProg;
                    memset(&restartProg, 0, sizeof(restartProg));
                    restartProg.title = PortLocGet("prog.load.title");
                    restartProg.subtitle = PortLocGet("prog.load.sub_loading");
                    restartProg.fraction = 0.95f;
                    PortProgressScreenRender(restartProg);
                }
                PortSuspendEndLoad();
                PortMemorySnapshot("init");
                gGameState = GS_INIT_FRONTEND;
                break;
            }
            case GS_INIT_FRONTEND:
                FrontEndMenuManager.m_bWantsToOpenMenu = true;
                FrontEndMenuManager.m_MainMenu = true;
                gGameState = GS_FRONTEND;
                PortDiagEvent("state", "GS_FRONTEND");
                PortMemorySnapshot("frontend");
                if (PortProgressScreenActive())
                    PortProgressScreenEnd();
                if (CLoadingScreen::IsActive()) {
                    PortStartupMark("title fade out");
                    CLoadingScreen::DoPCTitleFadeOut();
                    PortStartupMark("splash release");
                    CLoadingScreen::Shutdown(false);
                    PortMemorySnapshot("splash release");
                }
                PortStartupMark("menu");
                // Start the background update check only when entering the interactive menu.
                if (!PortTestHarnessNewGameActive()) {
                    PortUpdateSetChannel((PortUpdateChannel)GetUpdateChannel());
                    PortUpdateStartBackgroundCheck();
                }
                break;
            case GS_FRONTEND:
                if (!PortTestHarnessNewGameActive())
                    PortUpdateStartBackgroundCheck();
                RsEventHandler(rsFRONTENDIDLE, NULL);
                if (!menuMemoryLogged) {
                    PortMemorySnapshot("menu");
                    menuMemoryLogged = true;
                    // Open the update screen directly when mock updater testing is active.
                    if (PortUpdateConsumeAutoOpen()) {
                        aScreens[SCR_UPDATE].m_nParentScreen = SCR_MAINMENU;
                        aScreens[SCR_UPDATE].m_nParentOption = 0;
                        FrontEndMenuManager.SwitchToNewScreen(SCR_UPDATE);
                    }
                }
                if (PortTestHarnessShouldAutoStartNewGame() && FrontEndMenuManager.m_bMenuActive) {
                    // Exit the menu immediately when the new-game test marker is set.
                    FrontEndMenuManager.m_bMenuActive = false;
                    // Release menu textures explicitly as SwitchMenuOnAndOff does on normal exit.
                    FrontEndMenuManager.UnloadTextures();
                    CTimer::EndUserPause();
                    gamma.setGamma(FrontEndMenuManager.m_PrefsBrightness / BRIGHTNESS_GAMMA_SCALE, true);
                }
                if (FrontEndMenuManager.m_bMenuActive && !FrontEndMenuManager.WantsToLoad)
                    break;
                if (FrontEndMenuManager.WantsToLoad)
                    gGameState = GS_INIT_PLAYING_GAME;
                else if (PortTestHarnessShouldAutoStartNewGame()) {
                    gGameState = GS_INIT_PLAYING_GAME;
                    break;
                } else
                    break;
            case GS_INIT_PLAYING_GAME:
                // Release updater network services before starting gameplay allocations.
                PortUpdateShutdown();
                PortSuspendBeginLoad(EndDuringLoad);
                PortStartupMark("loading tune");
                AudioEngine.StartLoadingTune();
                // Clear both bottom buffers so the menu card does not freeze during load.
                for (int i = 0; i < 2; i++) {
                    if (DoRWStuffStartOfFrame(0, 0, 0, 0, 0, 0, 255)) {
                        PortBottomUiClearForTransition();
                        DoRWStuffEndOfFrame();
                    }
                }
                // Show top-screen loading and collision cache progress while initializing.
                if (!FrontEndMenuManager.WantsToLoad)
                    PortMissionRetryClearSnapshot();
                PortLoadProgressBegin();
                InitialiseGame();
                PortLoadProgressEnd();
                gGameState = GS_PLAYING_GAME;
                PortDiagEvent("state", "GS_PLAYING_GAME");
                PortMemorySnapshot("playing");
                FrontEndMenuManager.m_MainMenu = false;
                PortStartupMark("audio after loading");
                AudioEngine.InitialisePostLoading();
                PortSuspendEndLoad();
                PortStartupMark("intro to control");
                PortTestHarnessOnPlayingStart();
                break;
            case GS_PLAYING_GAME:
                PORT_UPDATE(PORT_UPDATE_OTHER_HARNESS, PortTestHarnessTickPlaying());
                StartupControlUpdate();
                RsEventHandler(rsIDLE, (void *)TRUE);
                // Record the player world coordinates for frame performance counters.
                if (FindPlayerPed()) {
                    CVector place = FindPlayerCoors();
                    PortCountersPlace(place.x, place.y, place.z);
                }
                break;
            }
            // Hand pending log lines to the background worker every frame.
            PortDiagPoll();
            PortHeapPoll();
            // Attribute lower-screen diagnostic redraw time to the diagnostics counter.
            unsigned long long diagnostics = PortCountersNow();
            PortDiagScreenFrame(frameStartNs);
            PortCountersAdd(PORT_COST_DIAGNOSTICS, diagnostics);
            PortCountersFrameEnd();
        }

        FrontEndMenuManager.UnloadTextures();
        FrontEndMenuManager.m_bMenuActive = false;
        FrontEndMenuManager.m_bWantsToCloseMenu = false;
        PortBottomUiResetForMenu();
        PortBottomUiSyncState(false, false, false,
                              PortTestHarnessBottomScreenMode(GetBottomScreenMode()),
                              PortTestHarnessTopHudMode(GetTopHudMode()));
        if (RsGlobal.quit || !FrontEndMenuManager.m_WantsToRestartGame)
            break;
        CCheat::ResetCheats();
        CPad::StopPadsShaking();
        CTimer::Stop();
        PortSuspendBeginLoad(EndDuringLoad);
        if (FrontEndMenuManager.WantsToLoad) {
            CGame::ShutDownForRestart();
            CGame::InitialiseWhenRestarting();
            FrontEndMenuManager.WantsToLoad = false;
        } else if (firstRun) {
            gGameState = FrontEndMenuManager.m_bRestartToMenu == 1 ? GS_INIT_FRONTEND : GS_INIT_PLAYING_GAME;
        } else {
            CGame::ShutDownForRestart();
            CGame::InitialiseWhenRestarting();
        }
        PortSuspendEndLoad();
        firstRun = false;
        FrontEndMenuManager.m_bRestartToMenu = false;
        FrontEndMenuManager.m_WantsToRestartGame = false;
    }

    // A close that was found inside a frame, by a wait for sounds, has not named its reason yet.
    if (!exitReason && PortSuspendExiting())
        PortRequestExit("Home");
    // Stop the updater before saving settings so any finished banner preset persists.
    PortUpdateShutdown();
    // Hold intermediate writes while reverting uncommitted Graphics submenu edits on exit.
    holdSettingsForExitDiscard = true;
    PortFrontendDiscardPendingGraphicsEdit();
    holdSettingsForExitDiscard = false;
    PortFrontendStoreGyroBias();
    // Write what the menu still held when the game was left from inside it.
    UserSettingsSave();
    // Disable gyroscope sensor and Circle Pad Pro IR session before tearing down.
    PortGyroShutdown();
    PortCppShutdown();
    // Finish any pending asynchronous player cache write before releasing memory.
    PortPlayerCacheShutdown();
    // Remove test fixture lights from the scene before world teardown.
    PortTestHarnessShutdown();
#ifdef GTASA_3DS_PED_ROOT_CHECK
    PortPedRootCheckWrite("exit");
#endif
    // Destroy world entities before shutting down audio so vehicle radio teardown stays valid.
    if (gGameState == GS_PLAYING_GAME)
        CGame::Shutdown();
    AudioEngine.Shutdown();
    RsEventHandler(rsRWTERMINATE, NULL);
    RsEventHandler(rsTERMINATE, NULL);
    PortGpuReleaseShutdown();
    PortMemorySnapshot("shutdown");
    CMemoryMgr::Shutdown();
    PortDiagEvent(exitReason ? "clean exit" : "shutdown", exitReason ? exitReason : "game");
    PortDiagScreenShutdown();
    if (PortUpdateRestartPending()) {
        const u64 titleId = 0x0004000000000000ULL | ((u64)GTASA_3DS_CIA_UNIQUE_ID << 8);
        PortUpdateFinishRestart(titleId);
    } else {
        PortTestQueueFinish(exitReason ? exitReason : "game");
    }
    return 0;
}

void ProcessPadShake() {}

bool PortPadsActive() { return false; }

bool PortPadGetState(int index, PortPadState *state)
{
    (void)index;
    (void)state;
    return false;
}

int PortPadFamily(int) { return PORT_PAD_FAMILY_NONE; }

int PortPadButtonOf(int, int) { return PORT_PAD_BUTTON_NONE; }

uint32_t Port3dsGetRawCheatPadButtons() { return rawCheatPadButtons; }

uint32_t Port3dsGetSuppressedCheatPadButtons() { return suppressedCheatPadButtons; }

int32 MenuGetNumDisplays() { return 1; }

int32 MenuGetDisplayInUse() { return 0; }

void MenuGetDisplayName(int32, char *pName, int32 Size)
{
    if (!pName || Size <= 0)
        return;
    snprintf(pName, (size_t)Size, "New 3DS");
}

void MenuSetDisplay(int32) {}

bool8 GetDiscordPresence() { return false; }

void SetDiscordPresence(bool8) {}

void DiscordPresenceMissionTitle(const char *) {}

void DiscordPresenceProcess() {}

void DiscordPresenceShutdown() {}
