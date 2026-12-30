#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <windows.h>

#include "banner_builder_3ds.h"
#include "bottom_brightness_3ds.h"
#include "bottom_ui_3ds.h"
#include "cheat_keyboard_3ds.h"
#include "control_map_3ds.h"
#include "cpp_3ds.h"
#include "data_root_3ds.h"
#include "decoded_tex_3ds.h"
#include "diag_hooks_3ds.h"
#include "diagnostics_3ds.h"
#include "frame_limit_3ds.h"
#include "free_camera_3ds.h"
#include "frontend_3ds.h"
#include "gyro_3ds.h"
#include "input_3ds.h"
#include "loc_3ds.h"
#include "memory_3ds.h"
#include "mission_retry_3ds.h"
#include "old_layout_3ds.h"
#include "paths_public_3ds.h"
#include "pixel_font_3ds.h"
#include "platform/platform.h"
#include "progress_screen_3ds.h"
#include "registry_3ds.h"
#include "render_3ds.h"
#include "settings_ini_3ds.h"
#include "settings_presets_3ds.h"
#include "stream_counters_3ds.h"
#include "test_harness_3ds.h"
#include "touch_debounce_3ds.h"
#include "ui_typography_3ds.h"
#include "updater_3ds.h"
#include "updater_core_3ds.h"
#include "vfx_settings_3ds.h"
#include "wide_aa_3ds.h"

#include "Animation/CutsceneMgr.h"
#include "Audio/AudioEngine.h"
#include "Audio/PC/GameAudioEvents.h"
#include "Audio/RadioStations.h"
#include "Control/cheat.h"
#include "Control/replay.h"
#include "Control/script.h"
#include "Core/Camera.h"
#include "Core/Debug.h"
#include "Core/FileMgr.h"
#include "Core/Game.h"
#include "Core/Main.h"
#include "Core/Pad.h"
#include "Core/Renderer.h"
#include "Core/Timer.h"
#include "Core/UserSettings.h"
#include "Core/World.h"
#include "Effects/fx.h"
#include "FrontEnd/Frontend.h"
#include "FrontEnd/Menus.h"
#include "FrontEnd/hud_colour.h"
#include "Maths/Maths.h"
#include "Maths/Rect.h"
#include "Renderer/Streaming.h"
#include "Renderer/font.h"
#include "Renderer/sprite2d.h"
#include "Text/text.h"
#include "skeleton/skeleton.h"
#include "win/osw.h"

namespace {

// Supported 3DS gameplay frame rate caps backed by two or three VBlank intervals.
const int32 kFrameLimits[] = {30, 20};
int32 gChosenFrameLimit = -1;

int8 gChosenFpsCounter = -1;
int8 gChosenStereo3D = -1;

int8 gChosenVfxBloom = -1;
int8 gChosenVfxShadows = -1;
int8 gChosenVfxRealTimeShadow = -1;
int8 gChosenVfxFragLighting = -1;
int8 gChosenWorldShadows = -1;
int8 gChosenVfxMatFxEnv = -1;
int8 gChosenVfxHeatHaze = -1;
int8 gChosenSkyCut = -1;
int8 gChosenMipFilter = -1;
int8 gChosenBottomMapRate = -1;
int8 gChosenFontOutline = -1;
int8 gChosenVfxHqTextures = -1;
int8 gChosenVfxGpuSkinning = -1;
int8 gChosenLighting = -1;
int8 gChosenWorldLimits = -1;
int8 gChosenPedDensity = -1;
int8 gChosenVehicleDensity = -1;
int8 gChosenFarStagger = -1;
int8 gBootHqTextures = -1;

int8 gChosenBottomScreenMode = -1;
int8 gChosenTopHudMode = -1;
int8 gChosenTop2DMode = -1;
int32 gChosenBottomBrightness = -1;
int8 gChosenBannerPreset = -1;
int8 gChosenUpdateChannel = -1;

int32 gChosenCirclePadSensitivity = -1;
int32 gChosenCStickSensitivity = -1;
int32 gChosenCStickDeadzone = -1;
int8 gChosenStickCurve = -1;
int8 gChosenVehicleCamera = -1;
int8 gChosenFootCamera = -1;
int8 gChosenSwapCStickDpad = -1;
int8 gChosenCirclePadPro = -1;
int8 gChosenTouchDebounce = -1;
int8 gChosenGyroAimMode = -1;
int32 gChosenGyroSensitivity = -1;
int8 gChosenGyroLockBreak = -1;

Port3dsControlMap gControlMap;
bool gControlMapLoaded = false;
bool gControlMapStored = false;
Port3dsAxisCycle gAxisCycle;

// Rows of the button page after the functions of a set; only the last one acts.
enum PortButtonRow
{
    BUTTON_ROW_MOVE_X = PORT3DS_FUNCTIONS,
    BUTTON_ROW_MOVE_Y,
    BUTTON_ROW_CAMERA_X,
    BUTTON_ROW_CAMERA_Y,
    BUTTON_ROW_PAUSE,
    BUTTON_ROW_DIAG_PAGE,
    BUTTON_ROW_DIAG_LOG,
    BUTTON_ROW_RESTORE,
    BUTTON_ROW_KINDS,
};

// What the last action on the button page did, until the next one.
enum PortButtonNews
{
    BUTTON_NEWS_NONE,
    BUTTON_NEWS_ASSIGNED,
    BUTTON_NEWS_SAME,
    BUTTON_NEWS_START,
    BUTTON_NEWS_TOO_MANY,
    BUTTON_NEWS_RESERVED,
    BUTTON_NEWS_RESTORED,
    BUTTON_NEWS_DEFAULT,
    BUTTON_NEWS_DEFAULT_SAME,
};

const int kButtonMapVisible = 11;
const float kButtonMapTabs = 75.0f;
const float kButtonMapTop = 102.0f;
const float kButtonMapPitch = 28.0f;
const float kButtonMapScrollX = 610.0f;
int gButtonMapSet = PORT3DS_SET_ON_FOOT;
int gButtonMapFirstRow = 0;
PortButtonNews gButtonNews = BUTTON_NEWS_NONE;
Port3dsAssignResult gButtonAssigned = {-1, 0};
// Refused combination, named until the next press.
unsigned gButtonRefused = 0;
unsigned gHeldButtons = 0;
Port3dsCaptureState gButtonCapture;
// Ignore menu input until the captured button is released.
bool gButtonCaptureSettling = false;
Port3dsSelectTap gSelectTap = {0, false};
// A tap of Select that the button page has not used yet.
bool gSelectTapped = false;

// Horizontal start of sliders that also print a right-aligned numeric readout.
const float kLabeledSliderX = 384.0f;

// Large frontend sheets exceed stock TXD size macros in the 3DS texture pool.
const size_t kFrontend2PoolBytes = 1024 * 1024;
const size_t kFrontend3PoolBytes = 256 * 1024;
const size_t kFrontend1ProbeBytes = 64 * 1024;
const size_t kFrontend2ProbeBytes = 128 * 1024;

struct PortTextOverride {
    const char *key;
    const char *label;
};

struct PortScreenOverride {
    int8 screen;
    sMenuScreen page;
};

// Full 3DS menu screen definitions applied onto aScreensPC before startup reads the table.
static const PortScreenOverride kScreenOverrides[] = {
    {SCR_AUDIO,
     {"FEH_AUD",
      SCR_OPTIONS,
      1,
      {
          {MENUOPT_SLIDER_MUSICVOLUME, "FEA_MUS", TI_OPTION, SCR_AUDIO, 57, 84, MENU_ALIGN_LEFT},
          {MENUOPT_SLIDER_SFXVOLUME, "FEA_SFX", TI_OPTION, SCR_AUDIO, 57, 112, MENU_ALIGN_LEFT},
          {MENUOPT_ONOFF_BASS, "FEA_BAS", TI_OPTION, SCR_AUDIO, 57, 140, MENU_ALIGN_LEFT},
          {MENUOPT_AUTO_RETUNE, "FEA_ART", TI_OPTION, SCR_AUDIO, 57, 168, MENU_ALIGN_LEFT},
          {MENUOPT_JUMP, "FEA_TIT", TI_ENTER, SCR_AUDIO_MP3, 57, 196, MENU_ALIGN_LEFT},
          {MENUOPT_CHANNEL, "FEA_RSS", TI_OPTION, SCR_AUDIO, 57, 224, MENU_ALIGN_LEFT},
          {MENUOPT_JUMP, "FET_DEF", TI_ENTER, SCR_DEFAULT_AUDIO, 320, 344, MENU_ALIGN_CENTRE},
          {MENUOPT_BACK, "FEDS_TB", TI_ENTER, SCR_MAIN, 320, 378, MENU_ALIGN_CENTRE},
      }}},
    {SCR_AUDIO_MP3,
     {"FEA_TIT",
      SCR_AUDIO,
      4,
      {
          {MENU_SUBTITLE, "FEA_SUB", TI_STRING, 0, 0, 0, 0},
          {MENUOPT_PLAY_MODE, "FEA_MPM", TI_OPTION, SCR_AUDIO_MP3, 57, 190, MENU_ALIGN_LEFT},
          {MENUOPT_ONOFF_MP3_MEDIA_SCAN, "FEA_AMS", TI_OPTION, SCR_AUDIO_MP3, 57, 226, MENU_ALIGN_LEFT},
          {MENUOPT_SCAN, "FEA_SCN", TI_ENTER, SCR_AUDIO_MP3, 57, 262, MENU_ALIGN_LEFT},
          {MENUOPT_BACK, "FEDS_TB", TI_ENTER, SCR_AUDIO, 320, 356, MENU_ALIGN_CENTRE},
      }}},
    {SCR_DISPLAY,
     {"3DS_DSH",
      SCR_OPTIONS,
      2,
      {
          {MENUOPT_SLIDER_BRIGHTNESS, "FED_BRI", TI_OPTION, SCR_DISPLAY, 57, 82, MENU_ALIGN_LEFT},
          {MENUOPT_3DS_BOTTOM_BRIGHTNESS, "3DS_BBR", TI_OPTION, SCR_DISPLAY, 57, 110, MENU_ALIGN_LEFT},
          {MENUOPT_3DS_BOTTOM_SCREEN, "3DS_BOT", TI_OPTION, SCR_DISPLAY, 57, 138, MENU_ALIGN_LEFT},
          {MENUOPT_3DS_TOP_HUD, "3DS_THU", TI_OPTION, SCR_DISPLAY, 57, 166, MENU_ALIGN_LEFT},
          {MENUOPT_RADAR_MODE, "FED_RDR", TI_OPTION, SCR_DISPLAY, 57, 194, MENU_ALIGN_LEFT},
          {MENUOPT_HUD_MODE, "FED_HUD", TI_OPTION, SCR_DISPLAY, 57, 222, MENU_ALIGN_LEFT},
          {MENUOPT_ONOFF_SUBTITLES, "FED_SUB", TI_OPTION, SCR_DISPLAY, 57, 250, MENU_ALIGN_LEFT},
          {MENUOPT_ONOFF_LEGEND, "MAP_LEG", TI_OPTION, SCR_DISPLAY, 57, 278, MENU_ALIGN_LEFT},
          {MENUOPT_ONOFF_GALLERY, "FED_GLS", TI_OPTION, SCR_DISPLAY, 57, 306, MENU_ALIGN_LEFT},
          {MENUOPT_JUMP, "FET_DEF", TI_ENTER, SCR_DEFAULT_DISPLAY, 320, 348, MENU_ALIGN_CENTRE},
          {MENUOPT_BACK, "FEDS_TB", TI_ENTER, SCR_OPTIONS, 320, 382, MENU_ALIGN_CENTRE},
      }}},
    {SCR_DEFAULT_DISPLAY,
     {"3DS_DSH",
      SCR_DISPLAY,
      9,
      {
          {MENU_SUBTITLE, "FED_RDP", TI_STRING, 0, 0, 0, 0},
          {MENUOPT_JUMP, "FEM_NO", TI_ENTER, SCR_DISPLAY, 320, 235, MENU_ALIGN_CENTRE},
          {MENUOPT_DEFAULT, "FEM_YES", TI_ENTER, SCR_DISPLAY, 320, 275, MENU_ALIGN_CENTRE},
      }}},
    {SCR_DISPLAY_ADVANCED,
     {"3DS_GFX",
      SCR_OPTIONS,
      3,
      {
          {MENUOPT_3DS_GFX_PRESET, "3DS_GPR", TI_OPTION, SCR_DISPLAY_ADVANCED, 57, 82, MENU_ALIGN_LEFT},
          {MENUOPT_JUMP, "3DS_PRF", TI_ENTER, SCR_3DS_PERF, 57, 109, MENU_ALIGN_LEFT},
          {MENUOPT_JUMP, "3DS_VFX", TI_ENTER, SCR_3DS_EFFECTS, 57, 136, MENU_ALIGN_LEFT},
          {MENUOPT_3DS_GAME_PRESET, "3DS_WPR", TI_OPTION, SCR_DISPLAY_ADVANCED, 57, 163, MENU_ALIGN_LEFT},
          {MENUOPT_JUMP, "3DS_WLD", TI_ENTER, SCR_3DS_WORLD, 57, 190, MENU_ALIGN_LEFT},
          {MENUOPT_ONOFF_FRAME, "FEM_FRM", TI_OPTION, SCR_DISPLAY_ADVANCED, 57, 217, MENU_ALIGN_LEFT},
          {MENUOPT_SLIDER_LOD, "FEM_LOD", TI_OPTION, SCR_DISPLAY_ADVANCED, 57, 244, MENU_ALIGN_LEFT},
          {MENUOPT_ONOFF_FPS_COUNTER, "3DS_FPS", TI_OPTION, SCR_DISPLAY_ADVANCED, 57, 271, MENU_ALIGN_LEFT},
          {MENUOPT_JUMP, "3DS_RMD", TI_ENTER, SCR_DEFAULT_GRAPHICS, 320, 314, MENU_ALIGN_CENTRE},
          {MENUOPT_3DS_GFX_CANCEL, "3DS_CNL", TI_ENTER, SCR_OPTIONS, 320, 348, MENU_ALIGN_CENTRE},
          {MENUOPT_BACK, "FEDS_TB", TI_ENTER, SCR_OPTIONS, 320, 382, MENU_ALIGN_CENTRE},
      }}},
    {SCR_OPTIONS,
     {"FET_OPT",
      SCR_MAIN,
      5,
      {
          {MENUOPT_JUMP, "FEO_CON", TI_ENTER, SCR_CONTROLLER_CONFIG_PC, 235, 140, MENU_ALIGN_CENTRE},
          {MENUOPT_JUMP, "FEO_AUD", TI_ENTER, SCR_AUDIO, 0, 0, MENU_ALIGN_CENTRE},
          {MENUOPT_JUMP, "3DS_DSH", TI_ENTER, SCR_DISPLAY, 0, 0, MENU_ALIGN_CENTRE},
          {MENUOPT_JUMP, "3DS_GFX", TI_ENTER, SCR_DISPLAY_ADVANCED, 0, 0, MENU_ALIGN_CENTRE},
          {MENUOPT_JUMP, "FEH_LAN", TI_ENTER, SCR_LANGUAGE, 0, 0, MENU_ALIGN_CENTRE},
          {MENUOPT_UPDATE_OPEN, "3DS_UPD", TI_ENTER, SCR_UPDATE, 0, 0, MENU_ALIGN_CENTRE},
          {MENUOPT_BACK, "FEDS_TB", TI_ENTER, 0, 320, 382, MENU_ALIGN_CENTRE},
      }}},
    {SCR_CONTROLLER_CONFIG_PC,
     {"FET_CTL",
      SCR_OPTIONS,
      0,
      {
          {MENUOPT_3DS_BUTTON_MAP, "3DS_BTM", TI_ENTER, SCR_3DS_BUTTON_MAP, 320, 104, MENU_ALIGN_CENTRE},
          {MENUOPT_JUMP, "3DS_STM", TI_ENTER, SCR_3DS_STICK_MAP, 320, 136, MENU_ALIGN_CENTRE},
          {MENUOPT_JUMP, "FEJ_TIT", TI_ENTER, SCR_CONTROLLER_JOYPADSETTINGS, 320, 168, MENU_ALIGN_CENTRE},
          {MENUOPT_3DS_SWAP_CSTICK_DPAD, "3DS_SCD", TI_OPTION, SCR_CONTROLLER_CONFIG_PC, 57, 202, MENU_ALIGN_LEFT},
          {MENUOPT_3DS_CIRCLE_PAD_PRO, "3DS_CPP", TI_OPTION, SCR_CONTROLLER_CONFIG_PC, 57, 234, MENU_ALIGN_LEFT},
          {MENUOPT_3DS_TOUCH_DEBOUNCE, "3DS_TDB", TI_OPTION, SCR_CONTROLLER_CONFIG_PC, 57, 266, MENU_ALIGN_LEFT},
          {MENUOPT_JUMP, "FET_DEF", TI_ENTER, SCR_DEFAULT_CONTROLS, 320, 312, MENU_ALIGN_CENTRE},
          {MENUOPT_BACK, "FEDS_TB", TI_ENTER, 0, 320, 354, MENU_ALIGN_CENTRE},
      }}},
    {SCR_DEFAULT_CONTROLS,
     {"FET_CTL",
      SCR_CONTROLLER_CONFIG_PC,
      6,
      {
          {MENU_SUBTITLE, "FED_RDP", TI_STRING, 0, 0, 0, 0},
          {MENUOPT_JUMP, "FEM_NO", TI_ENTER, SCR_CONTROLLER_CONFIG_PC, 320, 225, MENU_ALIGN_CENTRE},
          {MENUOPT_DEFAULT, "3DS_DAL", TI_ENTER, SCR_CONTROLLER_CONFIG_PC, 320, 260, MENU_ALIGN_CENTRE},
          {MENUOPT_3DS_BUTTON_DEFAULTS, "3DS_DBT", TI_ENTER, SCR_CONTROLLER_CONFIG_PC, 320, 295, MENU_ALIGN_CENTRE},
      }}},
    {SCR_DEFAULT_GRAPHICS,
     {"3DS_GFX",
      SCR_DISPLAY_ADVANCED,
      8,
      {
          {MENU_SUBTITLE, "FED_RDP", TI_STRING, 0, 0, 0, 0},
          {MENUOPT_JUMP, "FEM_NO", TI_ENTER, SCR_DISPLAY_ADVANCED, 320, 235, MENU_ALIGN_CENTRE},
          {MENUOPT_DEFAULT, "FEM_YES", TI_ENTER, SCR_DISPLAY_ADVANCED, 320, 275, MENU_ALIGN_CENTRE},
      }}},
    {SCR_UPDATE,
     {"3DS_UPT",
      SCR_OPTIONS,
      5,
      {
          {MENUOPT_NONE, "", TI_ENTER, 0, 0, 0, 0},
      }}},
    {SCR_3DS_EFFECTS,
     {"3DS_VFX",
      SCR_DISPLAY_ADVANCED,
      2,
      {
          {MENUOPT_3DS_LIGHTING, "3DS_LGT", TI_OPTION, SCR_3DS_EFFECTS, 57, 82, MENU_ALIGN_LEFT},
          {MENUOPT_ONOFF_SHADOWS, "3DS_SHD", TI_OPTION, SCR_3DS_EFFECTS, 57, 110, MENU_ALIGN_LEFT},
          {MENUOPT_ONOFF_RT_SHADOW, "3DS_RTS", TI_OPTION, SCR_3DS_EFFECTS, 57, 138, MENU_ALIGN_LEFT},
          {MENUOPT_3DS_WORLD_SHADOWS, "3DS_WSH", TI_OPTION, SCR_3DS_EFFECTS, 57, 166, MENU_ALIGN_LEFT},
          {MENUOPT_ONOFF_BLOOM, "3DS_BLM", TI_OPTION, SCR_3DS_EFFECTS, 57, 194, MENU_ALIGN_LEFT},
          {MENUOPT_ONOFF_FRAG_LIGHT, "3DS_FGL", TI_OPTION, SCR_3DS_EFFECTS, 57, 222, MENU_ALIGN_LEFT},
          {MENUOPT_ONOFF_MATFX_ENV, "3DS_MFX", TI_OPTION, SCR_3DS_EFFECTS, 57, 250, MENU_ALIGN_LEFT},
          {MENUOPT_ONOFF_HEAT_HAZE, "3DS_HTH", TI_OPTION, SCR_3DS_EFFECTS, 57, 278, MENU_ALIGN_LEFT},
          {MENUOPT_3DS_SKY_CUT, "3DS_SKY", TI_OPTION, SCR_3DS_EFFECTS, 57, 306, MENU_ALIGN_LEFT},
          {MENUOPT_BACK, "FEDS_TB", TI_ENTER, SCR_DISPLAY_ADVANCED, 320, 374, MENU_ALIGN_CENTRE},
      }}},
    {SCR_3DS_WORLD,
     {"3DS_WLD",
      SCR_DISPLAY_ADVANCED,
      4,
      {
          {MENUOPT_3DS_WORLD_LIMITS, "3DS_WLM", TI_OPTION, SCR_3DS_WORLD, 57, 96, MENU_ALIGN_LEFT},
          {MENUOPT_SLIDER_PED_DENSITY, "3DS_PDD", TI_OPTION, SCR_3DS_WORLD, 57, 130, MENU_ALIGN_LEFT},
          {MENUOPT_SLIDER_VEH_DENSITY, "3DS_VHD", TI_OPTION, SCR_3DS_WORLD, 57, 164, MENU_ALIGN_LEFT},
          {MENUOPT_ONOFF_FAR_STAGGER, "3DS_FST", TI_OPTION, SCR_3DS_WORLD, 57, 198, MENU_ALIGN_LEFT},
          {MENUOPT_3DS_GAME_RESET_PC, "3DS_WPC", TI_ENTER, SCR_3DS_WORLD, 320, 260, MENU_ALIGN_CENTRE},
          {MENUOPT_3DS_GAME_RESET_PS2, "3DS_WP2", TI_ENTER, SCR_3DS_WORLD, 320, 296, MENU_ALIGN_CENTRE},
          {MENUOPT_BACK, "FEDS_TB", TI_ENTER, SCR_DISPLAY_ADVANCED, 320, 374, MENU_ALIGN_CENTRE},
      }}},
    {SCR_3DS_PERF,
     {"3DS_PRF",
      SCR_DISPLAY_ADVANCED,
      1,
      {
          {MENUOPT_ONOFF_STEREO_3D, "3DS_S3D", TI_OPTION, SCR_3DS_PERF, 57, 86, MENU_ALIGN_LEFT},
          {MENUOPT_3DS_TOP_2D, "3DS_T2D", TI_OPTION, SCR_3DS_PERF, 57, 116, MENU_ALIGN_LEFT},
          {MENUOPT_FX_QUALITY, "FED_FXQ", TI_OPTION, SCR_3DS_PERF, 57, 146, MENU_ALIGN_LEFT},
          {MENUOPT_3DS_MIP_FILTER, "3DS_MIP", TI_OPTION, SCR_3DS_PERF, 57, 176, MENU_ALIGN_LEFT},
          {MENUOPT_3DS_BOTTOM_RATE, "3DS_BMR", TI_OPTION, SCR_3DS_PERF, 57, 206, MENU_ALIGN_LEFT},
          {MENUOPT_3DS_FONT_OUTLINE, "3DS_FNT", TI_OPTION, SCR_3DS_PERF, 57, 236, MENU_ALIGN_LEFT},
          {MENUOPT_ONOFF_HQ_TEXTURES, "3DS_HQT", TI_OPTION, SCR_3DS_PERF, 57, 266, MENU_ALIGN_LEFT},
          {MENUOPT_ONOFF_GPU_SKIN, "3DS_GSK", TI_OPTION, SCR_3DS_PERF, 57, 296, MENU_ALIGN_LEFT},
          {MENUOPT_BACK, "FEDS_TB", TI_ENTER, SCR_DISPLAY_ADVANCED, 320, 374, MENU_ALIGN_CENTRE},
      }}},
    {SCR_CONTROLLER_JOYPADSETTINGS,
     {"FEJ_TIT",
      SCR_CONTROLLER_CONFIG_PC,
      2,
      {
          {MENUOPT_SLIDER_CPAD_SENS, "3DS_CPS", TI_OPTION, SCR_CONTROLLER_JOYPADSETTINGS, 57, 96, MENU_ALIGN_LEFT},
          {MENUOPT_SLIDER_CSTICK_SENS, "3DS_CSS", TI_OPTION, SCR_CONTROLLER_JOYPADSETTINGS, 57, 123, MENU_ALIGN_LEFT},
          {MENUOPT_SLIDER_CSTICK_DEADZONE, "3DS_CSD", TI_OPTION, SCR_CONTROLLER_JOYPADSETTINGS, 57, 150, MENU_ALIGN_LEFT},
          {MENUOPT_STICK_CURVE, "3DS_SCV", TI_OPTION, SCR_CONTROLLER_JOYPADSETTINGS, 57, 177, MENU_ALIGN_LEFT},
          {MENUOPT_3DS_VEHICLE_CAMERA, "3DS_VCM", TI_OPTION, SCR_CONTROLLER_JOYPADSETTINGS, 57, 204, MENU_ALIGN_LEFT},
          {MENUOPT_3DS_FOOT_CAMERA, "3DS_FCM", TI_OPTION, SCR_CONTROLLER_JOYPADSETTINGS, 57, 231, MENU_ALIGN_LEFT},
          {MENUOPT_GYRO_AIM, "3DS_GYR", TI_OPTION, SCR_CONTROLLER_JOYPADSETTINGS, 57, 258, MENU_ALIGN_LEFT},
          {MENUOPT_SLIDER_GYRO_SENS, "3DS_GYS", TI_OPTION, SCR_CONTROLLER_JOYPADSETTINGS, 57, 285, MENU_ALIGN_LEFT},
          {MENUOPT_GYRO_LOCK_BREAK, "3DS_GYL", TI_OPTION, SCR_CONTROLLER_JOYPADSETTINGS, 57, 312, MENU_ALIGN_LEFT},
          {MENUOPT_GYRO_CALIBRATE, "3DS_GYC", TI_ENTER, SCR_3DS_GYRO, 57, 339, MENU_ALIGN_LEFT},
          {MENUOPT_BACK, "FEDS_TB", TI_ENTER, SCR_CONTROLLER_CONFIG_PC, 320, 382, MENU_ALIGN_CENTRE},
      }}},
    {SCR_3DS_STICK_MAP,
     {"3DS_STM",
      SCR_CONTROLLER_CONFIG_PC,
      1,
      {
          {MENUOPT_3DS_STICK_PRESET, "3DS_SPR", TI_OPTION, SCR_3DS_STICK_MAP, 57, 82, MENU_ALIGN_LEFT},
          {MENUOPT_3DS_AXIS_MOVE_X, "3DS_AMX", TI_OPTION, SCR_3DS_STICK_MAP, 57, 110, MENU_ALIGN_LEFT},
          {MENUOPT_3DS_AXIS_MOVE_Y, "3DS_AMY", TI_OPTION, SCR_3DS_STICK_MAP, 57, 138, MENU_ALIGN_LEFT},
          {MENUOPT_3DS_AXIS_CAMERA_X, "3DS_ACX", TI_OPTION, SCR_3DS_STICK_MAP, 57, 166, MENU_ALIGN_LEFT},
          {MENUOPT_3DS_AXIS_CAMERA_Y, "3DS_ACY", TI_OPTION, SCR_3DS_STICK_MAP, 57, 194, MENU_ALIGN_LEFT},
          {MENUOPT_3DS_INVERT_MOVE_X, "3DS_IMX", TI_OPTION, SCR_3DS_STICK_MAP, 57, 222, MENU_ALIGN_LEFT},
          {MENUOPT_3DS_INVERT_MOVE_Y, "3DS_IMY", TI_OPTION, SCR_3DS_STICK_MAP, 57, 250, MENU_ALIGN_LEFT},
          {MENUOPT_3DS_INVERT_CAMERA_X, "3DS_ICX", TI_OPTION, SCR_3DS_STICK_MAP, 57, 278, MENU_ALIGN_LEFT},
          {MENUOPT_3DS_INVERT_CAMERA_Y, "3DS_ICY", TI_OPTION, SCR_3DS_STICK_MAP, 57, 306, MENU_ALIGN_LEFT},
          {MENUOPT_3DS_STICK_DEFAULTS, "FET_DEF", TI_ENTER, SCR_3DS_STICK_MAP, 320, 348, MENU_ALIGN_CENTRE},
          {MENUOPT_BACK, "FEDS_TB", TI_ENTER, SCR_CONTROLLER_CONFIG_PC, 320, 382, MENU_ALIGN_CENTRE},
      }}},
    {SCR_3DS_BUTTON_MAP,
     {"3DS_BTM",
      SCR_CONTROLLER_CONFIG_PC,
      0,
      {
          {MENUOPT_NONE, "", TI_ENTER, 0, 0, 0, 0},
      }}},
    {SCR_3DS_GYRO,
     {"3DS_GYC",
      SCR_CONTROLLER_JOYPADSETTINGS,
      9,
      {
          {MENUOPT_NONE, "", TI_ENTER, 0, 0, 0, 0},
      }}},
    {SCR_3DS_CHEATS,
     {"3DS_CHT",
      SCR_PAUSEMENU,
      6,
      {
          {MENUOPT_NONE, "", TI_ENTER, 0, 0, 0, 0},
      }}},
    {SCR_3DS_BANNER,
     {"3DS_BNR",
      SCR_OPTIONS,
      6,
      {
          {MENUOPT_3DS_BANNER_PRESET, "3DS_BPR", TI_OPTION, SCR_3DS_BANNER, 57, 140, MENU_ALIGN_LEFT},
          {MENUOPT_3DS_BANNER_APPLY, "3DS_BAP", TI_ENTER, SCR_3DS_BANNER, 320, 180, MENU_ALIGN_CENTRE},
          {MENUOPT_BACK, "FEDS_TB", TI_ENTER, SCR_OPTIONS, 320, 382, MENU_ALIGN_CENTRE},
      }}},
    {SCR_3DS_EDITION,
     {"3DS_EDT",
      SCR_OPTIONS,
      6,
      {
          {MENUOPT_3DS_EDITION_REMEMBER, "3DS_ERM", TI_OPTION, SCR_3DS_EDITION, 57, 140, MENU_ALIGN_LEFT},
          {MENUOPT_3DS_EDITION_SWITCH, "3DS_ESW", TI_ENTER, SCR_3DS_EDITION, 320, 184, MENU_ALIGN_CENTRE},
          {MENUOPT_BACK, "FEDS_TB", TI_ENTER, SCR_OPTIONS, 320, 382, MENU_ALIGN_CENTRE},
      }}},
};

bool gScreensInitialized = false;
bool gSuppressNextSelectAudio = false;
PortCheatKbLayout gCheatKbLayout;
PortCheatKbState gCheatKbState;
bool gCheatKbInitialized = false;
uint32_t gCheatKbLocRevision = 0;

void EnsureCheatKbInitialized()
{
    const uint32_t rev = PortLocRevision();
    if (!gCheatKbInitialized)
    {
        PortCheatKbBuildLayout(&gCheatKbLayout);
        PortCheatKbInit(&gCheatKbState);
        gCheatKbInitialized = true;
        gCheatKbLocRevision = rev;
    }
    else if (gCheatKbLocRevision != rev)
    {
        PortCheatKbBuildLayout(&gCheatKbLayout);
        gCheatKbLocRevision = rev;
    }
}

void DrawTopSolidRect(float x0, float y0, float x1, float y1, const CRGBA &color)
{
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void *)NULL);
    if (color.alpha < 255)
    {
        RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)TRUE);
        RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDSRCALPHA);
        RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDINVSRCALPHA);
    }
    else
    {
        RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)FALSE);
    }
    CSprite2d::DrawRect(CRect(x0, y0, x1, y1), color);
}

void DrawTopBorderedBox(float x0, float y0, float x1, float y1, const CRGBA &fill, const CRGBA &border,
                        const CRGBA *leftAccent)
{
    DrawTopSolidRect(x0, y0, x1, y1, fill);
    DrawTopSolidRect(x0, y0, x1, y0 + 1.5f, border);
    DrawTopSolidRect(x0, y1 - 1.5f, x1, y1, border);
    DrawTopSolidRect(x0, y0, x0 + 1.5f, y1, border);
    DrawTopSolidRect(x1 - 1.5f, y0, x1, y1, border);
    if (leftAccent)
        DrawTopSolidRect(x0, y0, x0 + 4.0f, y1, *leftAccent);
}

void PlayCheatKbEventAudio(PortCheatKbEvent event)
{
    switch (event)
    {
    case PORT_CHEAT_KB_EVENT_TYPED:
        AudioEngine.ReportFrontendAudioEvent(AUDIO_EVENT_FRONTEND_HIGHLIGHT, 0.0f, 1.0f);
        break;
    case PORT_CHEAT_KB_EVENT_DELETED:
    case PORT_CHEAT_KB_EVENT_CLEARED:
        AudioEngine.ReportFrontendAudioEvent(AUDIO_EVENT_FRONTEND_BACK, 0.0f, 1.0f);
        break;
    case PORT_CHEAT_KB_EVENT_NOOP:
        AudioEngine.ReportFrontendAudioEvent(AUDIO_EVENT_FRONTEND_ERROR, 0.0f, 1.0f);
        break;
    default:
        break;
    }
}

bool8 ReadVfxSetting(int8 *cached, const char *key, void (*sync)(bool), bool8 defaultOn = false)
{
    if (*cached < 0)
    {
        int32 value = 0;
        *cached = defaultOn ? 1 : 0;
        if (ReadRegistryNumber(key, &value))
            *cached = value != 0 ? 1 : 0;
        sync(*cached != 0);
    }
    return *cached != 0;
}

void WriteVfxSetting(int8 *cached, const char *key, bool8 on, void (*sync)(bool))
{
    *cached = on ? 1 : 0;
    WriteRegistryString(key, on ? "1" : "0");
    sync(on != 0);
}

void SyncLiveGameplayFromCache(bool latchBoot)
{
    PortGameplaySettings gameplay;
    gameplay.worldLimits = GetWorldLimits();
    gameplay.pedDensity = GetPedDensity();
    gameplay.vehicleDensity = GetVehicleDensity();
    gameplay.farStagger = GetFarStagger() != 0;
    PortSettingsSetLiveGameplay(gameplay, latchBoot);
}

void ApplyProfileToRuntimeAndCaches(CMenuManager *menu, const PortSettingsProfile &profile, bool latchBoot)
{
    PortSettingsProfile clean = profile;
    PortSettingsSanitizeGraphics(&clean.graphics);
    PortSettingsSanitizeGameplay(&clean.gameplay);

    gChosenLighting = (int8)clean.graphics.lighting;
    gChosenVfxShadows = clean.graphics.shadows ? 1 : 0;
    gChosenVfxRealTimeShadow = clean.graphics.realTimeShadow ? 1 : 0;
    gChosenWorldShadows = (int8)clean.graphics.worldShadows;
    gChosenVfxBloom = clean.graphics.bloom ? 1 : 0;
    gChosenVfxFragLighting = clean.graphics.fragLighting ? 1 : 0;
    gChosenVfxMatFxEnv = clean.graphics.matFxEnv ? 1 : 0;
    gChosenVfxHeatHaze = clean.graphics.heatHaze ? 1 : 0;
    gChosenSkyCut = (int8)clean.graphics.skyCut;
    gChosenMipFilter = (int8)clean.graphics.mipFilter;
    gChosenBottomMapRate = (int8)clean.graphics.bottomMapRate;
    gChosenFontOutline = (int8)clean.graphics.fontEdgeWays;

    gChosenWorldLimits = (int8)clean.gameplay.worldLimits;
    gChosenPedDensity = (int8)clean.gameplay.pedDensity;
    gChosenVehicleDensity = (int8)clean.gameplay.vehicleDensity;
    gChosenFarStagger = clean.gameplay.farStagger ? 1 : 0;

    if (menu)
    {
        menu->m_PrefsLOD = clean.graphics.drawDistance;
        CRenderer::SetLodDistanceScale(menu->m_PrefsLOD);
    }
    g_fx.SetFxQuality((FxQuality_e)clean.graphics.fxQuality);

    PortSettingsSyncVfxAndGameplay(clean, latchBoot);
    PortRenderSetMipFilter(clean.graphics.mipFilter == PORT_MIP_FILTER_BILINEAR);
    PortBottomUiSetMovingMapRateHz(clean.graphics.bottomMapRate);
    CFont::PortSetEdgeWays(clean.graphics.fontEdgeWays);
}

// Exit pixel-font tiers when baked letters cannot fit, then re-measure for uniform scaling.
void FitSingleLineFooterScale(char *text, float maxWidth, float *sx, float *sy)
{
    float used = CFont::GetStringWidth(text, true, false);
    if (used <= maxWidth || CFont::PortFitPixelLetters(text, maxWidth))
        return;
    if (PortPixelFontReady())
    {
        const float exitSy = (PORT_PIXEL_FONT_TIER_MIN_HEIGHT[0] - 0.1f) / PORT_PIXEL_FONT_SCALE_HEIGHT;
        if (*sy > exitSy)
        {
            const float shrink = exitSy / *sy;
            *sx *= shrink;
            *sy = exitSy;
            CFont::SetScaleLang(*sx, *sy);
            used = CFont::GetStringWidth(text, true, false);
        }
    }
    if (used > maxWidth)
    {
        PortUiFitScaleUniform(maxWidth, used, sx, sy);
        CFont::SetScaleLang(*sx, *sy);
    }
}

// Keep right-aligned footer hints on one line without colliding with the back label.
void PrintHelperFooter(char *text, float baseSx, float baseSy, float maxWidth, float x, float bottomY)
{
    if (!text)
        return;
    float sx = baseSx;
    float sy = baseSy;
    CFont::SetScaleLang(sx, sy);
    FitSingleLineFooterScale(text, maxWidth, &sx, &sy);
    CFont::PrintStringFromBottom(x, bottomY, text);
}

bool EvictFrontendModel(void *)
{
    return CStreaming::RemoveLeastUsedModel(STRFLAG_LOADSCENE);
}

bool ReleaseFrontendDeferred(void *)
{
    return PortRenderReleaseDeferred();
}

// Reserve texture-pool and contiguous linear headroom before loading loose frontend TXDs.
// - a dictionary that the cache lacks is decoded and takes four times the space
void ReserveFrontendTextureSpace(const char *path, size_t bytes, size_t maxTextureBytes)
{
    bool cached = PortTexCacheHoldsFile(path);
    size_t demand = PortDecodedTexPoolDemand((uint32_t)bytes, cached);
    size_t needed = demand + GTASA_3DS_TEXTURE_POOL_RESERVE;
    bool evicted = false;
    while (PortMemoryTexturePoolFree() < needed)
    {
        if (!CStreaming::RemoveLeastUsedModel(STRFLAG_LOADSCENE))
            break;
        evicted = true;
    }
    if (evicted)
        PortRenderReleaseDeferred();

    size_t probeBytes = cached ? maxTextureBytes : maxTextureBytes * 4;
    PortMemoryRecoverLinearSpace(needed, probeBytes, EvictFrontendModel, ReleaseFrontendDeferred, NULL);
}

enum UpdateUiAction {
    UPD_ACT_CHECK,
    UPD_ACT_INSTALL,
    UPD_ACT_TRACK,
    UPD_ACT_CANCEL,
    UPD_ACT_RESTART,
    UPD_ACT_BACK
};

UpdateUiAction gUpdateSelectedAction = UPD_ACT_CHECK;

int ResolveUpdateSelectedOption(const UpdateUiAction actions[4], int actionCount)
{
    for (int i = 0; i < actionCount; i++)
    {
        if (actions[i] == gUpdateSelectedAction)
            return i;
    }
    return 0;
}

#ifndef GTASA_3DS_SEPARATE_ROOT
const char *PortUpdateTrackActionLabel(PortUpdateChannel channel)
{
    return channel == PORT_UPDATE_CHANNEL_UNSTABLE ? PortLocGet("upd.act.track_unstable")
                                                   : PortLocGet("upd.act.track_stable");
}
#endif

int PortUpdateActions(const PortUpdateStatus &status, UpdateUiAction actions[4], const char *labels[4])
{
#ifndef GTASA_3DS_SEPARATE_ROOT
    const char *trackLabel = PortUpdateTrackActionLabel(status.channel);
#endif
    int n = 0;
    switch (status.state)
    {
    case PORT_UPDATE_CHECKING:
#ifndef GTASA_3DS_SEPARATE_ROOT
        actions[n] = UPD_ACT_TRACK;
        labels[n] = trackLabel;
        n++;
#endif
        actions[n] = UPD_ACT_CANCEL;
        labels[n] = PortLocGet("common.cancel");
        return n + 1;
    case PORT_UPDATE_DOWNLOADING:
    case PORT_UPDATE_VERIFYING:
    case PORT_UPDATE_INSTALLING:
        actions[0] = UPD_ACT_CANCEL;
        labels[0] = PortLocGet("common.cancel");
        return 1;
    case PORT_UPDATE_AVAILABLE:
        actions[n] = UPD_ACT_INSTALL;
        labels[n] = PortLocGet(status.isDowngrade ? "upd.act.stage_switch" : "upd.act.install");
        n++;
        actions[n] = UPD_ACT_CHECK;
        labels[n] = PortLocGet("upd.act.check_again");
        n++;
#ifndef GTASA_3DS_SEPARATE_ROOT
        actions[n] = UPD_ACT_TRACK;
        labels[n] = trackLabel;
        n++;
#endif
        actions[n] = UPD_ACT_BACK;
        labels[n] = PortLocGet("common.back");
        return n + 1;
    case PORT_UPDATE_STAGED_CIA:
        if (!status.isDowngrade)
        {
            actions[n] = UPD_ACT_INSTALL;
            labels[n] = PortLocGet("common.try_again");
            n++;
        }
        actions[n] = UPD_ACT_CHECK;
        labels[n] = PortLocGet("upd.act.check_again");
        n++;
#ifndef GTASA_3DS_SEPARATE_ROOT
        actions[n] = UPD_ACT_TRACK;
        labels[n] = trackLabel;
        n++;
#endif
        actions[n] = UPD_ACT_BACK;
        labels[n] = PortLocGet("common.back");
        return n + 1;
    case PORT_UPDATE_READY_RESTART:
        actions[0] = UPD_ACT_RESTART;
        labels[0] = PortLocGet("upd.act.restart_now");
        actions[1] = UPD_ACT_BACK;
        labels[1] = PortLocGet("common.back");
        return 2;
    default:
        actions[n] = UPD_ACT_CHECK;
        labels[n] = PortLocGet("menu.opt.check_updates");
        n++;
#ifndef GTASA_3DS_SEPARATE_ROOT
        actions[n] = UPD_ACT_TRACK;
        labels[n] = trackLabel;
        n++;
#endif
        actions[n] = UPD_ACT_BACK;
        labels[n] = PortLocGet("common.back");
        return n + 1;
    }
}

struct PortGraphicsEditSnapshot {
    bool valid;
    PortSettingsProfile profile;
    int32 frameLimit;
    bool8 stereo3D;
    bool8 fpsCounter;
    bool8 hqTextures;
    bool8 gpuSkinning;
    int32 top2DMode;
    bool mipMap;
    RwInt32 antiAliasing;
    RwInt32 antiAliasingDisp;
    bool8 useWideScreen;
    RwInt32 resolutionDisp;
};

PortGraphicsEditSnapshot gGraphicsEditSnapshot = {};

bool IsGraphicsMenuTree(int8 screen)
{
    return screen == SCR_DISPLAY_ADVANCED || screen == SCR_3DS_EFFECTS || screen == SCR_3DS_WORLD ||
           screen == SCR_3DS_PERF || screen == SCR_DEFAULT_GRAPHICS;
}

void CaptureGraphicsEditSnapshot(const CMenuManager *menu)
{
    gGraphicsEditSnapshot.profile = PortFrontendCurrentSettingsProfile(menu);
    gGraphicsEditSnapshot.frameLimit = GetFrameLimit();
    gGraphicsEditSnapshot.stereo3D = GetStereo3D();
    gGraphicsEditSnapshot.fpsCounter = GetFpsCounter();
    gGraphicsEditSnapshot.hqTextures = GetVfxHqTextures();
    gGraphicsEditSnapshot.gpuSkinning = GetVfxGpuSkinning();
    gGraphicsEditSnapshot.top2DMode = GetTop2DMode();
    if (menu)
    {
        gGraphicsEditSnapshot.mipMap = menu->m_PrefsMipMap;
        gGraphicsEditSnapshot.antiAliasing = menu->m_PrefsAntiAliasing;
        gGraphicsEditSnapshot.antiAliasingDisp = menu->m_PrefsAntiAliasingDisp;
        gGraphicsEditSnapshot.useWideScreen = menu->m_PrefsUseWideScreen;
        gGraphicsEditSnapshot.resolutionDisp = menu->m_PrefsResolutionDisp;
    }
    gGraphicsEditSnapshot.valid = true;
}

void RestoreGraphicsEditSnapshot(CMenuManager *menu)
{
    if (!gGraphicsEditSnapshot.valid)
        return;
    CMenuManager *target = menu ? menu : &FrontEndMenuManager;
    ApplyProfileToRuntimeAndCaches(target, gGraphicsEditSnapshot.profile, false);
    PortSettingsWriteToIni(gGraphicsEditSnapshot.profile, &UserSettings(), NULL);
    SetFrameLimit(gGraphicsEditSnapshot.frameLimit);
    SetStereo3D(gGraphicsEditSnapshot.stereo3D);
    SetFpsCounter(gGraphicsEditSnapshot.fpsCounter);
    SetVfxHqTextures(gGraphicsEditSnapshot.hqTextures);
    SetVfxGpuSkinning(gGraphicsEditSnapshot.gpuSkinning);
    SetTop2DMode(gGraphicsEditSnapshot.top2DMode);
    target->m_PrefsMipMap = gGraphicsEditSnapshot.mipMap;
    target->m_PrefsAntiAliasing = gGraphicsEditSnapshot.antiAliasing;
    target->m_PrefsAntiAliasingDisp = gGraphicsEditSnapshot.antiAliasingDisp;
    target->m_PrefsUseWideScreen = gGraphicsEditSnapshot.useWideScreen;
    target->m_PrefsResolutionDisp = gGraphicsEditSnapshot.resolutionDisp;
    UserSettingsMarkChanged();
    target->SaveSettings();
    gGraphicsEditSnapshot.valid = false;
}

void PrintAsciiLine(float x, float y, const char *ascii)
{
    char gxt[256];
    AsciiToGxtChar(ascii, gxt);
    CFont::PrintString(x, y, gxt);
}

}  // namespace

void SetFrameLimit(int32 limit)
{
    gChosenFrameLimit = Port3dsSanitizeFrameLimit(limit);
    FrontEndMenuManager.m_PrefsFrameLimiter = gChosenFrameLimit == kFrameLimits[0];
    RsGlobal.maxFPS = gChosenFrameLimit;
    PortRenderSetFrameLimit(gChosenFrameLimit);
    char value[16];
    sprintf(value, "%d", (int)gChosenFrameLimit);
    WriteRegistryString("FrameLimit", value);
}

int32 GetFrameLimit()
{
    if (gChosenFrameLimit < 0)
    {
        int32 value = kFrameLimits[0];
        if (!ReadRegistryNumber("FrameLimit", &value))
            value = kFrameLimits[0];
        gChosenFrameLimit = Port3dsSanitizeFrameLimit(value);
    }
    return gChosenFrameLimit;
}

void PortFrontendChangeFrameLimit(int32 step)
{
    int32 limit = GetFrameLimit();
    int32 next = step == 0 ? limit : Port3dsCycleFrameLimit(limit);
    const int32 count = (int32)(sizeof(kFrameLimits) / sizeof(kFrameLimits[0]));
    for (int32 i = 0; i < count; i++)
    {
        if (kFrameLimits[i] == next)
        {
            SetFrameLimit(kFrameLimits[i]);
            return;
        }
    }
    SetFrameLimit(kFrameLimits[0]);
}

bool8 GetFpsCounter()
{
    if (gChosenFpsCounter < 0)
    {
        int32 value = 0;
        gChosenFpsCounter = 0;
        if (ReadRegistryNumber("FpsCounter", &value) && value != 0)
            gChosenFpsCounter = 1;
    }
    return gChosenFpsCounter != 0;
}

void SetFpsCounter(bool8 on)
{
    gChosenFpsCounter = on ? 1 : 0;
    WriteRegistryString("FpsCounter", on ? "1" : "0");
}

bool8 GetStereo3D()
{
    if (PortFrontendConsoleModel() == PORT_CONSOLE_OLD_3DS)
    {
        if (gChosenStereo3D != 0)
        {
            gChosenStereo3D = 0;
            PortRenderSetStereoEnabled(false);
        }
        return false;
    }
    if (gChosenStereo3D < 0)
    {
        int32 value = 0;
        gChosenStereo3D = 0;
        if (ReadRegistryNumber("Stereo3D", &value) && value != 0)
            gChosenStereo3D = 1;
        PortRenderSetStereoEnabled(gChosenStereo3D != 0);
    }
    return gChosenStereo3D != 0;
}

void SetStereo3D(bool8 on)
{
    const bool isOld3ds = PortFrontendConsoleModel() == PORT_CONSOLE_OLD_3DS;
    if (isOld3ds)
        on = false;
    gChosenStereo3D = on ? 1 : 0;
    if (!isOld3ds)
        WriteRegistryString("Stereo3D", on ? "1" : "0");
    PortRenderSetStereoEnabled(on != 0);
    // Keep 800x240 top mode disabled while Stereoscopic 3D is enabled.
    PortVfxSetTop2DMode(on ? PORT_TOP_2D_NORMAL : GetTop2DMode());
}

bool8 GetVfxBloom() { return ReadVfxSetting(&gChosenVfxBloom, "Bloom", PortVfxSetBloom, true); }
void SetVfxBloom(bool8 on) { WriteVfxSetting(&gChosenVfxBloom, "Bloom", on, PortVfxSetBloom); }

bool8 GetVfxShadows() { return ReadVfxSetting(&gChosenVfxShadows, "Shadows", PortVfxSetShadows, true); }
void SetVfxShadows(bool8 on) { WriteVfxSetting(&gChosenVfxShadows, "Shadows", on, PortVfxSetShadows); }

bool8 GetVfxRealTimeShadow()
{
    return ReadVfxSetting(&gChosenVfxRealTimeShadow, "RealTimeShadow", PortVfxSetRealTimeShadow, true);
}
void SetVfxRealTimeShadow(bool8 on)
{
    WriteVfxSetting(&gChosenVfxRealTimeShadow, "RealTimeShadow", on, PortVfxSetRealTimeShadow);
}

bool8 GetVfxFragLighting()
{
    return ReadVfxSetting(&gChosenVfxFragLighting, "FragLighting", PortVfxSetFragLighting, true);
}
void SetVfxFragLighting(bool8 on)
{
    WriteVfxSetting(&gChosenVfxFragLighting, "FragLighting", on, PortVfxSetFragLighting);
}

int32 GetWorldShadows()
{
    if (gChosenWorldShadows < 0)
    {
        int32 value = PORT_WORLD_SHADOW_OFF;
        if (ReadRegistryNumber("WorldShadows", &value))
            gChosenWorldShadows = (int8)PortSettingsSanitizeWorldShadows(value);
        else if (ReadRegistryNumber("StencilShadows", &value))
            gChosenWorldShadows = value != 0 ? (int8)PORT_WORLD_SHADOW_ATLAS : (int8)PORT_WORLD_SHADOW_OFF;
        else
        {
            const PortModelDefaults modelDefaults = PortSettingsModelDefaults(PortFrontendConsoleModel());
            gChosenWorldShadows =
                (int8)PortSettingsGraphicsPresetRow(modelDefaults.graphicsPreset).worldShadows;
        }
        PortVfxSetWorldShadowMode(gChosenWorldShadows);
    }
    const int32 clean = PortSettingsSanitizeWorldShadows(gChosenWorldShadows);
    if (clean != gChosenWorldShadows)
    {
        gChosenWorldShadows = (int8)clean;
        PortVfxSetWorldShadowMode(clean);
    }
    return gChosenWorldShadows;
}

void SetWorldShadows(int32 mode)
{
    int32 clean = PortSettingsSanitizeWorldShadows(mode);
    gChosenWorldShadows = (int8)clean;
    PortVfxSetWorldShadowMode(clean);
    UserSettingsSet("Port", "StencilShadows", clean != PORT_WORLD_SHADOW_OFF ? "1" : "0");
    char value[16];
    sprintf(value, "%d", (int)clean);
    WriteRegistryString("WorldShadows", value);
}

bool8 GetVfxStencilShadows() { return GetWorldShadows() != PORT_WORLD_SHADOW_OFF; }
void SetVfxStencilShadows(bool8 on) { SetWorldShadows(on ? PORT_WORLD_SHADOW_ATLAS : PORT_WORLD_SHADOW_OFF); }

bool8 GetVfxMatFxEnv() { return ReadVfxSetting(&gChosenVfxMatFxEnv, "MatFxEnv", PortVfxSetMatFxEnv, true); }
void SetVfxMatFxEnv(bool8 on) { WriteVfxSetting(&gChosenVfxMatFxEnv, "MatFxEnv", on, PortVfxSetMatFxEnv); }

bool8 GetVfxHeatHaze() { return ReadVfxSetting(&gChosenVfxHeatHaze, "HeatHaze", PortVfxSetHeatHaze, true); }
void SetVfxHeatHaze(bool8 on) { WriteVfxSetting(&gChosenVfxHeatHaze, "HeatHaze", on, PortVfxSetHeatHaze); }

int32 GetSkyCut()
{
    if (gChosenSkyCut < 0)
    {
        int32 value = PORT_SKY_CUT_FULL;
        if (ReadRegistryNumber("SkyCut", &value))
            gChosenSkyCut = (int8)PortSettingsSanitizeSkyCut(value);
        else
            gChosenSkyCut = (int8)PORT_SKY_CUT_FULL;
        PortVfxSetSkyCutOverride(gChosenSkyCut == PORT_SKY_CUT_REDUCED ? 1 : 0);
    }
    return gChosenSkyCut;
}

void SetSkyCut(int32 mode)
{
    int32 clean = PortSettingsSanitizeSkyCut(mode);
    gChosenSkyCut = (int8)clean;
    PortVfxSetSkyCutOverride(clean == PORT_SKY_CUT_REDUCED ? 1 : 0);
    char value[16];
    sprintf(value, "%d", (int)clean);
    WriteRegistryString("SkyCut", value);
}

int32 GetMipFilter()
{
    if (gChosenMipFilter < 0)
    {
        int32 value = PORT_MIP_FILTER_TRILINEAR;
        if (ReadRegistryNumber("MipFilter", &value))
            gChosenMipFilter = (int8)PortSettingsSanitizeMipFilter(value);
        else
            gChosenMipFilter = (int8)PORT_MIP_FILTER_TRILINEAR;
        PortRenderSetMipFilter(gChosenMipFilter == PORT_MIP_FILTER_BILINEAR);
    }
    return gChosenMipFilter;
}

void SetMipFilter(int32 mode)
{
    int32 clean = PortSettingsSanitizeMipFilter(mode);
    gChosenMipFilter = (int8)clean;
    PortRenderSetMipFilter(clean == PORT_MIP_FILTER_BILINEAR);
    char value[16];
    sprintf(value, "%d", (int)clean);
    WriteRegistryString("MipFilter", value);
}

int32 GetBottomMapRate()
{
    if (gChosenBottomMapRate < 0)
    {
        int32 value = PORT_BOTTOM_MAP_RATE_FULL;
        if (ReadRegistryNumber("BottomMapRate", &value))
            gChosenBottomMapRate = (int8)PortSettingsSanitizeBottomMapRate(value);
        else
            gChosenBottomMapRate = (int8)PORT_BOTTOM_MAP_RATE_FULL;
        PortBottomUiSetMovingMapRateHz(gChosenBottomMapRate);
    }
    return gChosenBottomMapRate;
}

void SetBottomMapRate(int32 rateHz)
{
    int32 clean = PortSettingsSanitizeBottomMapRate(rateHz);
    gChosenBottomMapRate = (int8)clean;
    PortBottomUiSetMovingMapRateHz(clean);
    char value[16];
    sprintf(value, "%d", (int)clean);
    WriteRegistryString("BottomMapRate", value);
}

int32 GetFontOutline()
{
    if (gChosenFontOutline < 0)
    {
        int32 value = PORT_FONT_EDGE_8WAY;
        if (ReadRegistryNumber("FontOutline", &value))
            gChosenFontOutline = (int8)PortSettingsSanitizeFontEdgeWays(value);
        else
            gChosenFontOutline = (int8)PORT_FONT_EDGE_8WAY;
        CFont::PortSetEdgeWays(gChosenFontOutline);
    }
    return gChosenFontOutline;
}

void SetFontOutline(int32 ways)
{
    int32 clean = PortSettingsSanitizeFontEdgeWays(ways);
    gChosenFontOutline = (int8)clean;
    CFont::PortSetEdgeWays(clean);
    char value[16];
    sprintf(value, "%d", (int)clean);
    WriteRegistryString("FontOutline", value);
}

bool8 GetVfxHqTextures() { return ReadVfxSetting(&gChosenVfxHqTextures, "HqTextures", PortVfxSetHqTextures, false); }
void SetVfxHqTextures(bool8 on) { WriteVfxSetting(&gChosenVfxHqTextures, "HqTextures", on, PortVfxSetHqTextures); }

bool8 GetVfxGpuSkinning()
{
    return ReadVfxSetting(&gChosenVfxGpuSkinning, "GpuSkinning", PortVfxSetGpuSkinning, true);
}
void SetVfxGpuSkinning(bool8 on)
{
    WriteVfxSetting(&gChosenVfxGpuSkinning, "GpuSkinning", on, PortVfxSetGpuSkinning);
}

int32 GetLighting()
{
    if (gChosenLighting < 0)
    {
        int32 value = PORT_LIGHTING_PC;
        if (!ReadRegistryNumber("Lighting", &value))
            value = PORT_LIGHTING_PC;
        gChosenLighting = (int8)PortLightingSanitize(value);
        PortVfxSetPs2Lighting(gChosenLighting == PORT_LIGHTING_PS2);
    }
    return gChosenLighting;
}

void SetLighting(int32 value)
{
    gChosenLighting = (int8)PortLightingSanitize(value);
    WriteRegistryString("Lighting", gChosenLighting == PORT_LIGHTING_PS2 ? "1" : "0");
    PortVfxSetPs2Lighting(gChosenLighting == PORT_LIGHTING_PS2);
}

int32 GetWorldLimits()
{
    if (gChosenWorldLimits < 0)
    {
        int32 value = PORT_WORLD_LIMITS_PC;
        if (ReadRegistryNumber("WorldLimits", &value))
            gChosenWorldLimits = (int8)PortSettingsSanitizeWorldLimits(value);
        else
            gChosenWorldLimits = (int8)PORT_WORLD_LIMITS_PC;
    }
    return gChosenWorldLimits;
}

void SetWorldLimits(int32 mode)
{
    int32 clean = PortSettingsSanitizeWorldLimits(mode);
    gChosenWorldLimits = (int8)clean;
    SyncLiveGameplayFromCache(false);
    char value[16];
    sprintf(value, "%d", (int)clean);
    WriteRegistryString("WorldLimits", value);
}

int32 GetPedDensity()
{
    if (gChosenPedDensity < 0)
    {
        int32 value = 100;
        if (ReadRegistryNumber("PedDensity", &value))
            gChosenPedDensity = (int8)PortSettingsSanitizeDensity(value);
        else
            gChosenPedDensity = 100;
    }
    return gChosenPedDensity;
}

void SetPedDensity(int32 percent)
{
    int32 clean = PortSettingsSanitizeDensity(percent);
    gChosenPedDensity = (int8)clean;
    SyncLiveGameplayFromCache(false);
    char value[16];
    sprintf(value, "%d", (int)clean);
    WriteRegistryString("PedDensity", value);
}

int32 GetVehicleDensity()
{
    if (gChosenVehicleDensity < 0)
    {
        int32 value = 100;
        if (ReadRegistryNumber("VehicleDensity", &value))
            gChosenVehicleDensity = (int8)PortSettingsSanitizeDensity(value);
        else
            gChosenVehicleDensity = 100;
    }
    return gChosenVehicleDensity;
}

void SetVehicleDensity(int32 percent)
{
    int32 clean = PortSettingsSanitizeDensity(percent);
    gChosenVehicleDensity = (int8)clean;
    SyncLiveGameplayFromCache(false);
    char value[16];
    sprintf(value, "%d", (int)clean);
    WriteRegistryString("VehicleDensity", value);
}

bool8 GetFarStagger()
{
    if (gChosenFarStagger < 0)
    {
        int32 value = 0;
        gChosenFarStagger = 0;
        if (ReadRegistryNumber("FarStagger", &value) && value != 0)
            gChosenFarStagger = 1;
    }
    return gChosenFarStagger != 0;
}

void SetFarStagger(bool8 on)
{
    gChosenFarStagger = on ? 1 : 0;
    SyncLiveGameplayFromCache(false);
    WriteRegistryString("FarStagger", on ? "1" : "0");
}

PortConsoleModel PortFrontendConsoleModel()
{
    return PortStreamOldLimitsActive() ? PORT_CONSOLE_OLD_3DS : PORT_CONSOLE_NEW_3DS;
}

PortSettingsProfile PortFrontendCurrentSettingsProfile(const CMenuManager *menu)
{
    PortSettingsProfile profile;
    profile.graphics.lighting = GetLighting();
    profile.graphics.shadows = GetVfxShadows() != 0;
    profile.graphics.realTimeShadow = GetVfxRealTimeShadow() != 0;
    profile.graphics.worldShadows = GetWorldShadows();
    profile.graphics.bloom = GetVfxBloom() != 0;
    profile.graphics.fragLighting = GetVfxFragLighting() != 0;
    profile.graphics.matFxEnv = GetVfxMatFxEnv() != 0;
    profile.graphics.heatHaze = GetVfxHeatHaze() != 0;
    profile.graphics.skyCut = GetSkyCut();
    profile.graphics.fxQuality = (int)g_fx.GetFxQuality();
    profile.graphics.drawDistance = menu ? menu->m_PrefsLOD : FrontEndMenuManager.m_PrefsLOD;
    profile.graphics.mipFilter = GetMipFilter();
    profile.graphics.bottomMapRate = GetBottomMapRate();
    profile.graphics.fontEdgeWays = GetFontOutline();

    profile.gameplay.worldLimits = GetWorldLimits();
    profile.gameplay.pedDensity = GetPedDensity();
    profile.gameplay.vehicleDensity = GetVehicleDensity();
    profile.gameplay.farStagger = GetFarStagger() != 0;

    PortSettingsSanitizeGraphics(&profile.graphics);
    PortSettingsSanitizeGameplay(&profile.gameplay);
    return profile;
}

PortSettingsPreset PortFrontendDetectGraphicsPreset(const CMenuManager *menu)
{
    if (GetStereo3D())
        return PORT_PRESET_CUSTOM;
    PortSettingsProfile profile = PortFrontendCurrentSettingsProfile(menu);
    return PortSettingsDetectGraphicsPreset(profile.graphics);
}

PortSettingsPreset PortFrontendDetectGameplayPreset()
{
    PortSettingsProfile profile = PortFrontendCurrentSettingsProfile(&FrontEndMenuManager);
    return PortSettingsDetectGameplayPreset(profile.gameplay);
}

void PortFrontendApplyGraphicsPreset(CMenuManager *menu, PortSettingsPreset preset)
{
    if (preset == PORT_PRESET_CUSTOM)
        return;
    CMenuManager *target = menu ? menu : &FrontEndMenuManager;
    PortSettingsProfile profile = PortFrontendCurrentSettingsProfile(target);
    PortSettingsApplyGraphicsPreset(preset, &profile.graphics);
    if (preset == PORT_PRESET_PS2)
        SetTop2DMode(PORT_TOP_2D_NORMAL);
    SetStereo3D(false);
    ApplyProfileToRuntimeAndCaches(target, profile, false);
    PortSettingsWriteToIni(profile, &UserSettings(), NULL);
    UserSettingsMarkChanged();
    target->SaveSettings();
}

void PortFrontendApplyGameplayPreset(PortSettingsPreset preset)
{
    if (preset == PORT_PRESET_CUSTOM)
        return;
    PortSettingsProfile profile = PortFrontendCurrentSettingsProfile(&FrontEndMenuManager);
    PortSettingsApplyGameplayPreset(preset, &profile.gameplay);
    ApplyProfileToRuntimeAndCaches(NULL, profile, false);
    PortSettingsWriteToIni(profile, &UserSettings(), NULL);
    UserSettingsMarkChanged();
    if (!UserSettingsHeld())
        UserSettingsSave();
}

void PortFrontendRestoreModelDefaults(CMenuManager *menu)
{
    CMenuManager *target = menu ? menu : &FrontEndMenuManager;
    PortSettingsProfile profile;
    PortSettingsInitForModel(PortFrontendConsoleModel(), &profile);
    ApplyProfileToRuntimeAndCaches(target, profile, false);
    PortSettingsWriteToIni(profile, &UserSettings(), NULL);
    UserSettingsMarkChanged();
    PortBottomUiMarkDirty();
}

bool PortFrontendSettingsNeedRestart()
{
    return PortSettingsGameplayNeedsRestart() || (gBootHqTextures >= 0 && GetVfxHqTextures() != (gBootHqTextures != 0));
}

int32 GetBottomScreenMode()
{
    if (gChosenBottomScreenMode < 0)
    {
        const int32 fallback = PortBottomDefaultScreenMode(PortFrontendConsoleModel() == PORT_CONSOLE_OLD_3DS);
        int32 value = fallback;
        gChosenBottomScreenMode = (int8)fallback;
        if (ReadRegistryNumber("BottomScreen", &value) && value >= 0 && value < PORT_BOTTOM_MODE_COUNT)
            gChosenBottomScreenMode = (int8)value;
        PortBottomUiSetScreenMode(gChosenBottomScreenMode);
    }
    return gChosenBottomScreenMode;
}

void SetBottomScreenMode(int32 mode)
{
    const int32 fallback = PortBottomDefaultScreenMode(PortFrontendConsoleModel() == PORT_CONSOLE_OLD_3DS);
    int32 cleanMode = (mode >= 0 && mode < PORT_BOTTOM_MODE_COUNT) ? mode : fallback;
    gChosenBottomScreenMode = (int8)cleanMode;
    char value[16];
    sprintf(value, "%d", (int)cleanMode);
    WriteRegistryString("BottomScreen", value);
    PortBottomUiSetScreenMode(cleanMode);
}

int32 GetTopHudMode()
{
    if (gChosenTopHudMode < 0)
    {
        int32 value = 0;
        gChosenTopHudMode = 0;
        if (ReadRegistryNumber("TopHud", &value) && value >= 0 && value <= 2)
            gChosenTopHudMode = (int8)value;
        PortBottomUiSetTopHudMode(gChosenTopHudMode);
    }
    return gChosenTopHudMode;
}

void SetTopHudMode(int32 mode)
{
    int32 cleanMode = (mode >= 0 && mode <= 2) ? mode : 0;
    gChosenTopHudMode = (int8)cleanMode;
    char value[16];
    sprintf(value, "%d", (int)cleanMode);
    WriteRegistryString("TopHud", value);
    PortBottomUiSetTopHudMode(cleanMode);
}

int32 GetTop2DMode()
{
    if (gChosenTop2DMode < 0)
    {
        int32 value = PORT_TOP_2D_NORMAL;
        if (ReadRegistryNumber("Top2DMode", &value))
            gChosenTop2DMode = (int8)PortTop2DSanitizeMode(value);
        else
            gChosenTop2DMode = (int8)PORT_TOP_2D_NORMAL;
        PortVfxSetTop2DMode(GetStereo3D() ? PORT_TOP_2D_NORMAL : gChosenTop2DMode);
    }
    return gChosenTop2DMode;
}

void SetTop2DMode(int32 mode)
{
    int32 cleanMode = PortTop2DSanitizeMode(mode);
    gChosenTop2DMode = (int8)cleanMode;
    char value[16];
    sprintf(value, "%d", (int)cleanMode);
    WriteRegistryString("Top2DMode", value);
    PortVfxSetTop2DMode(GetStereo3D() ? PORT_TOP_2D_NORMAL : cleanMode);
}

int32 GetBottomBrightness()
{
    if (gChosenBottomBrightness < 0)
    {
        int32 value = PORT_BOTTOM_BRIGHTNESS_DEFAULT;
        if (ReadRegistryNumber("BottomBrightness", &value))
        {
            if (value < PORT_BOTTOM_BRIGHTNESS_MIN)
                value = PORT_BOTTOM_BRIGHTNESS_MIN;
            if (value > PORT_BOTTOM_BRIGHTNESS_MAX)
                value = PORT_BOTTOM_BRIGHTNESS_MAX;
        }
        else
        {
            value = PORT_BOTTOM_BRIGHTNESS_DEFAULT;
        }
        gChosenBottomBrightness = value;
        PortBottomBrightnessSet(gChosenBottomBrightness, true);
    }
    return gChosenBottomBrightness;
}

void SetBottomBrightness(int32 level)
{
    int32 clamped = level;
    if (clamped < PORT_BOTTOM_BRIGHTNESS_MIN)
        clamped = PORT_BOTTOM_BRIGHTNESS_MIN;
    if (clamped > PORT_BOTTOM_BRIGHTNESS_MAX)
        clamped = PORT_BOTTOM_BRIGHTNESS_MAX;
    gChosenBottomBrightness = clamped;
    char value[16];
    sprintf(value, "%d", (int)clamped);
    WriteRegistryString("BottomBrightness", value);
    PortBottomBrightnessSet(clamped, false);
}

int32 GetBannerPreset()
{
    int8 cached = __atomic_load_n(&gChosenBannerPreset, __ATOMIC_ACQUIRE);
    if (cached < 0)
    {
        int32 value = PORT_BANNER_PRESET_DEFAULT;
        if (ReadRegistryNumber("BannerPreset", &value))
            value = PortBannerClampPreset(value);
        else
            value = PORT_BANNER_PRESET_DEFAULT;
        cached = (int8)value;
        __atomic_store_n(&gChosenBannerPreset, cached, __ATOMIC_RELEASE);
    }
    return cached;
}

void SetBannerPreset(int32 preset)
{
    int32 clean = PortBannerClampPreset(preset);
    __atomic_store_n(&gChosenBannerPreset, (int8)clean, __ATOMIC_RELEASE);
    char value[16];
    sprintf(value, "%d", (int)clean);
    WriteRegistryString("BannerPreset", value);
    PortBottomUiMarkDirty();
}

int32 GetUpdateChannel()
{
    int8 cached = __atomic_load_n(&gChosenUpdateChannel, __ATOMIC_ACQUIRE);
    if (cached < 0)
    {
        cached = (int8)PortUpdateDefaultChannel();
        __atomic_store_n(&gChosenUpdateChannel, cached, __ATOMIC_RELEASE);
    }
    return cached;
}

void SetUpdateChannel(int32 channel)
{
    int32 clean = channel == PORT_UPDATE_CHANNEL_UNSTABLE ? PORT_UPDATE_CHANNEL_UNSTABLE : PORT_UPDATE_CHANNEL_STABLE;
    __atomic_store_n(&gChosenUpdateChannel, (int8)clean, __ATOMIC_RELEASE);
    PortBottomUiMarkDirty();
}

int32 GetCirclePadSensitivity()
{
    if (gChosenCirclePadSensitivity < 0)
    {
        int32 value = PORT_3DS_CPAD_SENS_DEFAULT;
        if (ReadRegistryNumber("CirclePadSensitivity", &value))
            value = Port3dsClampCirclePadSensitivity(value);
        else
            value = PORT_3DS_CPAD_SENS_DEFAULT;
        gChosenCirclePadSensitivity = value;
    }
    return gChosenCirclePadSensitivity;
}

void SetCirclePadSensitivity(int32 pct)
{
    int32 clamped = Port3dsClampCirclePadSensitivity(pct);
    gChosenCirclePadSensitivity = clamped;
    char value[16];
    sprintf(value, "%d", (int)clamped);
    WriteRegistryString("CirclePadSensitivity", value);
}

int32 GetCStickSensitivity()
{
    if (gChosenCStickSensitivity < 0)
    {
        int32 value = PORT_3DS_CSTICK_SENS_DEFAULT;
        if (ReadRegistryNumber("CStickSensitivity", &value))
            value = Port3dsClampCStickSensitivity(value);
        else
            value = PORT_3DS_CSTICK_SENS_DEFAULT;
        gChosenCStickSensitivity = value;
    }
    return gChosenCStickSensitivity;
}

void SetCStickSensitivity(int32 pct)
{
    int32 clamped = Port3dsClampCStickSensitivity(pct);
    gChosenCStickSensitivity = clamped;
    char value[16];
    sprintf(value, "%d", (int)clamped);
    WriteRegistryString("CStickSensitivity", value);
}

int32 GetCStickDeadzone()
{
    if (gChosenCStickDeadzone < 0)
    {
        int32 value = PORT_3DS_CSTICK_DEADZONE_DEFAULT;
        if (ReadRegistryNumber("CStickDeadzone", &value))
            value = Port3dsClampCStickDeadzone(value);
        else
            value = PORT_3DS_CSTICK_DEADZONE_DEFAULT;
        gChosenCStickDeadzone = value;
    }
    return gChosenCStickDeadzone;
}

void SetCStickDeadzone(int32 pct)
{
    int32 clamped = Port3dsClampCStickDeadzone(pct);
    gChosenCStickDeadzone = clamped;
    char value[16];
    sprintf(value, "%d", (int)clamped);
    WriteRegistryString("CStickDeadzone", value);
}

int32 GetStickCurve()
{
    if (gChosenStickCurve < 0)
    {
        int32 value = PORT_3DS_STICK_CURVE_DEFAULT;
        if (ReadRegistryNumber("StickCurve", &value))
            value = Port3dsClampStickCurve(value);
        else
            value = PORT_3DS_STICK_CURVE_DEFAULT;
        gChosenStickCurve = (int8)value;
    }
    return gChosenStickCurve;
}

void SetStickCurve(int32 mode)
{
    int32 clamped = Port3dsClampStickCurve(mode);
    gChosenStickCurve = (int8)clamped;
    char value[16];
    sprintf(value, "%d", (int)clamped);
    WriteRegistryString("StickCurve", value);
}

int32 GetVehicleCamera()
{
    if (gChosenVehicleCamera < 0)
    {
        int32 value = PORT_VEHICLE_CAMERA_AUTO;
        if (!ReadRegistryNumber("VehicleCamera", &value))
            value = PORT_VEHICLE_CAMERA_AUTO;
        gChosenVehicleCamera = (int8)PortVehicleCameraSanitize(value);
        PortVehicleCameraSet(gChosenVehicleCamera);
    }
    return gChosenVehicleCamera;
}

void SetVehicleCamera(int32 value)
{
    gChosenVehicleCamera = (int8)PortVehicleCameraSanitize(value);
    char text[16];
    sprintf(text, "%d", (int)gChosenVehicleCamera);
    WriteRegistryString("VehicleCamera", text);
    PortVehicleCameraSet(gChosenVehicleCamera);
}

int32 GetFootCamera()
{
    if (gChosenFootCamera < 0)
    {
        int32 value = PORT_FOOT_CAMERA_AUTO;
        if (!ReadRegistryNumber("FootCamera", &value))
            value = PORT_FOOT_CAMERA_AUTO;
        gChosenFootCamera = (int8)PortFootCameraSanitize(value);
        PortFootCameraSet(gChosenFootCamera);
    }
    return gChosenFootCamera;
}

void SetFootCamera(int32 value)
{
    gChosenFootCamera = (int8)PortFootCameraSanitize(value);
    char text[16];
    sprintf(text, "%d", (int)gChosenFootCamera);
    WriteRegistryString("FootCamera", text);
    PortFootCameraSet(gChosenFootCamera);
}

bool GetSwapCStickDpad()
{
    if (gChosenSwapCStickDpad < 0)
    {
        int32 value = 0;
        if (!ReadRegistryNumber("SwapCStickDpad", &value))
            value = 0;
        gChosenSwapCStickDpad = value != 0 ? 1 : 0;
    }
    return gChosenSwapCStickDpad != 0;
}

void SetSwapCStickDpad(bool enabled)
{
    gChosenSwapCStickDpad = enabled ? 1 : 0;
    WriteRegistryString("SwapCStickDpad", enabled ? "1" : "0");
    PortBottomUiMarkDirty();
}

bool GetCirclePadPro()
{
    if (gChosenCirclePadPro < 0)
    {
        int32 value = 0;
        if (!ReadRegistryNumber("CirclePadPro", &value))
            value = 0;
        gChosenCirclePadPro = value != 0 ? 1 : 0;
#ifdef __3DS__
        PortCppSetEnabled(gChosenCirclePadPro != 0);
#endif
    }
    return gChosenCirclePadPro != 0;
}

void SetCirclePadPro(bool enabled)
{
    gChosenCirclePadPro = enabled ? 1 : 0;
    WriteRegistryString("CirclePadPro", enabled ? "1" : "0");
#ifdef __3DS__
    PortCppSetEnabled(enabled);
#endif
}

int32 GetTouchDebounce()
{
    if (gChosenTouchDebounce < 0)
    {
        int32 value = PORT_TOUCH_DEBOUNCE_DEFAULT;
        if (ReadRegistryNumber("TouchDebounce", &value))
            value = PortTouchDebounceClampStep(value);
        else
            value = PORT_TOUCH_DEBOUNCE_DEFAULT;
        gChosenTouchDebounce = (int8)value;
    }
    return gChosenTouchDebounce;
}

void SetTouchDebounce(int32 step)
{
    gChosenTouchDebounce = (int8)PortTouchDebounceClampStep(step);
    char text[16];
    sprintf(text, "%d", (int)gChosenTouchDebounce);
    WriteRegistryString("TouchDebounce", text);
}

int32 GetGyroAimMode()
{
    if (gChosenGyroAimMode < 0)
    {
        const int32 fallback = PortOldLayoutDefaultGyroMode(PortFrontendConsoleModel() == PORT_CONSOLE_OLD_3DS);
        int32 value = fallback;
        if (ReadRegistryNumber("GyroAim", &value))
            value = PortGyroSanitizeMode(value);
        else
            value = fallback;
        gChosenGyroAimMode = (int8)value;
        PortGyroSetMode(gChosenGyroAimMode);
    }
    return gChosenGyroAimMode;
}

void SetGyroAimMode(int32 mode)
{
    int32 cleanMode = PortGyroSanitizeMode(mode);
    gChosenGyroAimMode = (int8)cleanMode;
    char value[16];
    sprintf(value, "%d", (int)cleanMode);
    WriteRegistryString("GyroAim", value);
    PortGyroSetMode(cleanMode);
}

int32 GetGyroSensitivity()
{
    if (gChosenGyroSensitivity < 0)
    {
        int32 value = PORT_GYRO_SENS_DEFAULT;
        if (ReadRegistryNumber("GyroSensitivityPercent", &value))
            value = PortGyroSanitizeSensitivity(value);
        else
            value = PORT_GYRO_SENS_DEFAULT;
        gChosenGyroSensitivity = value;
        PortGyroSetSensitivity(gChosenGyroSensitivity);
    }
    return gChosenGyroSensitivity;
}

void SetGyroSensitivity(int32 pct)
{
    int32 clamped = PortGyroSanitizeSensitivity(pct);
    gChosenGyroSensitivity = clamped;
    char value[16];
    sprintf(value, "%d", (int)clamped);
    WriteRegistryString("GyroSensitivityPercent", value);
    PortGyroSetSensitivity(clamped);
}

int32 GetGyroLockBreak()
{
    if (gChosenGyroLockBreak < 0)
    {
        int32 value = PORT_GYRO_LOCK_BREAK_DEFAULT;
        if (ReadRegistryNumber("GyroLockBreak", &value))
            value = PortGyroSanitizeLockBreak(value);
        else
            value = PORT_GYRO_LOCK_BREAK_DEFAULT;
        gChosenGyroLockBreak = (int8)value;
        PortGyroSetLockBreak(gChosenGyroLockBreak);
    }
    return gChosenGyroLockBreak;
}

void SetGyroLockBreak(int32 level)
{
    int32 clamped = PortGyroSanitizeLockBreak(level);
    gChosenGyroLockBreak = (int8)clamped;
    char value[16];
    sprintf(value, "%d", (int)clamped);
    WriteRegistryString("GyroLockBreak", value);
    PortGyroSetLockBreak(clamped);
}

// The bias belongs to the console, so restoring the default controls keeps it.
static void LoadGyroBias()
{
    char text[48];
    float bias[3];
    if (ReadRegistryValue("GyroBias", text, NULL, sizeof(text)) == 0 && PortGyroParseBias(text, bias))
        PortGyroSetStoredBias(bias);
}

void PortFrontendStoreGyroBias()
{
    float bias[3];
    if (!PortGyroTakeBiasToStore(bias))
        return;
    char text[48];
    PortGyroFormatBias(bias, text, sizeof(text));
    WriteRegistryString("GyroBias", text);
}

void PortFrontendSyncGyroCalibration(bool inMenu)
{
    if (!inMenu || FrontEndMenuManager.PortCurrentScreen() != SCR_3DS_GYRO)
        PortGyroCalibrationClose();
}

const Port3dsControlMap &PortControlMap()
{
    if (!gControlMapLoaded)
    {
        gControlMapLoaded = true;
        // One character more than a map has, so that a longer text is refused instead of cut.
        char text[PORT3DS_CONTROL_MAP_TEXT + 1] = "";
        gControlMapStored = ReadRegistryValue("ControlMap", text, NULL, sizeof(text)) == 0 && text[0] != '\0';
        const bool valid = Port3dsDecodeControlMap(gControlMapStored ? text : NULL, &gControlMap);
        if (gControlMapStored && !valid)
            PortDiagEvent("control map", "stored mapping is invalid, using defaults");
    }
    return gControlMap;
}

void PortSetControlMap(const Port3dsControlMap &map)
{
    char text[PORT3DS_CONTROL_MAP_TEXT];
    if (!Port3dsEncodeControlMap(map, text, sizeof(text)))
        return;
    gControlMap = map;
    gControlMapLoaded = true;
    gControlMapStored = true;
    WriteRegistryString("ControlMap", text);
    PortDiagEvent("control map", text);
    PortBottomUiMarkDirty();
}

void PortControlCaptureFeed(unsigned buttons)
{
    gHeldButtons = buttons;
    gSelectTapped = Port3dsSelectTapped(&gSelectTap, buttons) || gSelectTapped;
    const unsigned gathered = gButtonCapture.gathered;
    Port3dsCaptureFeed(&gButtonCapture, buttons);
    if (gButtonCapture.gathered == gathered)
        return;
    gButtonNews = BUTTON_NEWS_NONE;
    PortBottomUiMarkDirty();
}

// Move separately stored pad inversions into the control map, which replaces them.
static void ImportLegacyInversions(CMenuManager *menu)
{
    const bool flags[6] = {menu->m_PrefsJoyLeftXInvert,  menu->m_PrefsJoyLeftYInvert,
                           menu->m_PrefsJoyRightXInvert, menu->m_PrefsJoyRightYInvert,
                           menu->m_PrefsJoyLeftAxisInvert, menu->m_PrefsJoyRightAxisInvert};
    bool any = false;
    for (int i = 0; i < 6; i++)
        any = any || flags[i];

    Port3dsControlMap map = PortControlMap();
    if (any && !gControlMapStored)
    {
        Port3dsImportStickInversions(&map, flags);
        PortSetControlMap(map);
    }
    menu->m_PrefsJoyLeftXInvert = false;
    menu->m_PrefsJoyLeftYInvert = false;
    menu->m_PrefsJoyRightXInvert = false;
    menu->m_PrefsJoyRightYInvert = false;
    menu->m_PrefsJoyLeftAxisInvert = false;
    menu->m_PrefsJoyRightAxisInvert = false;
}

// Row kind in the order of the button page.
// The functions that run two others follow the side looks that they contain.
static int ButtonRowKind(int order)
{
    const int combined = PORT3DS_FUNCTIONS - PORT3DS_FUNCTION_LOOK_BACK;
    if (order <= PORT3DS_FUNCTION_RIGHT || order >= PORT3DS_FUNCTIONS)
        return order;
    order -= PORT3DS_FUNCTION_RIGHT + 1;
    return order < combined ? PORT3DS_FUNCTION_LOOK_BACK + order : PORT3DS_FUNCTION_RIGHT + 1 + order - combined;
}

// The page leaves out functions that the set lacks, and diagnostic rows where the build has no such pages.
static bool ButtonRowListed(int set, int kind)
{
    if (kind == BUTTON_ROW_DIAG_PAGE || kind == BUTTON_ROW_DIAG_LOG)
        return PORT3DS_SCREEN_COMBINATIONS;
    return kind >= PORT3DS_FUNCTIONS || Port3dsFunctionListed(set, kind);
}

// Row kind at a position of the button page, or BUTTON_ROW_KINDS past the end.
// A kind below PORT3DS_FUNCTIONS is that function.
static int ButtonRowAt(int set, int position)
{
    for (int order = 0; order < BUTTON_ROW_KINDS; order++)
    {
        const int kind = ButtonRowKind(order);
        if (ButtonRowListed(set, kind) && position-- == 0)
            return kind;
    }
    return BUTTON_ROW_KINDS;
}

// Position of a row kind, or of the next row where the set lacks it.
static int ButtonRowPosition(int set, int kind)
{
    int position = 0;
    for (int order = 0; ButtonRowKind(order) != kind; order++)
        position += ButtonRowListed(set, ButtonRowKind(order));
    return position;
}

static int ButtonRowCount(int set)
{
    int count = 0;
    while (ButtonRowAt(set, count) != BUTTON_ROW_KINDS)
        count++;
    return count;
}

static const char *ButtonRowLabel(int set, int kind)
{
    static const char *const kLabelKeys[BUTTON_ROW_KINDS - PORT3DS_FUNCTIONS][PORT3DS_SETS] = {
        {"ctrl.row.move_side", "ctrl.row.steer"},
        {"ctrl.row.move_fwd", "ctrl.row.lean_pitch"},
        {"ctrl.row.look_side", "ctrl.row.look_side"},
        {"ctrl.row.look_vert", "ctrl.row.look_vert"},
        {"menu.title.pause", "menu.title.pause"},
        {"ctrl.row.diag_page", "ctrl.row.diag_page"},
        {"ctrl.row.diag_log", "ctrl.row.diag_log"},
        {"ctrl.row.restore_btns", "ctrl.row.restore_btns"},
    };
    return kind < PORT3DS_FUNCTIONS ? Port3dsFunctionLabel(set, kind)
                                    : PortLocGet(kLabelKeys[kind - PORT3DS_FUNCTIONS][set]);
}

static void AppendText(char *text, size_t size, const char *format, ...)
{
    const size_t used = strlen(text);
    va_list args;
    va_start(args, format);
    vsnprintf(text + used, size - used, format, args);
    va_end(args);
}

// Input of a function, or the inputs that run it together where it has none of its own.
static void AppendFunctionInput(char *text, size_t size, const Port3dsControlMap &map, int set, int function)
{
    const unsigned short *const inputs = map.sets[set].inputs;
    unsigned input = inputs[function];
    if (!input && function >= PORT3DS_FUNCTION_LOOK_BACK)
    {
        bool complete = true;
        for (int i = 0; i < PORT3DS_FUNCTION_LOOK_BACK; i++)
        {
            if (!(Port3dsFunctionParts(function) & (1u << i)))
                continue;
            complete = complete && inputs[i];
            input |= inputs[i];
        }
        if (!complete)
            input = 0;
    }
    // Two inputs of two buttons each are the longest text.
    char name[2 * PORT3DS_INPUT_NAME];
    AppendText(text, size, "%s", input ? Port3dsInputName(input, name, sizeof(name)) : PortLocGet("common.none_set"));
}

static void ButtonRowValue(int set, int kind, char *text, size_t size)
{
    const Port3dsControlMap &map = PortControlMap();
    text[0] = '\0';
    if (kind < PORT3DS_FUNCTIONS)
    {
        AppendFunctionInput(text, size, map, set, kind);
    }
    else if (kind <= BUTTON_ROW_CAMERA_Y)
    {
        const int axis = PORT3DS_AXIS_MOVE_X + kind - BUTTON_ROW_MOVE_X;
        AppendText(text, size, "%s%s", Port3dsAxisSourceName(map.axes[axis]),
                   Port3dsAxisInverted(map, set, axis) ? PortLocGet("ctrl.inverted_suffix") : "");
    }
    else if (kind == BUTTON_ROW_PAUSE)
    {
        AppendText(text, size, "Start");
    }
    else if (kind != BUTTON_ROW_RESTORE)
    {
        Port3dsInputName(PORT3DS_BUTTON_SELECT | (kind == BUTTON_ROW_DIAG_PAGE ? PORT3DS_BUTTON_DPAD_RIGHT
                                                                               : PORT3DS_BUTTON_DPAD_LEFT),
                         text, size);
    }
}

// Names of single buttons with commas between them.
static void AppendButtonList(char *text, size_t size, unsigned buttons)
{
    bool first = true;
    for (int bit = 0; bit < PORT3DS_BUTTON_BITS; bit++)
    {
        char name[PORT3DS_INPUT_NAME];
        if (!(buttons & (1u << bit)))
            continue;
        AppendText(text, size, "%s%s", first ? "" : ", ", Port3dsInputName(1u << bit, name, sizeof(name)));
        first = false;
    }
}

// Tell how a combination behaves next to the functions of its single buttons.
// - moving is the function that leaves its present button for the combination
static void AppendCombinationNote(char *text, size_t size, int set, unsigned input, int moving = -1)
{
    if (!Port3dsInputCombination(input))
        return;
    char name[PORT3DS_INPUT_NAME];
    if (input & PORT3DS_BUTTON_SELECT)
    {
        AppendText(text, size, " ");
        AppendText(text, size, PortLocGet("ctrl.pair.hold_select"),
                   Port3dsInputName(input & ~PORT3DS_BUTTON_SELECT, name, sizeof(name)));
        return;
    }
    const char *stopped[2];
    int count = 0;
    for (int bit = 0; bit < PORT3DS_BUTTON_BITS; bit++)
    {
        const int function = input & (1u << bit) ? Port3dsInputHolder(PortControlMap(), set, 1u << bit) : -1;
        if (function >= 0 && function != moving)
            stopped[count++] = Port3dsFunctionLabel(set, function);
    }
    if (count == 2)
    {
        AppendText(text, size, " ");
        AppendText(text, size, PortLocGet("ctrl.pair.two"), stopped[0], stopped[1]);
    }
    else if (count == 1)
    {
        AppendText(text, size, " ");
        AppendText(text, size, PortLocGet("ctrl.pair.one"), stopped[0]);
    }
}

// What the buttons gathered so far would do to a function.
static void AppendCaptureNote(char *text, size_t size, int set, int function)
{
    const Port3dsControlMap &map = PortControlMap();
    const unsigned gathered = gButtonCapture.gathered;
    char name[PORT3DS_INPUT_NAME];
    char present[PORT3DS_INPUT_NAME];
    Port3dsInputName(map.sets[set].inputs[function], present, sizeof(present));
    if (gathered == 0)
    {
        if (gButtonNews == BUTTON_NEWS_TOO_MANY)
            AppendText(text, size, "%s", PortLocGet("ctrl.cap.refused_many"));
        else if (gButtonNews == BUTTON_NEWS_RESERVED)
            AppendText(text, size, PortLocGet("ctrl.cap.refused_reserved"),
                       Port3dsInputName(gButtonRefused, name, sizeof(name)));
        AppendText(text, size, "%s", PortLocGet("ctrl.cap.prompt"));
        return;
    }
    if (Port3dsInputReserved(gathered))
    {
        AppendText(text, size, PortLocGet("ctrl.cap.reserved_now"), Port3dsInputName(gathered, name, sizeof(name)));
        return;
    }
    if (!Port3dsInputAssignable(gathered))
    {
        AppendText(text, size, "%s", PortLocGet("ctrl.cap.two_max"));
        return;
    }
    const int holder = Port3dsInputHolder(map, set, gathered);
    Port3dsControlMap trial = map;
    Port3dsAssignResult result;
    Port3dsAssignInput(&trial, set, function, gathered, &result);
    Port3dsInputName(gathered, name, sizeof(name));
    if (holder == function)
    {
        AppendText(text, size, PortLocGet("ctrl.cap.already"), name, Port3dsFunctionLabel(set, function));
        return;
    }
    if (holder >= 0 && trial.sets[set].inputs[holder])
        AppendText(text, size, PortLocGet("ctrl.cap.exchange"), name, Port3dsFunctionLabel(set, holder),
                   Port3dsInputName(trial.sets[set].inputs[holder], present, sizeof(present)));
    else if (holder >= 0)
        AppendText(text, size, PortLocGet("ctrl.cap.lose"), name, Port3dsFunctionLabel(set, holder));
    else if (present[0])
        AppendText(text, size, PortLocGet("ctrl.cap.free_swap"), name, present);
    else
        AppendText(text, size, PortLocGet("ctrl.cap.free"), name);
    AppendCombinationNote(text, size, set, gathered, function);
}

static void AppendButtonNews(char *text, size_t size, int set, int function)
{
    const unsigned short *const inputs = PortControlMap().sets[set].inputs;
    const char *const label = Port3dsFunctionLabel(set, function);
    char name[PORT3DS_INPUT_NAME];
    char other[PORT3DS_INPUT_NAME];
    Port3dsInputName(inputs[function], name, sizeof(name));
    if (gButtonNews == BUTTON_NEWS_START)
        AppendText(text, size, "%s", PortLocGet("ctrl.news.cancelled"));
    else if (gButtonNews == BUTTON_NEWS_SAME)
        AppendText(text, size, PortLocGet("ctrl.news.same"), label, name);
    else if (gButtonNews == BUTTON_NEWS_DEFAULT_SAME)
        AppendText(text, size, PortLocGet("ctrl.news.default_same"), label);
    if (gButtonNews != BUTTON_NEWS_ASSIGNED && gButtonNews != BUTTON_NEWS_DEFAULT)
        return;

    const int exchanged = gButtonAssigned.exchanged;
    if (gButtonNews == BUTTON_NEWS_DEFAULT && !inputs[function])
        AppendText(text, size, PortLocGet("ctrl.news.default_none"), label);
    else if (gButtonNews == BUTTON_NEWS_DEFAULT)
        AppendText(text, size, PortLocGet("ctrl.news.default_set"), label, name);
    else
        AppendText(text, size, PortLocGet(exchanged >= 0 ? "ctrl.news.exchanged" : "ctrl.news.taken"), label, name);
    if (exchanged >= 0 && inputs[exchanged])
    {
        AppendText(text, size, " ");
        AppendText(text, size, PortLocGet("ctrl.news.other_moved"), Port3dsFunctionLabel(set, exchanged),
                   Port3dsInputName(inputs[exchanged], other, sizeof(other)));
    }
    else if (exchanged >= 0)
    {
        AppendText(text, size, " ");
        AppendText(text, size, PortLocGet("ctrl.news.other_lost"), Port3dsFunctionLabel(set, exchanged));
    }
    else if (gButtonAssigned.freed)
    {
        AppendText(text, size, " ");
        AppendText(text, size, PortLocGet("ctrl.news.freed"),
                   Port3dsInputName(gButtonAssigned.freed, other, sizeof(other)));
    }
}

static void DescribeButtonRow(int position, PortControlMapCard *card)
{
    static const char *const kSetKeys[PORT3DS_SETS] = {"ctrl.set.on_foot_lc", "ctrl.set.in_veh_lc"};
    const Port3dsControlMap &map = PortControlMap();
    const int set = gButtonMapSet;
    const int inForce = PortControlSet();
    const int kind = ButtonRowAt(set, position);
    const size_t size = sizeof(card->body);
    card->title = ButtonRowLabel(set, kind);
    if (kind == BUTTON_ROW_RESTORE)
    {
        AppendText(card->body, size, "%s", PortLocGet("ctrl.card.restore_body"));
        if (gButtonNews == BUTTON_NEWS_RESTORED)
            AppendText(card->warning, sizeof(card->warning), "%s", PortLocGet("ctrl.card.restored_warn"));
        return;
    }

    AppendText(card->body, size, PortLocGet("ctrl.card.set_line"), PortLocGet(kSetKeys[set]),
               PortLocGet(kSetKeys[inForce]));
    if (kind < PORT3DS_FUNCTIONS)
    {
        char name[PORT3DS_INPUT_NAME];
        char standard[PORT3DS_INPUT_NAME];
        const unsigned input = map.sets[set].inputs[kind];
        const unsigned defaultInput = Port3dsDefaultControlMap().sets[set].inputs[kind];
        AppendText(card->body, size, PortLocGet("ctrl.card.input_line"), Port3dsFunctionText(set, kind),
                   input ? Port3dsInputName(input, name, sizeof(name)) : PortLocGet("ctrl.card.none_own"),
                   defaultInput ? Port3dsInputName(defaultInput, standard, sizeof(standard))
                                : PortLocGet("ctrl.card.none_own"));
        const unsigned unused = Port3dsUnusedButtons(map, set);
        if (unused)
        {
            AppendText(card->body, size, "%s", PortLocGet("ctrl.card.unused_line"));
            AppendButtonList(card->body, size, unused);
            AppendText(card->body, size, ".");
        }
        if (gButtonCapture.active)
        {
            AppendCaptureNote(card->warning, sizeof(card->warning), set, kind);
            return;
        }
        if (gButtonNews != BUTTON_NEWS_NONE)
            AppendButtonNews(card->warning, sizeof(card->warning), set, kind);
        if (gButtonNews == BUTTON_NEWS_START)
            return;
        if (input == PORT3DS_BUTTON_SELECT)
            AppendText(card->warning, sizeof(card->warning), " %s", PortLocGet("ctrl.card.select_tap"));
        else
            AppendCombinationNote(card->warning, sizeof(card->warning), set, input);
        return;
    }
    if (kind <= BUTTON_ROW_CAMERA_Y)
        AppendText(card->body, size, PortLocGet("ctrl.card.axis_note"),
                   PortLocGet(kind <= BUTTON_ROW_MOVE_Y ? "ctrl.card.axis_move" : "ctrl.card.axis_cam"));
    else if (kind == BUTTON_ROW_PAUSE)
        AppendText(card->body, size, "%s", PortLocGet("ctrl.card.pause_fixed"));
    else
        AppendText(card->body, size, PortLocGet("ctrl.card.combo_fixed"),
                   PortLocGet(kind == BUTTON_ROW_DIAG_PAGE ? "ctrl.card.diag_page_text" : "ctrl.card.diag_log_text"));
}

void PortFrontendDescribeControlMap(int selection, PortControlMapCard *card)
{
    card->title = NULL;
    card->body[0] = '\0';
    card->warning[0] = '\0';
    if (selection >= 0)
    {
        DescribeButtonRow(selection, card);
        return;
    }
    const Port3dsControlMap &map = PortControlMap();
    static const char *const kAxisKeys[PORT3DS_AXES] = {"ctrl.stick_summary.move_x", "ctrl.stick_summary.move_y",
                                                        "ctrl.stick_summary.cam_x", "ctrl.stick_summary.cam_y"};
    static const char *const kInvKeys[PORT3DS_ALL_SETS + 1] = {NULL, "ctrl.stick_summary.inv_foot",
                                                               "ctrl.stick_summary.inv_veh",
                                                               "ctrl.stick_summary.inv_both"};
    for (int i = 0; i < PORT3DS_AXES; i++)
    {
        const char *inv = kInvKeys[map.inverted[i]] ? PortLocGet(kInvKeys[map.inverted[i]]) : "";
        AppendText(card->body, sizeof(card->body), "%s%s: %s%s", i ? ", " : PortLocGet("ctrl.stick_summary.active"),
                   PortLocGet(kAxisKeys[i]), Port3dsAxisSourceName(map.axes[i]), inv);
    }
}

void PortFrontendResetControlsDefaults()
{
    SetCirclePadSensitivity(PORT_3DS_CPAD_SENS_DEFAULT);
    SetCStickSensitivity(PORT_3DS_CSTICK_SENS_DEFAULT);
    SetCStickDeadzone(PORT_3DS_CSTICK_DEADZONE_DEFAULT);
    SetStickCurve(PORT_3DS_STICK_CURVE_DEFAULT);
    SetVehicleCamera(PORT_VEHICLE_CAMERA_AUTO);
    SetFootCamera(PORT_FOOT_CAMERA_AUTO);
    SetSwapCStickDpad(false);
    SetCirclePadPro(false);
    SetTouchDebounce(PORT_TOUCH_DEBOUNCE_DEFAULT);
    SetGyroAimMode(PortOldLayoutDefaultGyroMode(PortFrontendConsoleModel() == PORT_CONSOLE_OLD_3DS));
    SetGyroSensitivity(PORT_GYRO_SENS_DEFAULT);
    SetGyroLockBreak(PORT_GYRO_LOCK_BREAK_DEFAULT);
    PortSetControlMap(Port3dsDefaultControlMap());
}

void PortFrontendResetDisplayHudDefaults()
{
    SetBottomBrightness(PORT_BOTTOM_BRIGHTNESS_DEFAULT);
    PortBottomBrightnessSet(PORT_BOTTOM_BRIGHTNESS_DEFAULT, true);
    SetBottomScreenMode(PortBottomDefaultScreenMode(PortFrontendConsoleModel() == PORT_CONSOLE_OLD_3DS));
    SetTopHudMode(0);
}

void PortFrontendResetGraphicsDefaults()
{
    PortFrontendRestoreModelDefaults(&FrontEndMenuManager);
    SetFrameLimit(30);
    SetFpsCounter(false);
    SetStereo3D(false);
    SetTop2DMode(0);
    SetVfxHqTextures(false);
    SetVfxGpuSkinning(true);
}

#ifndef GTASA_3DS_SEPARATE_ROOT
static void SyncDualRootOptionsEntry()
{
    // Expose Game Edition switcher in Options only after boot root detection finds both folders.
    if (!PortDataBothAvailable())
        return;
    sMenuScreen &options = aScreensPC[SCR_OPTIONS];
    if (options.m_aEntries[6].m_nAction == MENUOPT_JUMP && options.m_aEntries[6].m_nTargetMenu == SCR_3DS_EDITION)
        return;
    options.m_aEntries[7] = options.m_aEntries[6];
    static const sMenuEntry kEditionEntry = {
        MENUOPT_JUMP, "3DS_EDT", TI_ENTER, SCR_3DS_EDITION, 0, 0, MENU_ALIGN_CENTRE,
    };
    options.m_aEntries[6] = kEditionEntry;
}
#endif

void PortFrontendInitScreens()
{
    if (gScreensInitialized)
    {
#ifndef GTASA_3DS_SEPARATE_ROOT
        SyncDualRootOptionsEntry();
#endif
        return;
    }
    gScreensInitialized = true;

    for (size_t i = 0; i < sizeof(kScreenOverrides) / sizeof(kScreenOverrides[0]); i++)
        aScreensPC[kScreenOverrides[i].screen] = kScreenOverrides[i].page;

    static const int8 kSlotScreens[] = {SCR_LOADGAME, SCR_DELETEGAME, SCR_SAVEGAMELIST};
    for (size_t i = 0; i < sizeof(kSlotScreens) / sizeof(kSlotScreens[0]); i++)
    {
        sMenuScreen &screen = aScreensPC[kSlotScreens[i]];
        for (int j = 0; j < 8; j++)
            screen.m_aEntries[1 + j].m_nY = (int16)(140 + j * 26);
        screen.m_aEntries[9].m_nX = 320;
        screen.m_aEntries[9].m_nY = 382;
    }

    static const int8 kConfirmScreens[] = {
        SCR_NEWGAME,       SCR_LOADMISSION,  SCR_SURETOLOAD,       SCR_SURETODELETE,
        SCR_SAVEGAMEPROCEED, SCR_DEFAULT_AUDIO, SCR_QUIT,
    };
    for (size_t i = 0; i < sizeof(kConfirmScreens) / sizeof(kConfirmScreens[0]); i++)
    {
        sMenuScreen &screen = aScreensPC[kConfirmScreens[i]];
        screen.m_aEntries[1].m_nY = 235;
        screen.m_aEntries[2].m_nY = 275;
    }

    static const int8 kErrorScreens[] = {SCR_ERRORDELETING, SCR_ERRORSAVE_PC, SCR_ERROR_LOAD_CORRUPT};
    for (size_t i = 0; i < sizeof(kErrorScreens) / sizeof(kErrorScreens[0]); i++)
    {
        sMenuEntry &entry = aScreensPC[kErrorScreens[i]].m_aEntries[1];
        entry.m_nX = 320;
        entry.m_nY = 240;
        entry.m_nAlign = MENU_ALIGN_CENTRE;
    }

    aScreensPC[SCR_STATS].m_aEntries[8].m_nY = 382;
    aScreensPC[SCR_GAME].m_aEntries[3].m_nX = 320;
    aScreensPC[SCR_GAME].m_aEntries[3].m_nY = 382;
    aScreensPC[SCR_GAME].m_aEntries[3].m_nAlign = MENU_ALIGN_CENTRE;
    aScreensPC[SCR_BRIEF].m_aEntries[0].m_nY = 390;
    aScreensPC[SCR_MAP].m_aEntries[0].m_nY = 390;
    aScreensPC[SCR_MISSIONPACKLIST].m_aEntries[1].m_nY = 140;

    aScreensPC[SCR_DEFAULT_AUDIO].m_nParentOption = 6;
    aScreensPC[SCR_CONTROLLER_JOYPADSETTINGS].m_nParentOption = 2;

    aScreensPC[SCR_LANGUAGE].m_nParentScreen = SCR_OPTIONS;
    aScreensPC[SCR_LANGUAGE].m_nParentOption = 4;
    for (int i = 0; i < NUM_MENU_ENTRIES; i++)
    {
        if (aScreensPC[SCR_LANGUAGE].m_aEntries[i].m_nAction == MENUOPT_BACK)
        {
            aScreensPC[SCR_LANGUAGE].m_aEntries[i].m_nX = 320;
            aScreensPC[SCR_LANGUAGE].m_aEntries[i].m_nY = 382;
            aScreensPC[SCR_LANGUAGE].m_aEntries[i].m_nAlign = MENU_ALIGN_CENTRE;
            break;
        }
    }

    static const sMenuEntry kMainMenuUpdateEntry = {
        MENUOPT_NONE, "3DS_UAV", TI_ENTER, SCR_UPDATE, 0, 0, MENU_ALIGN_CENTRE,
    };
    aScreensPC[SCR_MAINMENU].m_aEntries[3] = kMainMenuUpdateEntry;

#ifndef GTASA_3DS_SEPARATE_ROOT
    SyncDualRootOptionsEntry();
#endif
}

void PortFrontendOnLoadSettings(CMenuManager *menu)
{
    PortFrontendInitScreens();
    // Sync persisted frame limiter and stereoscopic 3D toggle to the renderer at startup.
    GetStereo3D();
    int32 frameLimit = GetFrameLimit();
    menu->m_PrefsFrameLimiter = frameLimit == 30;
    RsGlobal.maxFPS = frameLimit;
    PortRenderSetFrameLimit(frameLimit);

    // Load Graphics and Gameplay presets using console-model first-boot defaults or existing sa.ini values.
    CMenuSettings menuSnap;
    memset(&menuSnap, 0, sizeof(menuSnap));
    menuSnap.lod = menu->m_PrefsLOD;
    menuSnap.fxQuality = (int)g_fx.GetFxQuality();
    const bool hasExisting = UserSettingsLoadedExisting();
    PortSettingsProfile profile;
    PortSettingsLoadFromIni(UserSettings(), hasExisting, PortFrontendConsoleModel(), &menuSnap, &profile);
    ApplyProfileToRuntimeAndCaches(menu, profile, true);
    if (!hasExisting)
    {
        PortSettingsWriteToIni(profile, &UserSettings(), NULL);
        UserSettingsMarkChanged();
    }

    // Sync remaining persisted visual, HUD, and control settings before particle and vehicle TXDs load.
    gBootHqTextures = GetVfxHqTextures() ? 1 : 0;
    GetVfxGpuSkinning();
    GetBottomScreenMode();
    GetTopHudMode();
    GetTop2DMode();
    GetBottomBrightness();
    GetBannerPreset();
    PortUpdateSetChannel((PortUpdateChannel)GetUpdateChannel());
    PortLocSetPreference(PORT_LOC_PREF_AUTO);
    PortLocSyncGameLanguage(menu->m_PrefsLanguage);
    GetCirclePadSensitivity();
    GetCStickSensitivity();
    GetCStickDeadzone();
    GetStickCurve();
    GetVehicleCamera();
    GetFootCamera();
    GetSwapCStickDpad();
    GetCirclePadPro();
    GetTouchDebounce();
    PortGyroSetMode(GetGyroAimMode());
    PortGyroSetSensitivity(GetGyroSensitivity());
    PortGyroSetLockBreak(GetGyroLockBreak());
    LoadGyroBias();
    ImportLegacyInversions(menu);
}

bool PortFrontendConsumeSuppressSelect()
{
    const bool suppress = gSuppressNextSelectAudio;
    gSuppressNextSelectAudio = false;
    return suppress;
}

bool PortFrontendHandleOption(CMenuManager *menu, uint8 action, int8 leftRight)
{
    gSuppressNextSelectAudio = false;
    switch (action)
    {
    case MENUOPT_ONOFF_FPS_COUNTER:
        SetFpsCounter(!GetFpsCounter());
        return true;
    case MENUOPT_ONOFF_STEREO_3D:
        if (PortFrontendConsoleModel() == PORT_CONSOLE_OLD_3DS)
        {
            if (GetStereo3D())
                SetStereo3D(false);
            gSuppressNextSelectAudio = (leftRight == 0);
            return true;
        }
        SetStereo3D(!GetStereo3D());
        PortBottomUiMarkDirty();
        return true;
    case MENUOPT_ONOFF_BLOOM:
        SetVfxBloom(!GetVfxBloom());
        return true;
    case MENUOPT_ONOFF_SHADOWS:
        SetVfxShadows(!GetVfxShadows());
        return true;
    case MENUOPT_ONOFF_RT_SHADOW:
        SetVfxRealTimeShadow(!GetVfxRealTimeShadow());
        return true;
    case MENUOPT_ONOFF_FRAG_LIGHT:
        SetVfxFragLighting(!GetVfxFragLighting());
        return true;
    case MENUOPT_3DS_WORLD_SHADOWS:
        if (PortVfxIsPs2Data())
        {
            SetWorldShadows(GetWorldShadows() == PORT_WORLD_SHADOW_OFF ? PORT_WORLD_SHADOW_ATLAS
                                                                       : PORT_WORLD_SHADOW_OFF);
        }
        else
        {
            SetWorldShadows((GetWorldShadows() + (leftRight < 0 ? PORT_WORLD_SHADOW_COUNT - 1 : 1)) %
                            PORT_WORLD_SHADOW_COUNT);
        }
        PortBottomUiMarkDirty();
        return true;
    case MENUOPT_ONOFF_MATFX_ENV:
        SetVfxMatFxEnv(!GetVfxMatFxEnv());
        return true;
    case MENUOPT_ONOFF_HEAT_HAZE:
        SetVfxHeatHaze(!GetVfxHeatHaze());
        return true;
    case MENUOPT_3DS_SKY_CUT:
        SetSkyCut(GetSkyCut() == PORT_SKY_CUT_REDUCED ? PORT_SKY_CUT_FULL : PORT_SKY_CUT_REDUCED);
        return true;
    case MENUOPT_ONOFF_HQ_TEXTURES:
        SetVfxHqTextures(!GetVfxHqTextures());
        PortBottomUiMarkDirty();
        return true;
    case MENUOPT_ONOFF_GPU_SKIN:
        SetVfxGpuSkinning(!GetVfxGpuSkinning());
        return true;
    case MENUOPT_3DS_LIGHTING:
        SetLighting(GetLighting() == PORT_LIGHTING_PS2 ? PORT_LIGHTING_PC : PORT_LIGHTING_PS2);
        return true;
    case MENUOPT_3DS_GFX_PRESET:
    {
        const PortSettingsPreset cur = PortFrontendDetectGraphicsPreset(menu);
        PortSettingsPreset next = PORT_PRESET_PC;
        if (cur == PORT_PRESET_PC)
            next = PORT_PRESET_PS2;
        else if (cur == PORT_PRESET_PS2)
            next = PORT_PRESET_PC;
        else
            next = leftRight < 0 ? PORT_PRESET_PS2 : PORT_PRESET_PC;
        PortFrontendApplyGraphicsPreset(menu, next);
        PortBottomUiMarkDirty();
        return true;
    }
    case MENUOPT_3DS_GAME_PRESET:
    {
        const PortSettingsPreset cur = PortFrontendDetectGameplayPreset();
        PortSettingsPreset next = PORT_PRESET_PC;
        if (cur == PORT_PRESET_PC)
            next = PORT_PRESET_PS2;
        else if (cur == PORT_PRESET_PS2)
            next = PORT_PRESET_PC;
        else
            next = leftRight < 0 ? PORT_PRESET_PS2 : PORT_PRESET_PC;
        PortFrontendApplyGameplayPreset(next);
        PortBottomUiMarkDirty();
        return true;
    }
    case MENUOPT_3DS_WORLD_LIMITS:
        SetWorldLimits(GetWorldLimits() == PORT_WORLD_LIMITS_PS2 ? PORT_WORLD_LIMITS_PC : PORT_WORLD_LIMITS_PS2);
        PortBottomUiMarkDirty();
        return true;
    case MENUOPT_SLIDER_PED_DENSITY:
        if (leftRight == 0)
            return false;
        SetPedDensity(GetPedDensity() + leftRight * PORT_DENSITY_STEP);
        return true;
    case MENUOPT_SLIDER_VEH_DENSITY:
        if (leftRight == 0)
            return false;
        SetVehicleDensity(GetVehicleDensity() + leftRight * PORT_DENSITY_STEP);
        return true;
    case MENUOPT_ONOFF_FAR_STAGGER:
        SetFarStagger(!GetFarStagger());
        return true;
    case MENUOPT_3DS_GAME_RESET_PC:
        if (leftRight == 0)
        {
            PortFrontendApplyGameplayPreset(PORT_PRESET_PC);
            menu->SetHelperText(HELPER_DEFAULTS);
            PortBottomUiMarkDirty();
        }
        return true;
    case MENUOPT_3DS_GAME_RESET_PS2:
        if (leftRight == 0)
        {
            PortFrontendApplyGameplayPreset(PORT_PRESET_PS2);
            menu->SetHelperText(HELPER_DEFAULTS);
            PortBottomUiMarkDirty();
        }
        return true;
    case MENUOPT_3DS_MIP_FILTER:
        SetMipFilter(GetMipFilter() == PORT_MIP_FILTER_BILINEAR ? PORT_MIP_FILTER_TRILINEAR : PORT_MIP_FILTER_BILINEAR);
        return true;
    case MENUOPT_3DS_BOTTOM_RATE:
        SetBottomMapRate(GetBottomMapRate() == PORT_BOTTOM_MAP_RATE_6HZ ? PORT_BOTTOM_MAP_RATE_FULL
                                                                        : PORT_BOTTOM_MAP_RATE_6HZ);
        return true;
    case MENUOPT_3DS_FONT_OUTLINE:
        SetFontOutline(GetFontOutline() == PORT_FONT_EDGE_4WAY ? PORT_FONT_EDGE_8WAY : PORT_FONT_EDGE_4WAY);
        return true;
    case MENUOPT_3DS_BOTTOM_SCREEN:
        SetBottomScreenMode((GetBottomScreenMode() + (leftRight < 0 ? PORT_BOTTOM_MODE_COUNT - 1 : 1)) %
                            PORT_BOTTOM_MODE_COUNT);
        return true;
    case MENUOPT_3DS_TOP_HUD:
        SetTopHudMode((GetTopHudMode() + (leftRight < 0 ? 2 : 1)) % 3);
        return true;
    case MENUOPT_3DS_TOP_2D:
        if (GetStereo3D())
        {
            gSuppressNextSelectAudio = (leftRight == 0);
            return true;
        }
        SetTop2DMode(GetTop2DMode() == PORT_TOP_2D_WIDE_800 ? PORT_TOP_2D_NORMAL : PORT_TOP_2D_WIDE_800);
        return true;
    case MENUOPT_3DS_GFX_CANCEL:
        if (leftRight == 0)
        {
            RestoreGraphicsEditSnapshot(menu);
            PortBottomUiMarkDirty();
            gSuppressNextSelectAudio = true;
            AudioEngine.ReportFrontendAudioEvent(AUDIO_EVENT_FRONTEND_BACK, 0.0f, 1.0f);
            menu->SwitchToNewScreen(SCREEN_GO_BACK);
            if (!UserSettingsSaveFailed())
                menu->SetHelperText(HELPER_ORIGINAL);
        }
        return true;
    case MENUOPT_SLIDER_CPAD_SENS:
        if (leftRight == 0)
            return false;
        SetCirclePadSensitivity(GetCirclePadSensitivity() + leftRight * PORT_3DS_CPAD_SENS_STEP);
        return true;
    case MENUOPT_SLIDER_CSTICK_SENS:
        if (leftRight == 0)
            return false;
        SetCStickSensitivity(GetCStickSensitivity() + leftRight * PORT_3DS_CSTICK_SENS_STEP);
        return true;
    case MENUOPT_SLIDER_CSTICK_DEADZONE:
        if (leftRight == 0)
            return false;
        SetCStickDeadzone(GetCStickDeadzone() + leftRight * PORT_3DS_CSTICK_DEADZONE_STEP);
        return true;
    case MENUOPT_STICK_CURVE:
        SetStickCurve((GetStickCurve() + (leftRight < 0 ? PORT_3DS_STICK_CURVE_COUNT - 1 : 1)) %
                      PORT_3DS_STICK_CURVE_COUNT);
        return true;
    case MENUOPT_3DS_VEHICLE_CAMERA:
        SetVehicleCamera(PortVehicleCameraNext(GetVehicleCamera(), leftRight));
        return true;
    case MENUOPT_3DS_FOOT_CAMERA:
        SetFootCamera(GetFootCamera() == PORT_FOOT_CAMERA_AUTO ? PORT_FOOT_CAMERA_FREE : PORT_FOOT_CAMERA_AUTO);
        return true;
    case MENUOPT_3DS_SWAP_CSTICK_DPAD:
        SetSwapCStickDpad(!GetSwapCStickDpad());
        return true;
    case MENUOPT_3DS_CIRCLE_PAD_PRO:
        SetCirclePadPro(!GetCirclePadPro());
        return true;
    case MENUOPT_3DS_TOUCH_DEBOUNCE:
        SetTouchDebounce((GetTouchDebounce() + (leftRight < 0 ? PORT_TOUCH_DEBOUNCE_COUNT - 1 : 1)) %
                         PORT_TOUCH_DEBOUNCE_COUNT);
        return true;
    case MENUOPT_GYRO_AIM:
        SetGyroAimMode(PortGyroNextMode(GetGyroAimMode(), leftRight));
        return true;
    case MENUOPT_SLIDER_GYRO_SENS:
        if (leftRight == 0)
            return false;
        SetGyroSensitivity(GetGyroSensitivity() + leftRight * PORT_GYRO_SENS_STEP);
        return true;
    case MENUOPT_GYRO_LOCK_BREAK:
        SetGyroLockBreak((GetGyroLockBreak() + (leftRight < 0 ? PORT_GYRO_LOCK_BREAK_LARGE : 1)) %
                         (PORT_GYRO_LOCK_BREAK_LARGE + 1));
        return true;
    case MENUOPT_GYRO_CALIBRATE:
        if (leftRight != 0)
            return true;
        menu->SwitchToNewScreen(SCR_3DS_GYRO);
        PortGyroCalibrationOpen();
        PortBottomUiMarkDirty();
        return true;
    case MENUOPT_3DS_BUTTON_MAP:
        if (leftRight != 0)
            return true;
        menu->SwitchToNewScreen(SCR_3DS_BUTTON_MAP);
        menu->ListSelection = 0;
        gButtonMapSet = PortControlSet();
        gButtonMapFirstRow = 0;
        gButtonNews = BUTTON_NEWS_NONE;
        gButtonCaptureSettling = false;
        gSelectTapped = false;
        Port3dsCaptureCancel(&gButtonCapture);
        PortBottomUiMarkDirty();
        return true;
    case MENUOPT_3DS_STICK_PRESET:
    {
        Port3dsControlMap map = PortControlMap();
        Port3dsSetStickPreset(&map, Port3dsGetStickPreset(map) == PORT3DS_STICKS_DEFAULT ? PORT3DS_STICKS_SWAPPED
                                                                                         : PORT3DS_STICKS_DEFAULT);
        PortSetControlMap(map);
        return true;
    }
    case MENUOPT_3DS_AXIS_MOVE_X:
    case MENUOPT_3DS_AXIS_MOVE_Y:
    case MENUOPT_3DS_AXIS_CAMERA_X:
    case MENUOPT_3DS_AXIS_CAMERA_Y:
    {
        Port3dsControlMap map = PortControlMap();
        Port3dsCycleAxis(&gAxisCycle, &map, action - MENUOPT_3DS_AXIS_MOVE_X, leftRight < 0 ? -1 : 1);
        PortSetControlMap(map);
        return true;
    }
    case MENUOPT_3DS_INVERT_MOVE_X:
    case MENUOPT_3DS_INVERT_MOVE_Y:
    case MENUOPT_3DS_INVERT_CAMERA_X:
    case MENUOPT_3DS_INVERT_CAMERA_Y:
    {
        Port3dsControlMap map = PortControlMap();
        Port3dsCycleInversion(&map, action - MENUOPT_3DS_INVERT_MOVE_X, leftRight < 0 ? -1 : 1);
        PortSetControlMap(map);
        return true;
    }
    case MENUOPT_3DS_BUTTON_DEFAULTS:
        if (leftRight == 0)
        {
            Port3dsControlMap map = PortControlMap();
            Port3dsResetButtons(&map);
            PortSetControlMap(map);
            menu->SwitchToNewScreen(SCR_CONTROLLER_CONFIG_PC);
            menu->SetHelperText(HELPER_DEFAULTS);
        }
        return true;
    case MENUOPT_3DS_STICK_DEFAULTS:
        if (leftRight == 0)
        {
            Port3dsControlMap map = PortControlMap();
            Port3dsResetSticks(&map);
            PortSetControlMap(map);
            menu->SetHelperText(HELPER_DEFAULTS);
        }
        return true;
    case MENUOPT_3DS_BANNER_PRESET:
        SetBannerPreset(GetBannerPreset() == PORT_BANNER_PRESET_DEFAULT ? PORT_BANNER_PRESET_GROVE_STREET
                                                                        : PORT_BANNER_PRESET_DEFAULT);
        return true;
    case MENUOPT_3DS_BANNER_APPLY:
        if (leftRight != 0)
            return true;
        {
#ifndef GTASA_3DS_CIA_UNIQUE_ID
            const uint64_t titleId = 0x000400000F8A5A00ULL;
#else
            const uint64_t titleId = 0x0004000000000000ULL | ((uint64_t)GTASA_3DS_CIA_UNIQUE_ID << 8);
#endif
            if (!PortBannerSysIsInstalledCia(titleId) || !PortBannerSysHasLumaPxi())
            {
                const char *lines[1] = {PortLocGet("prog.banner.unsupported_body")};
                PortProgressScreenBegin(false);
                PortProgressScreenShowNotice(PortLocGet("prog.banner.unsupported_title"), lines, 1,
                                             PortLocGet("prog.press_continue"), 0);
                PortProgressScreenEnd();
                PortResetInputChordState();
                CPad::GetPad(0)->Clear(false, true);
                PortBottomUiMarkDirty();
                return true;
            }
            uint32_t sysResult = 0u;
            int32_t status = PortProgressScreenApplyBanner(
                titleId, getDvdGamePath(), PortGameUserDirectory(), GetBannerPreset(),
                PortUpdateCurrentVersion(), false, &sysResult);
            if (status == PORT_BANNER_OK)
            {
#ifndef GTASA_3DS_SEPARATE_ROOT
                if (PortDataBothAvailable())
                {
                    PortBannerState appliedState;
                    if (PortBannerLoadState(PortGameUserDirectory(), &appliedState))
                    {
                        const char *otherUserDir = PortDataIsPs2() ? GTASA_3DS_USER_PATH : GTASA_3DS_PS2_USER_PATH;
                        PortBannerMirrorState(otherUserDir, appliedState);
                    }
                }
#endif
                if (GetBannerPreset() != PORT_BANNER_PRESET_DEFAULT)
                    SetBannerPreset(PORT_BANNER_PRESET_GROVE_STREET);
                UserSettingsSave();
                PortDiagEvent("banner", "settings applied");
                PortUpdateRequestRestart();
                PortRequestExit("Banner");
                menu->SwitchToNewScreen(SCR_QUITTING_TO_OS);
                return true;
            }
            char detail[96];
            snprintf(detail, sizeof(detail), "preset=%d status=%d result=0x%08lX",
                     (int)GetBannerPreset(), (int)status, (unsigned long)sysResult);
            PortDiagEvent("banner apply failed", detail);
            const char *failLines[1] = {PortLocGet("prog.banner.failed_body")};
            PortProgressScreenBegin(false);
            PortProgressScreenShowNotice(PortLocGet("prog.banner.failed_title"), failLines, 1,
                                         PortLocGet("prog.press_continue"), 0);
            PortProgressScreenEnd();
            PortResetInputChordState();
            CPad::GetPad(0)->Clear(false, true);
            PortBottomUiMarkDirty();
        }
        return true;
    case MENUOPT_3DS_EDITION_REMEMBER:
    {
        const PortDataRootChoice activeChoice = PortDataIsPs2() ? PORT_DATA_CHOICE_PS2 : PORT_DATA_CHOICE_PC;
        const bool remembered = PortDataGetRememberedChoice() == activeChoice;
        const PortDataRootChoice next = remembered ? PORT_DATA_CHOICE_NONE : activeChoice;
        if (!PortDataSaveRememberedChoice(next))
        {
            AudioEngine.ReportFrontendAudioEvent(AUDIO_EVENT_FRONTEND_ERROR, 0.0f, 1.0f);
            gSuppressNextSelectAudio = (leftRight == 0);
            return true;
        }
        if (leftRight != 0)
            AudioEngine.ReportFrontendAudioEvent(AUDIO_EVENT_FRONTEND_SELECT, 0.0f, 1.0f);
        PortBottomUiMarkDirty();
        return true;
    }
    case MENUOPT_3DS_EDITION_SWITCH:
        if (leftRight != 0)
            return true;
        {
            const bool targetPs2 = !PortDataIsPs2();
            if (!PortUpdateRequestEditionSwitch(targetPs2))
            {
                AudioEngine.ReportFrontendAudioEvent(AUDIO_EVENT_FRONTEND_ERROR, 0.0f, 1.0f);
                gSuppressNextSelectAudio = true;
                return true;
            }
            UserSettingsSave();
            PortDiagEvent("data root switch", targetPs2 ? "ps2" : "pc");
            PortRequestExit("Edition");
            menu->SwitchToNewScreen(SCR_QUITTING_TO_OS);
        }
        return true;
    case MENUOPT_UPDATE_OPEN:
        if (menu->m_MainMenu)
        {
            // Save calling screen and option so the update screen returns to its origin.
            aScreens[SCR_UPDATE].m_nParentScreen = menu->PortCurrentScreen();
            aScreens[SCR_UPDATE].m_nParentOption = menu->CurrentOption;
            gUpdateSelectedAction = UPD_ACT_CHECK;
            menu->SwitchToNewScreen(SCR_UPDATE);
            PortUpdateStatus status;
            PortUpdateGetStatus(&status);
            if (status.state == PORT_UPDATE_IDLE)
                PortUpdateCheckNow();
        }
        else
        {
            gSuppressNextSelectAudio = (leftRight == 0);
        }
        return true;
    case MENUOPT_CHEATS_OPEN:
        if (!menu->m_MainMenu && !CCutsceneMgr::IsCutsceneRunning() && !CCutsceneMgr::IsCutsceneProcessing() &&
            CReplay::Mode != REPLAY_MODE_PLAYBACK &&
            CWorld::Players[0].PlayerState == CPlayerInfo::PLAYERSTATE_PLAYING && FindPlayerPed() != NULL)
        {
            EnsureCheatKbInitialized();
            aScreens[SCR_3DS_CHEATS].m_nParentScreen = SCR_PAUSEMENU;
            aScreens[SCR_3DS_CHEATS].m_nParentOption = menu->CurrentOption;
            PortCheatKbResetOnOpen(&gCheatKbState);
            menu->SwitchToNewScreen(SCR_3DS_CHEATS);
            PortBottomUiMarkDirty();
        }
        return true;
    case MENUOPT_3DS_RETRY_MISSION:
        if (!menu->m_MainMenu)
        {
            if (!PortMissionRetryRequest())
            {
                AudioEngine.ReportFrontendAudioEvent(AUDIO_EVENT_FRONTEND_ERROR, 0.0f, 1.0f);
                gSuppressNextSelectAudio = (leftRight == 0);
            }
        }
        else
        {
            gSuppressNextSelectAudio = (leftRight == 0);
        }
        return true;
    default:
        return false;
    }
}

bool PortFrontendDrawHelperText(CMenuManager *menu, char *passedHelper)
{
    char *pHelperString;
    static UInt32 lastFlash = 0;
    int fadeValue = 255;

    float hintSx = 0.0f;
    float hintSy = 0.0f;
    PortUiFrontendFontScale(PORT_UI_TIER_HINT_FOOTER, (float)RsGlobal.screenWidth, (float)RsGlobal.screenHeight,
                            &hintSx, &hintSy);
    CFont::SetFontStyle(FO_FONT_STYLE_STANDARD);
    CFont::SetScaleLang(hintSx, hintSy);
    CFont::SetOrientation(FO_RIGHT);
    CFont::SetRightJustifyWrap(menu->StretchX(24.0f));
    CFont::SetWrapx(RsGlobal.screenWidth - menu->StretchX(20.0f));
    CFont::SetEdge(1);
    CFont::SetDropColor(CRGBA(0, 0, 0, 255));

    if (passedHelper)
    {
        const char *hintAscii = NULL;
        if (strcmp(passedHelper, "FEH_MPB") == 0)
            hintAscii = PortLocGet("hint.map_brief");
        else if (strcmp(passedHelper, "FEH_MPH") == 0 ||
                 strcmp(passedHelper, "FEH_SSA") == 0 || strcmp(passedHelper, "FET_RIG") == 0 ||
                 strcmp(passedHelper, "FET_CIG") == 0 || strcmp(passedHelper, "FET_EIG") == 0)
            return true;

        if (hintAscii)
        {
            AsciiToGxtChar(hintAscii, gGxtString);
            pHelperString = gGxtString;
        }
        else
            pHelperString = TheText.Get(passedHelper);
        CFont::SetColor(CRGBA(172, 203, 241, 255));
        PrintHelperFooter(pHelperString, hintSx, hintSy, menu->StretchX(HELPER_TEXT_X - 30.0f),
                          menu->StretchX(HELPER_TEXT_X), RsGlobal.screenHeight - menu->StretchY(HELPER_TEXT_BOTTOM));
        return true;
    }

    if (menu->CurrentHelperMessage != HELPER_NONE && menu->CurrentHelperMessage != HELPER_APPLY)
    {
        if (CTimer::IsNewStepSince(GETTIMEINMILLISECONDS(), lastFlash, HELPER_FADE_FRAME_MS))
        {
            lastFlash = GETTIMEINMILLISECONDS();
            menu->DefaultsFadeCounter -= HELPER_FADE_STEP;
        }

        if (menu->DefaultsFadeCounter < 1)
        {
            menu->ResetHelperText();
            const bool hoveringRetry = menu->CurrentScreen == SCR_PAUSEMENU &&
                                       menu->CurrentOption >= 0 && menu->CurrentOption < NUM_MENU_ENTRIES &&
                                       aScreens[menu->CurrentScreen].m_aEntries[menu->CurrentOption].m_nAction ==
                                           MENUOPT_3DS_RETRY_MISSION;
            const bool noIdleHint = menu->CurrentScreen == SCR_MAINMENU ||
                                    (menu->CurrentScreen == SCR_PAUSEMENU && !hoveringRetry) ||
                                    menu->CurrentScreen == SCR_OPTIONS;
            if (!UserSettingsSaveFailed() && noIdleHint)
                return true;
        }

        fadeValue = menu->DefaultsFadeCounter;
        if (fadeValue > 255)
            fadeValue = 255;
    }

    CFont::SetColor(CRGBA(255, 255, 255, fadeValue));
    CFont::SetDropColor(CRGBA(0, 0, 0, fadeValue));

    const float footerX = menu->StretchX(HELPER_TEXT_X);
    const float footerY = RsGlobal.screenHeight - menu->StretchY(HELPER_TEXT_BOTTOM);
    const float helperMaxWidth = menu->StretchX(HELPER_TEXT_X - 30.0f);
    switch (menu->CurrentHelperMessage)
    {
    case HELPER_SCAN_SUCCESS:
        PrintHelperFooter(TheText.Get("FEA_SCS"), hintSx, hintSy, helperMaxWidth, footerX, footerY);
        break;
    case HELPER_SCAN_FAILED:
        PrintHelperFooter(TheText.Get("FEA_SCF"), hintSx, hintSy, helperMaxWidth, footerX, footerY);
        break;
    case HELPER_DEFAULTS:
        PrintHelperFooter(TheText.Get("FET_HRD"), hintSx, hintSy, helperMaxWidth, footerX, footerY);
        break;
    case HELPER_ORIGINAL:
        AsciiToGxtChar(PortLocGet("hint.changes_discarded"), gGxtString);
        PrintHelperFooter(gGxtString, hintSx, hintSy, helperMaxWidth, footerX, footerY);
        break;
    case HELPER_SAVED_STATS:
        PrintHelperFooter(TheText.Get("FET_STS"), hintSx, hintSy, helperMaxWidth, footerX, footerY);
        break;
    case HELPER_SAVE_STATS_FAILED:
    {
        char *text = TheText.Get("FET_STF");
        if (!text || text[0] == '\0')
        {
            AsciiToGxtChar(PortLocGet("menu.text.stats_save_failed"), gGxtString);
            text = gGxtString;
        }
        PrintHelperFooter(text, hintSx, hintSy, helperMaxWidth, footerX, footerY);
        break;
    }
    case HELPER_APPLY:
        PrintHelperFooter(TheText.Get("FET_APP"), hintSx, hintSy, helperMaxWidth, footerX, footerY);
        break;
    default:
    {
        const char *hint = NULL;
        const Int8 currentScreen = menu->CurrentScreen;
        const uint8 action = (menu->CurrentOption >= 0 && menu->CurrentOption < NUM_MENU_ENTRIES)
                                 ? aScreens[currentScreen].m_aEntries[menu->CurrentOption].m_nAction
                                 : MENUOPT_NONE;
        const bool saveFailed = UserSettingsSaveFailed();
        if (saveFailed)
        {
            hint = PortLocGet("hint.save_failed");
        }
        else if (currentScreen == SCR_3DS_EFFECTS)
        {
            if (action == MENUOPT_BACK)
                hint = PortLocGet("hint.select_back");
            else if (action == MENUOPT_3DS_LIGHTING || action == MENUOPT_3DS_WORLD_SHADOWS ||
                     action == MENUOPT_3DS_SKY_CUT)
                hint = PortLocGet("hint.change_back");
            else
                hint = PortLocGet("hint.toggle_lr_back");
        }
        else if (currentScreen == SCR_STATS)
        {
            hint = (action == MENUOPT_SCROLL_STATS) ? PortLocGet("hint.stats_scroll") : PortLocGet("hint.select_back");
        }
        else if (currentScreen == SCR_LANGUAGE || currentScreen == SCR_DEFAULT_DISPLAY ||
                 currentScreen == SCR_DEFAULT_GRAPHICS || currentScreen == SCR_DEFAULT_AUDIO ||
                 currentScreen == SCR_DEFAULT_CONTROLS)
        {
            hint = PortLocGet("hint.select_back");
        }
        else if (currentScreen == SCR_AUDIO)
        {
            if (action == MENUOPT_CHANNEL)
                hint = PortLocGet("hint.station_back");
            else if (action == MENUOPT_SLIDER_MUSICVOLUME || action == MENUOPT_SLIDER_SFXVOLUME)
                hint = PortLocGet("hint.adjust_back");
            else if (action == MENUOPT_JUMP || action == MENUOPT_BACK)
                hint = PortLocGet("hint.select_back");
            else
                hint = PortLocGet("hint.toggle_lr_back");
        }
        else if (currentScreen == SCR_AUDIO_MP3)
        {
            if (action == MENUOPT_SCAN)
                hint = PortLocGet("hint.scan_back");
            else if (action == MENUOPT_BACK)
                hint = PortLocGet("hint.select_back");
            else if (action == MENUOPT_PLAY_MODE)
                hint = PortLocGet("hint.play_mode_back");
            else
                hint = PortLocGet("hint.toggle_lr_back");
        }
        else
        {
            switch (action)
            {
            case MENUOPT_SLIDER_BRIGHTNESS:
            case MENUOPT_3DS_BOTTOM_BRIGHTNESS:
            case MENUOPT_SLIDER_LOD:
            case MENUOPT_SLIDER_MS_SPD_HORIZONTAL:
            case MENUOPT_SLIDER_CPAD_SENS:
            case MENUOPT_SLIDER_CSTICK_SENS:
            case MENUOPT_SLIDER_CSTICK_DEADZONE:
            case MENUOPT_SLIDER_GYRO_SENS:
            case MENUOPT_SLIDER_PED_DENSITY:
            case MENUOPT_SLIDER_VEH_DENSITY:
            case MENUOPT_CHANNEL:
                hint = PortLocGet("hint.adjust_back");
                break;
            case MENUOPT_3DS_BOTTOM_SCREEN:
                hint = PortLocGet("hint.cycle_layout_back");
                break;
            case MENUOPT_3DS_TOP_HUD:
                hint = PortLocGet("hint.cycle_top_hud_back");
                break;
            case MENUOPT_ONOFF_STEREO_3D:
                hint = PortLocGet(PortFrontendConsoleModel() == PORT_CONSOLE_OLD_3DS ? "hint.new_3ds_only"
                                                                                      : "hint.toggle_lr_back");
                break;
            case MENUOPT_3DS_TOP_2D:
                hint = PortLocGet(GetStereo3D() ? "hint.top2d_locked_3d" : "hint.cycle_2d_mode_back");
                break;
            case MENUOPT_3DS_GFX_PRESET:
            case MENUOPT_3DS_GAME_PRESET:
            case MENUOPT_3DS_WORLD_LIMITS:
            case MENUOPT_ONOFF_FRAME:
            case MENUOPT_RADAR_MODE:
            case MENUOPT_FX_QUALITY:
            case MENUOPT_3DS_MIP_FILTER:
            case MENUOPT_3DS_BOTTOM_RATE:
            case MENUOPT_3DS_FONT_OUTLINE:
            case MENUOPT_3DS_VEHICLE_CAMERA:
            case MENUOPT_3DS_FOOT_CAMERA:
            case MENUOPT_3DS_TOUCH_DEBOUNCE:
            case MENUOPT_STICK_CURVE:
            case MENUOPT_GYRO_AIM:
            case MENUOPT_GYRO_LOCK_BREAK:
            case MENUOPT_3DS_STICK_PRESET:
            case MENUOPT_3DS_AXIS_MOVE_X:
            case MENUOPT_3DS_AXIS_MOVE_Y:
            case MENUOPT_3DS_AXIS_CAMERA_X:
            case MENUOPT_3DS_AXIS_CAMERA_Y:
            case MENUOPT_3DS_INVERT_MOVE_X:
            case MENUOPT_3DS_INVERT_MOVE_Y:
            case MENUOPT_3DS_INVERT_CAMERA_X:
            case MENUOPT_3DS_INVERT_CAMERA_Y:
            case MENUOPT_3DS_BANNER_PRESET:
                hint = PortLocGet("hint.change_back");
                break;
            case MENUOPT_GYRO_CALIBRATE:
            case MENUOPT_3DS_BUTTON_MAP:
            case MENUOPT_3DS_STICK_DEFAULTS:
            case MENUOPT_3DS_BUTTON_DEFAULTS:
            case MENUOPT_3DS_GAME_RESET_PC:
            case MENUOPT_3DS_GAME_RESET_PS2:
            case MENUOPT_3DS_BANNER_APPLY:
            case MENUOPT_3DS_EDITION_SWITCH:
            case MENUOPT_3DS_GFX_CANCEL:
            case MENUOPT_CHEATS_OPEN:
            case MENUOPT_JUMP:
            case MENUOPT_JUMP_MOUSEJOYPAD:
            case MENUOPT_BACK:
                hint = PortLocGet("hint.select_back");
                break;
            case MENUOPT_3DS_RETRY_MISSION:
                if (!PortMissionRetryAvailable())
                    hint = PortLocGet("hint.retry_on_foot");
                else if (CCutsceneMgr::IsCutsceneRunning() || CCutsceneMgr::IsCutsceneProcessing() ||
                         TheCamera.m_WideScreenOn)
                    hint = PortLocGet("hint.retry_cutscene");
                else
                    hint = PortLocGet("hint.select_back");
                break;
            default:
                hint = PortLocGet("hint.toggle_lr_back");
                break;
            }
        }
        if (hint)
        {
            CFont::SetColor(saveFailed ? CRGBA(225, 110, 110, 255) : CRGBA(172, 203, 241, 255));
            AsciiToGxtChar(hint, gGxtString);
            PrintHelperFooter(gGxtString, hintSx, hintSy, menu->StretchX(HELPER_TEXT_X - 30.0f), footerX, footerY);
        }
        break;
    }
    }
    return true;
}

bool8 PortFrontendScanMissionPacks(CMenuManager *menu)
{
    bool8 packFound = false;
    uint8 currentMissionPackNum = 0;
    char mpname[256];

    // Avoid scanning 25 mission pack paths when no MPACK folder exists.
    if (CFileMgr::SetDirMyDocuments())
    {
        struct stat mpackStat;
        if (PortStatPath("MPACK", &mpackStat) && S_ISDIR(mpackStat.st_mode))
        {
            for (uint8 d = 0; d < NUM_MISSION_PACKS && currentMissionPackNum < NUM_MISSION_PACKS; d++)
            {
                sprintf(gString, "MPACK//MPACK%d//MPACK.DAT", d);
                s_native fid = CFileMgr::OpenFile(gString, "rb");

                if (fid > 0)
                {
                    packFound = true;

                    int32 ends = CFileMgr::GetTotalSize(fid);
                    bool8 doingId = true;
                    char tempname;
                    uint8 count = 0;

                    for (int32 c = 0; c < ends && currentMissionPackNum < NUM_MISSION_PACKS; c++)
                    {
                        if (CFileMgr::Read(fid, &tempname, 1) != 1)
                            break;

                        if (tempname == '#')
                        {
                            if (count > 0)
                            {
                                mpname[count] = '\0';

                                if (doingId)
                                    menu->MissionPack[currentMissionPackNum].id = atoi(mpname);
                                else
                                {
                                    strcpy(menu->MissionPack[currentMissionPackNum].name, mpname);
                                    currentMissionPackNum++;
                                }

                                doingId = !doingId;
                                count = 0;
                            }
                        }
                        else if (tempname != '\n' && tempname != '\r' && count < sizeof(mpname) - 1)
                        {
                            mpname[count] = tempname;
                            count++;
                        }
                    }

                    CFileMgr::CloseFile(fid);
                }
            }
        }
    }

    return packFound;
}

void PortFrontendDrawVersionLabel(CMenuManager *menu)
{
    if (!menu || UserSettingsSaveFailed())
        return;

    char ascii[128];
    const char *rawVer = PortUpdateCurrentVersion();
    if (!PortUpdateFormatVersionFooter(rawVer, PortLocGet("upd.track.stable"),
                                       PortLocGet("upd.track.unstable"), ascii, sizeof(ascii)))
    {
        const char *fallback = (rawVer && rawVer[0] != '\0') ? rawVer : "0.0.0";
        while (*fallback == ' ' || *fallback == '\t' || *fallback == '\r' || *fallback == '\n')
            fallback++;
        if ((*fallback == 'v' || *fallback == 'V') && fallback[1] >= '0' && fallback[1] <= '9')
            fallback++;
        if (fallback[0] >= '0' && fallback[0] <= '9')
            snprintf(ascii, sizeof(ascii), "v%s", fallback);
        else
            snprintf(ascii, sizeof(ascii), "%s", fallback);
    }

    float sx = 0.0f;
    float sy = 0.0f;
    PortUiFrontendFontScale(PORT_UI_TIER_HINT_FOOTER, (float)RsGlobal.screenWidth, (float)RsGlobal.screenHeight, &sx,
                            &sy);
    CFont::SetBackground(false, false);
    CFont::SetProportional(true);
    CFont::SetJustify(false);
    CFont::SetSlant(0.0f);
    CFont::SetFontStyle(FO_FONT_STYLE_STANDARD);
    CFont::SetScaleLang(sx, sy);
    CFont::SetOrientation(FO_LEFT);
    CFont::SetWrapx((float)RsGlobal.screenWidth);
    CFont::SetEdge(1);
    CFont::SetDropColor(CRGBA(0, 0, 0, 255));
    CFont::SetColor(CRGBA(172, 203, 241, 255));
    AsciiToGxtChar(ascii, gGxtString);
    const float maxWidth = menu->StretchX(240.0f);
    FitSingleLineFooterScale(gGxtString, maxWidth, &sx, &sy);
    // Mirror the helper footer margin so both corners share one baseline.
    CFont::PrintStringFromBottom(menu->StretchX(640.0f - HELPER_TEXT_X),
                                 RsGlobal.screenHeight - menu->StretchY(HELPER_TEXT_BOTTOM), gGxtString);
}

void PortFrontendHandleCancelButton(CMenuManager *menu, bool8 *goBackOneMenu)
{
    // Let B close menus or resume pause, except on map where it marks waypoints.
    if (!CPad::GetPad(0)->ButtonCircleJustDown())
        return;

    const Int8 screen = menu->PortCurrentScreen();
    if (screen == SCR_PAUSEMENU)
        menu->m_bWantsToCloseMenu = true;
    else if (screen != SCR_MAP && screen != SCR_MAINMENU && screen != SCR_SAVEGAMELIST &&
             screen != SCR_SAVE_AND_CHEAT_SCR && screen != SCR_SAVE_WARNING_SCR && screen != SCR_DELETE_WARNING &&
             screen != SCR_QUITTING_TO_OS)
    {
        menu->DisplayTheMouse = false;
        *goBackOneMenu = true;
    }
}

void PortFrontendReserveTxdSpace(PortFrontendTxdKind kind)
{
    switch (kind)
    {
    case PORT_FRONTEND_TXD_1:
        ReserveFrontendTextureSpace("models/fronten1.txd", FRONTEND1_TXD_SIZE, kFrontend1ProbeBytes);
        break;
    case PORT_FRONTEND_TXD_PC:
        ReserveFrontendTextureSpace("models/fronten_pc.txd", FRONTEND_PC_TXD_SIZE, FRONTEND_PC_TXD_SIZE);
        break;
    case PORT_FRONTEND_TXD_2:
        ReserveFrontendTextureSpace("models/fronten2.txd", kFrontend2PoolBytes, kFrontend2ProbeBytes);
        break;
    case PORT_FRONTEND_TXD_3:
        ReserveFrontendTextureSpace("models/fronten3.txd", kFrontend3PoolBytes, kFrontend2ProbeBytes);
        break;
    }
}

void PortSetMenuTierScale(PortUiFrontendTier tier, bool useLangScale)
{
    float sx = 0.0f;
    float sy = 0.0f;
    PortUiFrontendFontScale(tier, (float)RsGlobal.screenWidth, (float)RsGlobal.screenHeight, &sx, &sy);
    if (useLangScale)
        CFont::SetScaleLang(sx, sy);
    else
        CFont::SetScale(sx, sy);
}

void PortPrintFitInBox(float x, float y, char *text, PortUiFrontendTier tier, float maxWidth)
{
    float sx = 0.0f;
    float sy = 0.0f;
    PortUiFrontendFontScale(tier, (float)RsGlobal.screenWidth, (float)RsGlobal.screenHeight, &sx, &sy);
    CFont::SetScale(sx, sy);
    float width = text ? CFont::GetStringWidth(text, true, false) : 0.0f;
    PortUiFitScaleUniform(maxWidth, width, &sx, &sy);
    CFont::SetScale(sx, sy);
    CFont::PrintString(x, y, text);
}

char *PortFrontendGetScreenTitle(const char *titleKey)
{
    // Supply 3DS screen titles directly without modifying original PC GXT archives.
    static const PortTextOverride kScreenTitles[] = {
        {"3DS_DSH", "menu.screen.display_hud"},
        {"3DS_GFX", "menu.screen.graphics"},
        {"3DS_VFX", "menu.screen.effects_shadows"},
        {"3DS_WLD", "menu.screen.world_limits"},
        {"3DS_PRF", "menu.screen.3d_performance"},
        {"3DS_STM", "menu.screen.stick_mapping"},
        {"3DS_CHT", "menu.screen.cheats"},
        {"3DS_BNR", "menu.screen.banner"},
        {"3DS_EDT", "menu.screen.edition"},
    };
    for (size_t i = 0; i < sizeof(kScreenTitles) / sizeof(kScreenTitles[0]); i++)
    {
        if (strcmp(titleKey, kScreenTitles[i].key) == 0)
        {
            AsciiToGxtChar(PortLocGet(kScreenTitles[i].label), gGxtString);
            return gGxtString;
        }
    }
    return TheText.Get(titleKey);
}

char *PortFrontendGetTextOverride(const char *textKey)
{
    if (!textKey)
        return NULL;
    if (strcmp(textKey, "3DS_LSV") == 0)
    {
        static const char kSaveMismatchKey[] = "menu.text.save_script_mismatch";
        const char *text = PortLocGet(kSaveMismatchKey);
        // Fall back to English when the localization table does not define this key yet.
        if (!text || !text[0] || strcmp(text, kSaveMismatchKey) == 0)
            text = "Save file belongs to a different game version (PC/PS2) and cannot be loaded.";
        AsciiToGxtChar(text, gGxtString);
        return gGxtString;
    }
    // Replace PC-specific User Track prompts and add SD save-read error text.
    static const PortTextOverride kTextOverrides[] = {
        {"FEA_SUB", "menu.text.user_tracks_sub"},
        {"FEA_SMP", "menu.text.user_tracks_scan"},
        {"3DS_LRD", "menu.text.save_read_error"},
        {"FEM_SLN", "save.new_file"},
        {"FEM_SLE", "save.none_present"},
    };
    for (size_t i = 0; i < sizeof(kTextOverrides) / sizeof(kTextOverrides[0]); i++)
    {
        if (strcmp(textKey, kTextOverrides[i].key) == 0)
        {
            AsciiToGxtChar(PortLocGet(kTextOverrides[i].label), gGxtString);
            return gGxtString;
        }
    }
    return NULL;
}

void PortFrontendSetEntryFont(Int8 screen, int8 textType, uint8 action)
{
    const bool isSlot = textType >= TI_SLOT1 && textType <= TI_SLOT8;
    const bool isCompact = isSlot || textType == TI_MPACK || (screen == SCR_STATS && action == MENUOPT_SCROLL_STATS);
    CFont::SetFontStyle(FO_FONT_STYLE_SPACEAGE);
    if (isCompact)
    {
        CFont::SetEdge(isSlot ? 1 : 2);
        PortSetMenuTierScale(PORT_UI_TIER_MENU_COMPACT, false);
    }
    else
    {
        PortSetMenuTierScale(PORT_UI_TIER_MENU_PRIMARY, false);
        CFont::SetEdge(2);
    }
    CFont::SetDropColor(CRGBA(0, 0, 0, 255));
}

bool PortFrontendGetEntryLabel(const CMenuManager *menu, Int32 optionIndex, char **outLabel)
{
    // Supply 3DS menu entry labels directly without modifying original PC GXT files.
    const char *name = aScreens[menu->PortCurrentScreen()].m_aEntries[optionIndex].m_szName;
    if (strcmp(name, "3DS_UPD") == 0)
    {
        AsciiToGxtChar(PortLocGet("menu.opt.check_updates"), gGxtString);
        *outLabel = gGxtString;
        if (!menu->m_MainMenu)
        {
            const bool isSelected = optionIndex == menu->CurrentOption && menu->InOptionsMenu;
            CFont::SetColor(isSelected ? CRGBA(108, 128, 148, 255) : CRGBA(54, 66, 80, 255));
        }
        return true;
    }
    if (strcmp(name, "3DS_UAV") == 0)
    {
        AsciiToGxtChar(PortLocGet("menu.opt.update_available"), gGxtString);
        *outLabel = gGxtString;
        if (optionIndex != menu->CurrentOption)
            CFont::SetColor(CRGBA(214, 179, 98, 255));
        return true;
    }
    if (strcmp(name, "3DS_ESW") == 0)
    {
        AsciiToGxtChar(PortLocGet(PortDataIsPs2() ? "menu.opt.switch_to_pc" : "menu.opt.switch_to_ps2"), gGxtString);
        *outLabel = gGxtString;
        PortUpdateStatus status;
        PortUpdateGetStatus(&status);
        const bool busy = status.state == PORT_UPDATE_DOWNLOADING || status.state == PORT_UPDATE_VERIFYING ||
                          status.state == PORT_UPDATE_INSTALLING || status.state == PORT_UPDATE_READY_RESTART;
        if (!status.isCia || busy)
        {
            const bool isSelected = optionIndex == menu->CurrentOption && menu->InOptionsMenu;
            CFont::SetColor(isSelected ? CRGBA(108, 128, 148, 255) : CRGBA(54, 66, 80, 255));
        }
        return true;
    }

    static const PortTextOverride kEntryLabels[] = {
        {"3DS_RTM", "menu.pause.retry_mission"},
        {"3DS_CHT", "menu.title.cheats"},
        {"3DS_FPS", "menu.opt.fps_counter"},
        {"3DS_S3D", "menu.opt.stereo_3d"},
        {"3DS_DSH", "menu.title.display_hud"},
        {"3DS_GFX", "menu.title.graphics"},
        {"3DS_VFX", "menu.title.effects_shadows"},
        {"3DS_WLD", "menu.title.world_limits"},
        {"3DS_PRF", "menu.title.3d_performance"},
        {"3DS_GPR", "menu.opt.gfx_preset"},
        {"3DS_WPR", "menu.opt.game_preset"},
        {"3DS_RMD", "menu.opt.restore_model_defaults"},
        {"3DS_CNL", "menu.opt.cancel_changes"},
        {"3DS_LGT", "menu.opt.lighting"},
        {"3DS_SHD", "menu.opt.shadows"},
        {"3DS_BLM", "menu.opt.bloom"},
        {"3DS_RTS", "menu.opt.player_shadow"},
        {"3DS_FGL", "menu.opt.ped_frag_light"},
        {"3DS_WSH", "menu.opt.world_shadows"},
        {"3DS_MFX", "menu.opt.car_reflections"},
        {"3DS_HTH", "menu.opt.heat_haze"},
        {"3DS_SKY", "menu.opt.sky_cut"},
        {"3DS_WLM", "menu.opt.world_limits"},
        {"3DS_PDD", "menu.opt.ped_density"},
        {"3DS_VHD", "menu.opt.veh_density"},
        {"3DS_FST", "menu.opt.far_stagger"},
        {"3DS_WPC", "menu.opt.reset_pc"},
        {"3DS_WP2", "menu.opt.reset_ps2"},
        {"3DS_MIP", "menu.opt.mip_filter"},
        {"3DS_BMR", "menu.opt.bottom_map_rate"},
        {"3DS_FNT", "menu.opt.font_outline"},
        {"3DS_HQT", "menu.opt.hq_textures"},
        {"3DS_GSK", "menu.opt.gpu_skinning"},
        {"3DS_BOT", "menu.opt.bottom_screen"},
        {"3DS_THU", "menu.opt.top_hud"},
        {"3DS_T2D", "menu.opt.top_2d_mode"},
        {"FED_BRI", "menu.opt.top_brightness"},
        {"3DS_BBR", "menu.opt.bottom_brightness"},
        {"3DS_CPS", "menu.opt.cpad_sens"},
        {"3DS_CSS", "menu.opt.cstick_sens"},
        {"3DS_CSD", "menu.opt.cstick_deadzone"},
        {"3DS_SCV", "menu.opt.stick_curve"},
        {"3DS_VCM", "menu.opt.vehicle_camera"},
        {"3DS_FCM", "menu.opt.foot_camera"},
        {"3DS_SCD", "menu.opt.swap_cstick_dpad"},
        {"3DS_CPP", "menu.opt.circle_pad_pro"},
        {"3DS_TDB", "menu.opt.touch_debounce"},
        {"3DS_GYR", "menu.opt.gyro_aim"},
        {"3DS_GYS", "menu.opt.gyro_sens"},
        {"3DS_GYL", "menu.opt.gyro_lock_break"},
        {"3DS_GYC", "menu.title.calibrate_gyro"},
        {"3DS_BTM", "menu.title.buttons"},
        {"3DS_STM", "menu.title.stick_mapping"},
        {"3DS_SPR", "menu.opt.stick_layout"},
        {"3DS_AMX", "menu.opt.move_steer_x"},
        {"3DS_AMY", "menu.opt.move_lean_y"},
        {"3DS_ACX", "menu.opt.camera_aim_x"},
        {"3DS_ACY", "menu.opt.camera_aim_y"},
        {"3DS_IMX", "menu.opt.invert_move_x"},
        {"3DS_IMY", "menu.opt.invert_move_y"},
        {"3DS_ICX", "menu.opt.invert_camera_x"},
        {"3DS_ICY", "menu.opt.invert_camera_y"},
        {"3DS_DAL", "menu.opt.all_controls"},
        {"3DS_DBT", "menu.opt.only_buttons"},
        {"3DS_BNR", "menu.opt.banner"},
        {"3DS_BPR", "menu.opt.banner_preset"},
        {"3DS_BAP", "menu.opt.banner_apply"},
        {"3DS_EDT", "menu.opt.edition"},
        {"3DS_ERM", "menu.opt.edition_remember"},
    };
    for (size_t i = 0; i < sizeof(kEntryLabels) / sizeof(kEntryLabels[0]); i++)
    {
        if (strcmp(name, kEntryLabels[i].key) == 0)
        {
            AsciiToGxtChar(PortLocGet(kEntryLabels[i].label), gGxtString);
            *outLabel = gGxtString;
            const bool dimShadowRow = !GetVfxShadows() && (strcmp(name, "3DS_RTS") == 0 || strcmp(name, "3DS_WSH") == 0);
            const bool dimStereoRow =
                PortFrontendConsoleModel() == PORT_CONSOLE_OLD_3DS && strcmp(name, "3DS_S3D") == 0;
            const bool dimTop2DRow = GetStereo3D() && strcmp(name, "3DS_T2D") == 0;
            const bool dimRetryRow = strcmp(name, "3DS_RTM") == 0 &&
                                     (!PortMissionRetryAvailable() || CCutsceneMgr::IsCutsceneRunning() ||
                                      CCutsceneMgr::IsCutsceneProcessing() || TheCamera.m_WideScreenOn);
            if (dimShadowRow || dimStereoRow || dimTop2DRow || dimRetryRow)
            {
                const bool isSelected = optionIndex == menu->CurrentOption && menu->InOptionsMenu;
                CFont::SetColor(isSelected ? CRGBA(108, 128, 148, 255) : CRGBA(54, 66, 80, 255));
            }
            return true;
        }
    }
    return false;
}

char *PortFrontendGetOptionValue(uint8 action, char *printBuf)
{
    switch (action)
    {
    case MENUOPT_ONOFF_FPS_COUNTER:
        return TheText.Get(GetFpsCounter() ? "FEM_ON" : "FEM_OFF");
    case MENUOPT_ONOFF_STEREO_3D:
        if (PortFrontendConsoleModel() == PORT_CONSOLE_OLD_3DS)
        {
            AsciiToGxtChar(PortLocGet("val.new_3ds_only"), printBuf);
            return printBuf;
        }
        return TheText.Get(GetStereo3D() ? "FEM_ON" : "FEM_OFF");
    case MENUOPT_SLIDER_LOD:
    {
        char text[16];
        sprintf(text, "%d%%", (int)(FrontEndMenuManager.m_PrefsLOD * 100.0f + 0.5f));
        AsciiToGxtChar(text, printBuf);
        return printBuf;
    }
    case MENUOPT_3DS_GFX_PRESET:
    {
        static const char *const kPresetKeys[3] = {"val.pc", "val.ps2", "val.custom"};
        const PortSettingsPreset preset = PortFrontendDetectGraphicsPreset(&FrontEndMenuManager);
        AsciiToGxtChar(PortLocGet(kPresetKeys[(int)preset]), printBuf);
        return printBuf;
    }
    case MENUOPT_3DS_GAME_PRESET:
    {
        static const char *const kPresetKeys[3] = {"val.pc", "val.ps2", "val.custom"};
        const PortSettingsPreset preset = PortFrontendDetectGameplayPreset();
        AsciiToGxtChar(PortLocGet(kPresetKeys[(int)preset]), printBuf);
        return printBuf;
    }
    case MENUOPT_ONOFF_BLOOM:
        return TheText.Get(GetVfxBloom() ? "FEM_ON" : "FEM_OFF");
    case MENUOPT_ONOFF_SHADOWS:
        return TheText.Get(GetVfxShadows() ? "FEM_ON" : "FEM_OFF");
    case MENUOPT_ONOFF_RT_SHADOW:
        return TheText.Get(GetVfxRealTimeShadow() ? "FEM_ON" : "FEM_OFF");
    case MENUOPT_ONOFF_FRAG_LIGHT:
        return TheText.Get(GetVfxFragLighting() ? "FEM_ON" : "FEM_OFF");
    case MENUOPT_3DS_WORLD_SHADOWS:
    {
        static const char *const kWorldShadowKeys[PORT_WORLD_SHADOW_COUNT] = {"common.off", "val.shadow_atlas",
                                                                              "val.shadow_stencil"};
        const int32 mode = PortSettingsSanitizeWorldShadows(GetWorldShadows());
        AsciiToGxtChar(PortLocGet(kWorldShadowKeys[mode]), printBuf);
        return printBuf;
    }
    case MENUOPT_ONOFF_MATFX_ENV:
        return TheText.Get(GetVfxMatFxEnv() ? "FEM_ON" : "FEM_OFF");
    case MENUOPT_ONOFF_HEAT_HAZE:
        return TheText.Get(GetVfxHeatHaze() ? "FEM_ON" : "FEM_OFF");
    case MENUOPT_3DS_SKY_CUT:
        AsciiToGxtChar(PortLocGet(GetSkyCut() == PORT_SKY_CUT_REDUCED ? "val.sky_reduced" : "val.full"), printBuf);
        return printBuf;
    case MENUOPT_3DS_WORLD_LIMITS:
        AsciiToGxtChar(PortLocGet(GetWorldLimits() == PORT_WORLD_LIMITS_PS2 ? "val.ps2" : "val.pc"), printBuf);
        return printBuf;
    case MENUOPT_SLIDER_PED_DENSITY:
    {
        char text[16];
        sprintf(text, "%d%%", (int)GetPedDensity());
        AsciiToGxtChar(text, printBuf);
        return printBuf;
    }
    case MENUOPT_SLIDER_VEH_DENSITY:
    {
        char text[16];
        sprintf(text, "%d%%", (int)GetVehicleDensity());
        AsciiToGxtChar(text, printBuf);
        return printBuf;
    }
    case MENUOPT_ONOFF_FAR_STAGGER:
        return TheText.Get(GetFarStagger() ? "FEM_ON" : "FEM_OFF");
    case MENUOPT_3DS_MIP_FILTER:
        AsciiToGxtChar(PortLocGet(GetMipFilter() == PORT_MIP_FILTER_BILINEAR ? "val.mip_bilinear" : "val.mip_trilinear"),
                       printBuf);
        return printBuf;
    case MENUOPT_3DS_BOTTOM_RATE:
        AsciiToGxtChar(PortLocGet(GetBottomMapRate() == PORT_BOTTOM_MAP_RATE_6HZ ? "val.rate_6hz" : "val.full"),
                       printBuf);
        return printBuf;
    case MENUOPT_3DS_FONT_OUTLINE:
        AsciiToGxtChar(PortLocGet(GetFontOutline() == PORT_FONT_EDGE_4WAY ? "val.font_4way" : "val.font_8way"),
                       printBuf);
        return printBuf;
    case MENUOPT_ONOFF_HQ_TEXTURES:
        return TheText.Get(GetVfxHqTextures() ? "FEM_ON" : "FEM_OFF");
    case MENUOPT_ONOFF_GPU_SKIN:
        return TheText.Get(GetVfxGpuSkinning() ? "FEM_ON" : "FEM_OFF");
    case MENUOPT_3DS_LIGHTING:
        AsciiToGxtChar(PortLocGet(GetLighting() == PORT_LIGHTING_PS2 ? "val.ps2" : "val.pc"), printBuf);
        return printBuf;
    case MENUOPT_3DS_BOTTOM_SCREEN:
    {
        static const char *const kModeKeys[PORT_BOTTOM_MODE_COUNT] = {
            "val.bottom_full_map", "val.bottom_grove_split", "val.bottom_panorama", "common.off",
            "val.bottom_touch_sticks", "val.bottom_old_3ds", "val.bottom_shoulder_map"};
        int32 mode = GetBottomScreenMode();
        if (mode < 0 || mode >= PORT_BOTTOM_MODE_COUNT)
            mode = 0;
        AsciiToGxtChar(PortLocGet(kModeKeys[mode]), printBuf);
        return printBuf;
    }
    case MENUOPT_3DS_TOP_HUD:
    {
        static const char *const kTopHudKeys[3] = {"val.auto", "val.full", "val.minimal"};
        int32 mode = GetTopHudMode();
        if (mode < 0 || mode > 2)
            mode = 0;
        AsciiToGxtChar(PortLocGet(kTopHudKeys[mode]), printBuf);
        return printBuf;
    }
    case MENUOPT_3DS_TOP_2D:
        if (GetStereo3D())
        {
            AsciiToGxtChar(PortLocGet("val.top2d_400"), printBuf);
            return printBuf;
        }
        AsciiToGxtChar(PortLocGet(GetTop2DMode() == PORT_TOP_2D_WIDE_800 ? "val.top2d_800" : "val.top2d_400"),
                       printBuf);
        return printBuf;
    case MENUOPT_SLIDER_CPAD_SENS:
    {
        char text[16];
        sprintf(text, "%d%%", (int)GetCirclePadSensitivity());
        AsciiToGxtChar(text, printBuf);
        return printBuf;
    }
    case MENUOPT_SLIDER_CSTICK_SENS:
    {
        char text[16];
        sprintf(text, "%d%%", (int)GetCStickSensitivity());
        AsciiToGxtChar(text, printBuf);
        return printBuf;
    }
    case MENUOPT_SLIDER_CSTICK_DEADZONE:
    {
        char text[16];
        sprintf(text, "%d%%", (int)GetCStickDeadzone());
        AsciiToGxtChar(text, printBuf);
        return printBuf;
    }
    case MENUOPT_STICK_CURVE:
    {
        static const char *const kStickCurveKeys[PORT_3DS_STICK_CURVE_COUNT] = {"val.curve_linear", "val.curve_smooth",
                                                                                "val.curve_fine"};
        int32 mode = Port3dsClampStickCurve(GetStickCurve());
        AsciiToGxtChar(PortLocGet(kStickCurveKeys[mode]), printBuf);
        return printBuf;
    }
    case MENUOPT_3DS_STICK_PRESET:
    {
        static const char *const kPresetKeys[3] = {"val.sticks_default", "val.sticks_swapped", "val.sticks_custom"};
        AsciiToGxtChar(PortLocGet(kPresetKeys[Port3dsGetStickPreset(PortControlMap())]), printBuf);
        return printBuf;
    }
    case MENUOPT_3DS_AXIS_MOVE_X:
    case MENUOPT_3DS_AXIS_MOVE_Y:
    case MENUOPT_3DS_AXIS_CAMERA_X:
    case MENUOPT_3DS_AXIS_CAMERA_Y:
        AsciiToGxtChar(Port3dsAxisSourceName(PortControlMap().axes[action - MENUOPT_3DS_AXIS_MOVE_X]), printBuf);
        return printBuf;
    case MENUOPT_3DS_INVERT_MOVE_X:
    case MENUOPT_3DS_INVERT_MOVE_Y:
    case MENUOPT_3DS_INVERT_CAMERA_X:
    case MENUOPT_3DS_INVERT_CAMERA_Y:
        AsciiToGxtChar(Port3dsInversionName(PortControlMap(), action - MENUOPT_3DS_INVERT_MOVE_X), printBuf);
        return printBuf;
    case MENUOPT_3DS_VEHICLE_CAMERA:
    {
        static const char *const kVehicleCameraKeys[PORT_VEHICLE_CAMERA_COUNT] = {"val.auto", "val.cam_free",
                                                                                  "val.cam_free_tank"};
        AsciiToGxtChar(PortLocGet(kVehicleCameraKeys[GetVehicleCamera()]), printBuf);
        return printBuf;
    }
    case MENUOPT_3DS_FOOT_CAMERA:
        AsciiToGxtChar(PortLocGet(GetFootCamera() == PORT_FOOT_CAMERA_FREE ? "val.cam_free" : "val.auto"), printBuf);
        return printBuf;
    case MENUOPT_3DS_SWAP_CSTICK_DPAD:
        return TheText.Get(GetSwapCStickDpad() ? "FEM_ON" : "FEM_OFF");
    case MENUOPT_3DS_CIRCLE_PAD_PRO:
        return TheText.Get(GetCirclePadPro() ? "FEM_ON" : "FEM_OFF");
    case MENUOPT_3DS_TOUCH_DEBOUNCE:
    {
        const char *label = PortTouchDebounceStepLabel(GetTouchDebounce());
        AsciiToGxtChar(label ? label : PortLocGet("common.off"), printBuf);
        return printBuf;
    }
    case MENUOPT_GYRO_AIM:
    {
        // Indexed by the stored value.
        static const char *const kGyroAimKeys[3] = {"common.off", "val.gyro_foot_tank", "val.gyro_on_foot"};
        AsciiToGxtChar(PortLocGet(kGyroAimKeys[GetGyroAimMode()]), printBuf);
        return printBuf;
    }
    case MENUOPT_SLIDER_GYRO_SENS:
    {
        char text[16];
        sprintf(text, "%d%%", (int)GetGyroSensitivity());
        AsciiToGxtChar(text, printBuf);
        return printBuf;
    }
    case MENUOPT_GYRO_LOCK_BREAK:
    {
        static const char *const kLockBreakKeys[4] = {"common.off", "val.lock_small", "val.lock_medium",
                                                      "val.lock_large"};
        AsciiToGxtChar(PortLocGet(kLockBreakKeys[GetGyroLockBreak()]), printBuf);
        return printBuf;
    }
    case MENUOPT_3DS_BANNER_PRESET:
    {
        const int preset = GetBannerPreset() == PORT_BANNER_PRESET_DEFAULT
                               ? PORT_BANNER_PRESET_DEFAULT
                               : PORT_BANNER_PRESET_GROVE_STREET;
        AsciiToGxtChar(PortLocGet(PortBannerPresetLocKey(preset)), printBuf);
        return printBuf;
    }
    case MENUOPT_3DS_EDITION_REMEMBER:
    {
        const PortDataRootChoice activeChoice = PortDataIsPs2() ? PORT_DATA_CHOICE_PS2 : PORT_DATA_CHOICE_PC;
        return TheText.Get(PortDataGetRememberedChoice() == activeChoice ? "FEM_ON" : "FEM_OFF");
    }
    default:
        return NULL;
    }
}

void PortFrontendDrawEntryStrings(CMenuManager *menu, const sMenuEntry &entry, char *mainStr, char *extraStr)
{
    float mainPrintedWidth = 0.0f;
    const uint8 entryAction = entry.m_nAction;
    const bool isLabeledSlider =
        entryAction == MENUOPT_SLIDER_LOD || entryAction == MENUOPT_SLIDER_PED_DENSITY ||
        entryAction == MENUOPT_SLIDER_VEH_DENSITY || entryAction == MENUOPT_SLIDER_CPAD_SENS ||
        entryAction == MENUOPT_SLIDER_CSTICK_SENS || entryAction == MENUOPT_SLIDER_CSTICK_DEADZONE ||
        entryAction == MENUOPT_SLIDER_GYRO_SENS;
    const bool isSliderEntry =
        isLabeledSlider || entryAction == MENUOPT_SLIDER_BRIGHTNESS ||
        entryAction == MENUOPT_3DS_BOTTOM_BRIGHTNESS || entryAction == MENUOPT_SLIDER_MUSICVOLUME ||
        entryAction == MENUOPT_SLIDER_SFXVOLUME || entryAction == MENUOPT_SLIDER_LOD ||
        entryAction == MENUOPT_SLIDER_MS_SPD_HORIZONTAL;
    if (mainStr)
    {
        if (extraStr && entry.m_nTextType >= TI_SLOT1 && entry.m_nTextType <= TI_SLOT8)
        {
            CFont::SetScale(menu->StretchX(0.62f), menu->StretchY(1.05f));
            float extraWidth = CFont::GetStringWidth(extraStr, true, false);
            float sx = 0.0f;
            float sy = 0.0f;
            PortUiFrontendFontScale(PORT_UI_TIER_MENU_COMPACT, (float)RsGlobal.screenWidth,
                                    (float)RsGlobal.screenHeight, &sx, &sy);
            CFont::SetScale(sx, sy);
            float availNameWidth =
                RsGlobal.screenWidth - menu->StretchX(MENU_SLOT_X + MENU_VALUE_RIGHT_MARGIN + 16.0f) - extraWidth;
            float nameWidth = CFont::GetStringWidth(mainStr, true, false);
            PortUiFitScaleUniform(availNameWidth, nameWidth, &sx, &sy);
            CFont::SetScale(sx, sy);
        }
        else if (isLabeledSlider || (!extraStr && isSliderEntry))
        {
            float sx = 0.0f;
            float sy = 0.0f;
            PortUiFrontendFontScale(PORT_UI_TIER_MENU_PRIMARY, (float)RsGlobal.screenWidth,
                                    (float)RsGlobal.screenHeight, &sx, &sy);
            CFont::SetScale(sx, sy);
            const float sliderStartX = isLabeledSlider ? kLabeledSliderX : SLIDER_X;
            float availMainWidth = menu->StretchX(sliderStartX - (float)entry.m_nX - 16.0f);
            if (availMainWidth > 0.0f)
            {
                float mainWidth = CFont::GetStringWidth(mainStr, true, false);
                PortUiFitScaleUniform(availMainWidth, mainWidth, &sx, &sy);
                CFont::SetScale(sx, sy);
            }
        }
        else if (extraStr && entry.m_nAlign == MENU_ALIGN_LEFT)
        {
            const CFontDetails savedMainDetails = CFont::GetDetails();
            const PortUiFrontendTier extraTier =
                (entry.m_nAction == MENUOPT_CHANNEL) ? PORT_UI_TIER_MENU_COMPACT : PORT_UI_TIER_MENU_PRIMARY;
            float exSx = 0.0f;
            float exSy = 0.0f;
            PortUiFrontendFontScale(extraTier, (float)RsGlobal.screenWidth, (float)RsGlobal.screenHeight, &exSx, &exSy);
            CFont::SetFontStyle(FO_FONT_STYLE_SPACEAGE);
            CFont::SetEdge(1);
            CFont::SetScale(exSx, exSy);
            float extraWidth = CFont::GetStringWidth(extraStr, true, false);
            CFont::SetDetails(savedMainDetails);

            const float rowSpan = RsGlobal.screenWidth - menu->StretchX((float)entry.m_nX + MENU_VALUE_RIGHT_MARGIN);
            const float maxExtraReserve = rowSpan * 0.42f;
            if (extraWidth > maxExtraReserve)
                extraWidth = maxExtraReserve;
            const float availMainWidth = rowSpan - extraWidth - menu->StretchX(18.0f);
            if (availMainWidth > 0.0f)
            {
                float mainWidth = CFont::GetStringWidth(mainStr, true, false);
                if (mainWidth > availMainWidth)
                {
                    float sx = savedMainDetails.ScaleX;
                    float sy = savedMainDetails.ScaleY;
                    PortUiFitScaleUniform(availMainWidth, mainWidth, &sx, &sy);
                    CFont::SetScale(sx, sy);
                }
            }
        }
        else if (!extraStr && entry.m_nAlign == MENU_ALIGN_CENTRE)
        {
            const CFontDetails savedMainDetails = CFont::GetDetails();
            const float availCentreWidth = menu->StretchX(500.0f);
            const float mainWidth = CFont::GetStringWidth(mainStr, true, false);
            if (mainWidth > availCentreWidth)
            {
                float sx = savedMainDetails.ScaleX;
                float sy = savedMainDetails.ScaleY;
                PortUiFitScaleUniform(availCentreWidth, mainWidth, &sx, &sy);
                CFont::SetScale(sx, sy);
            }
        }
        mainPrintedWidth = CFont::GetStringWidth(mainStr, true, false);
        CFont::PrintString(menu->StretchX(entry.m_nX), menu->StretchY(entry.m_nY), mainStr);
    }

    if (extraStr)
    {
        CFont::SetFontStyle(FO_FONT_STYLE_SPACEAGE);
        CFont::SetEdge(1);
        CFont::SetOrientation(FO_RIGHT);
        if (entry.m_nTextType >= TI_SLOT1 && entry.m_nTextType <= TI_SLOT8)
            CFont::SetScale(menu->StretchX(0.62f), menu->StretchY(1.05f));
        else
        {
            PortUiFrontendTier tier = (entry.m_nAction == MENUOPT_CHANNEL || isLabeledSlider)
                                          ? PORT_UI_TIER_MENU_COMPACT
                                          : PORT_UI_TIER_MENU_PRIMARY;
            float sx = 0.0f;
            float sy = 0.0f;
            PortUiFrontendFontScale(tier, (float)RsGlobal.screenWidth, (float)RsGlobal.screenHeight, &sx, &sy);
            CFont::SetScale(sx, sy);
            if (isLabeledSlider)
            {
                float availExtraWidth = RsGlobal.screenWidth - menu->StretchX(MENU_VALUE_RIGHT_MARGIN + 12.0f) -
                                        menu->StretchX(kLabeledSliderX + SLIDER_LENGTH);
                if (availExtraWidth > 0.0f)
                {
                    float extraWidth = CFont::GetStringWidth(extraStr, true, false);
                    PortUiFitScaleUniform(availExtraWidth, extraWidth, &sx, &sy);
                    CFont::SetScale(sx, sy);
                }
            }
            else if (mainStr && entry.m_nAlign == MENU_ALIGN_LEFT)
            {
                float availExtraWidth = RsGlobal.screenWidth - menu->StretchX(MENU_VALUE_RIGHT_MARGIN + 16.0f) -
                                        (menu->StretchX(entry.m_nX) + mainPrintedWidth);
                if (availExtraWidth > 0.0f)
                {
                    float extraWidth = CFont::GetStringWidth(extraStr, true, false);
                    PortUiFitScaleUniform(availExtraWidth, extraWidth, &sx, &sy);
                    CFont::SetScale(sx, sy);
                }
            }
        }
        CFont::PrintString(RsGlobal.screenWidth - menu->StretchX(MENU_VALUE_RIGHT_MARGIN), menu->StretchY(entry.m_nY),
                           extraStr);
    }
}

void PortFrontendDrawSlider(CMenuManager *menu, const sMenuEntry &entry)
{
    int32 yPos = entry.m_nY - 1;
    float sliderX = SLIDER_X;
    float value = 0.0f;
    switch (entry.m_nAction)
    {
    case MENUOPT_SLIDER_BRIGHTNESS:
        value = menu->m_PrefsBrightness / BRIGHTNESS_MAX;
        break;
    case MENUOPT_3DS_BOTTOM_BRIGHTNESS:
        value = GetBottomBrightness() / (float)PORT_BOTTOM_BRIGHTNESS_MAX;
        break;
    case MENUOPT_SLIDER_MUSICVOLUME:
        value = menu->m_PrefsMusicVolume / (float)VOLUME_MAX;
        break;
    case MENUOPT_SLIDER_SFXVOLUME:
        value = menu->m_PrefsSfxVolume / (float)VOLUME_MAX;
        break;
    case MENUOPT_SLIDER_LOD:
        sliderX = kLabeledSliderX;
        value = (menu->m_PrefsLOD - PORT_DRAW_DISTANCE_MIN) / (PORT_DRAW_DISTANCE_MAX - PORT_DRAW_DISTANCE_MIN);
        if (value < 0.0f)
            value = 0.0f;
        if (value > 1.0f)
            value = 1.0f;
        break;
    case MENUOPT_SLIDER_PED_DENSITY:
        sliderX = kLabeledSliderX;
        value = (GetPedDensity() - PORT_DENSITY_MIN) / (float)(PORT_DENSITY_MAX - PORT_DENSITY_MIN);
        break;
    case MENUOPT_SLIDER_VEH_DENSITY:
        sliderX = kLabeledSliderX;
        value = (GetVehicleDensity() - PORT_DENSITY_MIN) / (float)(PORT_DENSITY_MAX - PORT_DENSITY_MIN);
        break;
    case MENUOPT_SLIDER_MS_SPD_HORIZONTAL:
    {
        yPos = SLIDER_Y;
        float pos = (MOUSE_ACCEL_SLIDER_POSITIONS - 1) +
                    MOUSE_ACCEL_STEPS_PER_DOUBLING *
                        CMaths::Log10(CCamera::m_fMouseAccelHorzntl / MAX_HORIZ_MOUSE_ACCEL) / CMaths::Log10(2.0f);
        value = (pos + 1.0f) / MOUSE_ACCEL_SLIDER_POSITIONS;
        break;
    }
    case MENUOPT_SLIDER_CPAD_SENS:
        sliderX = kLabeledSliderX;
        value = (GetCirclePadSensitivity() - PORT_3DS_CPAD_SENS_MIN) /
                (float)(PORT_3DS_CPAD_SENS_MAX - PORT_3DS_CPAD_SENS_MIN);
        break;
    case MENUOPT_SLIDER_CSTICK_SENS:
        sliderX = kLabeledSliderX;
        value = (GetCStickSensitivity() - PORT_3DS_CSTICK_SENS_MIN) /
                (float)(PORT_3DS_CSTICK_SENS_MAX - PORT_3DS_CSTICK_SENS_MIN);
        break;
    case MENUOPT_SLIDER_CSTICK_DEADZONE:
        sliderX = kLabeledSliderX;
        value = (GetCStickDeadzone() - PORT_3DS_CSTICK_DEADZONE_MIN) /
                (float)(PORT_3DS_CSTICK_DEADZONE_MAX - PORT_3DS_CSTICK_DEADZONE_MIN);
        break;
    case MENUOPT_SLIDER_GYRO_SENS:
        sliderX = kLabeledSliderX;
        value = (GetGyroSensitivity() - PORT_GYRO_SENS_MIN) / (float)(PORT_GYRO_SENS_MAX - PORT_GYRO_SENS_MIN);
        break;
    default:
        return;
    }
    menu->DisplaySlider(menu->StretchX(sliderX), menu->StretchY(yPos), menu->StretchY(SLIDER_START_HEIGHT),
                        menu->StretchY(SLIDER_END_HEIGHT), menu->StretchX(SLIDER_LENGTH), value,
                        menu->StretchX(SLIDER_SEGMENT_WIDTH));
}

void PortFrontendPrintRadioStationList(CMenuManager *menu)
{
    // Center all 12 radio icons including User Track Player across the 640-wide canvas.
    for (uint8 c = RS_CLASSIC_HIP_HOP; c < RS_OFF; c++)
    {
        if (menu->m_PrefsRadioStation != c)
        {
            float centerX = 61.5f + (c - RS_CLASSIC_HIP_HOP) * 47.0f;
            menu->FrontEndSprites[c].Draw(menu->StretchX(centerX - 17.0f), menu->StretchY(266.0f),
                                          menu->StretchX(34.0f), menu->StretchY(32.0f), CRGBA(255, 255, 255, 30));
        }
    }
    if (menu->m_PrefsRadioStation >= RS_CLASSIC_HIP_HOP && menu->m_PrefsRadioStation < RS_OFF)
    {
        float centerX = 61.5f + (menu->m_PrefsRadioStation - RS_CLASSIC_HIP_HOP) * 47.0f;
        menu->FrontEndSprites[menu->m_PrefsRadioStation].Draw(menu->StretchX(centerX - 25.0f), menu->StretchY(259.0f),
                                                              menu->StretchX(50.0f), menu->StretchY(46.0f),
                                                              CRGBA(255, 255, 255, 255));
    }
}

bool PortFrontendStepInput(bool up)
{
    static Port3dsMenuRepeat repeats[2];
    CPad *const pad = CPad::GetPad(0);
    // This read keeps the last stick position, so it may not be left out.
    const bool pushed = up ? pad->GetAnaloguePadUp() : pad->GetAnaloguePadDown();
    const bool pressed = pushed || (up ? pad->DPadUpJustDown() : pad->DPadDownJustDown());
    const int stick = up ? -pad->NewState.LeftStickY : pad->NewState.LeftStickY;
    const bool held = (up ? pad->NewState.DPadUp : pad->NewState.DPadDown) || stick > PAD_ANALOGUE_PAD_RELEASE;
    return Port3dsMenuStep(&repeats[up ? 0 : 1], pressed, held, GETTIMEINMILLISECONDS());
}

void PortFrontendSetDefaultPreferences(CMenuManager *menu, int8 screenToDefault)
{
    switch (screenToDefault)
    {
    case SCR_DISPLAY:
        menu->m_PrefsBrightness = BRIGHTNESS_DEFAULT;
        gamma.setGamma(GAMMA_DEFAULT, true);
        PortBottomBrightnessSet(PORT_BOTTOM_BRIGHTNESS_DEFAULT, true);
        menu->m_PrefsDisplayHud = true;
        menu->m_PrefsSavePhotosToGallery = true;
        menu->m_PrefsShowLegend = false;
        menu->m_PrefsRadarMode = 0;
        for (int32 i = 0; i < NUM_MAP_LEGEND_GROUPS; i++)
            menu->m_bShowLegendGroup[i] = true;
        menu->m_PrefsShowSubtitles = false;
        break;
    case SCR_DISPLAY_ADVANCED:
        g_fx.SetFxQuality(FX_QUALITY_HIGH);
        menu->m_PrefsLOD = LOD_DEFAULT;
        CRenderer::SetLodDistanceScale(menu->m_PrefsLOD);
        PortSettingsSetLiveDrawDistance(menu->m_PrefsLOD);
        menu->m_PrefsFrameLimiter = true;
        RsGlobal.maxFPS = 30;
        PortRenderSetFrameLimit(30);
        menu->m_PrefsMipMap = true;
        menu->m_PrefsAntiAliasing = 1;
        menu->m_PrefsAntiAliasingDisp = 1;
        menu->m_PrefsUseWideScreen = false;
        menu->m_PrefsResolutionDisp = menu->m_PrefsResolution;
        break;
    }
}

bool PortFrontendShouldSaveOnScreenSwitch(int8 prevScreen, int8 newScreen)
{
    return !(IsGraphicsMenuTree(prevScreen) && IsGraphicsMenuTree(newScreen));
}

void PortFrontendOnScreenSwitch(CMenuManager *menu, int8 prevScreen, int8 newScreen)
{
    // Snapshot Graphics state once upon entering Graphics from Options, preserving it across submenus.
    if (newScreen == SCR_DISPLAY_ADVANCED && !IsGraphicsMenuTree(prevScreen))
        CaptureGraphicsEditSnapshot(menu);
    else if (!IsGraphicsMenuTree(newScreen))
        gGraphicsEditSnapshot.valid = false;
}

bool PortFrontendHasPendingGraphicsEdit()
{
    return gGraphicsEditSnapshot.valid;
}

void PortFrontendDiscardPendingGraphicsEdit()
{
    RestoreGraphicsEditSnapshot(&FrontEndMenuManager);
}

void CMenuManager::SyncMainMenuUpdateEntry()
{
    sMenuEntry &entry = aScreens[SCR_MAINMENU].m_aEntries[3];
    if (m_MainMenu && PortUpdateHasAvailable())
    {
        entry.m_nAction = MENUOPT_UPDATE_OPEN;
        strcpy(entry.m_szName, "3DS_UAV");
        entry.m_nX = 0;
        entry.m_nY = 0;
    }
    else
    {
        entry.m_nAction = MENUOPT_NONE;
        entry.m_szName[0] = '\0';
        if (CurrentScreen == SCR_MAINMENU && CurrentOption >= 3)
            CurrentOption = 0;
    }
}

void CMenuManager::DrawUpdateScreen()
{
    PortUpdateStatus status;
    PortUpdateGetStatus(&status);

    UpdateUiAction actions[4];
    const char *labels[4];
    int actionCount = PortUpdateActions(status, actions, labels);
    CurrentOption = ResolveUpdateSelectedOption(actions, actionCount);

    CFont::SetBackground(false, false);
    CFont::SetProportional(true);
    CFont::SetWrapx(RsGlobal.screenWidth - StretchX(24.0f));
    CFont::SetRightJustifyWrap(StretchX(24.0f));
    CFont::SetCentreSize(StretchX(520.0f));

    // Title styling matching standard frontend menus.
    CFont::SetOrientation(FO_LEFT);
    CFont::SetFontStyle(FO_FONT_STYLE_BANK);
    PortSetMenuTierScale(PORT_UI_TIER_TITLE, false);
    CFont::SetEdge(1);
    CFont::SetColor(HudColour.GetRGBA(HUD_COLOUR_LIGHTBLUE));
    CFont::SetDropColor(HudColour.GetRGBA(HUD_COLOUR_BLACK));
    PrintAsciiLine(StretchX(MENU_TITLE_X), StretchY(MENU_TITLE_Y), PortLocGet("menu.screen.updates"));

    // Centered version, track, and transfer status block in subtitle body tier.
    CFont::SetOrientation(FO_CENTRE);
    CFont::SetFontStyle(FO_FONT_STYLE_STANDARD);
    PortSetMenuTierScale(PORT_UI_TIER_SUBTITLE_BODY, true);
    CFont::SetEdge(2);
    CFont::SetDropColor(CRGBA(0, 0, 0, 255));
    CFont::SetColor(CRGBA(172, 203, 241, 255));

    char line[224];
    snprintf(line, sizeof(line), PortLocGet("upd.current_fmt"),
             status.currentVersion[0] ? status.currentVersion : "0.0.0");
    PrintAsciiLine(StretchX(320.0f), StretchY(79.0f), line);

    if (status.latestVersion[0])
        snprintf(line, sizeof(line), PortLocGet("upd.latest_fmt"), status.latestVersion);
    else if (status.state == PORT_UPDATE_CHECKING)
        snprintf(line, sizeof(line), "%s", PortLocGet("upd.latest_checking"));
    else
        snprintf(line, sizeof(line), "%s", PortLocGet("upd.latest_none"));
    PrintAsciiLine(StretchX(320.0f), StretchY(104.0f), line);

    const bool isUnstable = status.channel == PORT_UPDATE_CHANNEL_UNSTABLE;
    CFont::SetColor(isUnstable ? CRGBA(226, 192, 99, 255) : CRGBA(172, 203, 241, 255));
    snprintf(line, sizeof(line),
             PortLocGet(isUnstable ? "upd.track_unstable_fmt" : "upd.track_fmt"),
             PortLocGet(isUnstable ? "upd.track.unstable" : "upd.track.stable"));
    PrintAsciiLine(StretchX(320.0f), StretchY(129.0f), line);

    const bool stagedCia = status.state == PORT_UPDATE_STAGED_CIA;
    const bool installFailed = stagedCia && !status.isDowngrade;
    if (status.state == PORT_UPDATE_ERROR || installFailed)
        CFont::SetColor(CRGBA(225, 110, 110, 255));
    else if (status.state == PORT_UPDATE_READY_RESTART || (stagedCia && status.isDowngrade))
        CFont::SetColor(CRGBA(115, 205, 120, 255));
    else
        CFont::SetColor(CRGBA(225, 225, 225, 255));

    const char *detail = status.detail[0] ? status.detail : "github.com/haritos90/gta-sa-3ds";
    char detailGxt[224];
    AsciiToGxtChar(detail, detailGxt);
    float detailSx = 0.0f;
    float detailSy = 0.0f;
    PortUiFrontendFontScale(PORT_UI_TIER_SUBTITLE_BODY, (float)RsGlobal.screenWidth, (float)RsGlobal.screenHeight,
                            &detailSx, &detailSy);
    CFont::SetScaleLang(detailSx, detailSy);
    float detailWidth = CFont::GetStringWidth(detailGxt, true, false);
    PortUiFitScaleUniform(StretchX(520.0f), detailWidth, &detailSx, &detailSy);
    CFont::SetScaleLang(detailSx, detailSy);
    CFont::SetCentreSize(StretchX(524.0f));
    Int16 detailLines = CFont::GetNumberLines(StretchX(320.0f), StretchY(154.0f), detailGxt);
    if (detailLines < 1)
        detailLines = 1;
    CFont::PrintString(StretchX(320.0f), StretchY(154.0f), detailGxt);

    float lineUnits = CFont::GetHeight() / (RsGlobal.screenHeight / DEFAULT_HUD_HEIGHT);
    float detailBottom = 154.0f + detailLines * lineUnits;
    PortSetMenuTierScale(PORT_UI_TIER_SUBTITLE_BODY, true);
    CFont::SetCentreSize(StretchX(520.0f));

    // A staged CIA also prints FBI instructions, plus any non-zero system code.
    if (stagedCia)
    {
        PortSetMenuTierScale(PORT_UI_TIER_HINT_FOOTER, true);
        CFont::SetCentreSize(StretchX(560.0f));
        CFont::SetColor(CRGBA(225, 225, 225, 255));
        AsciiToGxtChar(status.nextStep, detailGxt);
        const float stepY = detailBottom + 3.0f;
        Int16 stepLines = CFont::GetNumberLines(StretchX(320.0f), StretchY(stepY), detailGxt);
        if (stepLines < 1)
            stepLines = 1;
        CFont::PrintString(StretchX(320.0f), StretchY(stepY), detailGxt);
        detailBottom = stepY + stepLines * CFont::GetHeight() / (RsGlobal.screenHeight / DEFAULT_HUD_HEIGHT);
        if (status.installResult != 0)
        {
            CFont::SetColor(CRGBA(150, 160, 172, 255));
            snprintf(line, sizeof(line), PortLocGet("upd.code_fmt"), (unsigned)status.installResult);
            PrintAsciiLine(StretchX(320.0f), StretchY(detailBottom + 4.0f), line);
            detailBottom += 4.0f + CFont::GetHeight() / (RsGlobal.screenHeight / DEFAULT_HUD_HEIGHT);
        }
        PortSetMenuTierScale(PORT_UI_TIER_SUBTITLE_BODY, true);
        CFont::SetCentreSize(StretchX(520.0f));
    }

    // Centered segmented progress slider with separate numeric readout below.
    bool showBar = (status.state == PORT_UPDATE_DOWNLOADING || status.state == PORT_UPDATE_VERIFYING ||
                    status.state == PORT_UPDATE_INSTALLING);
    float barY = detailBottom + 14.0f;
    if (showBar)
    {
        float fraction = 0.0f;
        if (status.state == PORT_UPDATE_VERIFYING)
            fraction = 1.0f;
        else if (status.bytesTotal > 0)
            fraction = (float)status.bytesDone / (float)status.bytesTotal;
        if (fraction < 0.0f)
            fraction = 0.0f;
        if (fraction > 1.0f)
            fraction = 1.0f;
        int segWidth = (int)StretchX(10.0f);
        if (segWidth < 4)
            segWidth = 4;
        DisplaySlider(StretchX(180.0f), StretchY(barY), StretchY(8.0f), StretchY(22.0f), StretchX(280.0f), fraction,
                      segWidth);

        unsigned pct = (unsigned)(fraction * 100.0f + 0.5f);
        if (status.bytesTotal > 0)
            snprintf(line, sizeof(line), "%u%% (%u/%u KB)", pct, (unsigned)(status.bytesDone / 1024u),
                     (unsigned)(status.bytesTotal / 1024u));
        else
            snprintf(line, sizeof(line), "%u%%", pct);
        CFont::SetColor(CRGBA(172, 203, 241, 255));
        PrintAsciiLine(StretchX(320.0f), StretchY(barY + 28.0f), line);
    }

    // Warn local custom-branded builds before installing stock GitHub release art.
    float contentBottom = showBar ? (barY + 56.0f) : detailBottom;
    if (status.customBranding && status.state != PORT_UPDATE_READY_RESTART && !stagedCia)
    {
        CFont::SetFontStyle(FO_FONT_STYLE_STANDARD);
        CFont::SetOrientation(FO_CENTRE);
        CFont::SetCentreSize(StretchX(560.0f));
        PortSetMenuTierScale(PORT_UI_TIER_HINT_FOOTER, true);
        CFont::SetEdge(1);
        CFont::SetDropColor(CRGBA(0, 0, 0, 255));
        CFont::SetColor(CRGBA(226, 192, 99, 255));
        char warnGxt[224];
        AsciiToGxtChar(PortLocGet("upd.custom_warn_short"), warnGxt);
        float warnY = contentBottom + (showBar ? 6.0f : 10.0f);
        Int16 warnLines = CFont::GetNumberLines(StretchX(320.0f), StretchY(warnY), warnGxt);
        if (warnLines < 1)
            warnLines = 1;
        CFont::PrintString(StretchX(320.0f), StretchY(warnY), warnGxt);
        float warnLineUnits = CFont::GetHeight() / (RsGlobal.screenHeight / DEFAULT_HUD_HEIGHT);
        contentBottom = warnY + warnLines * warnLineUnits;
    }

    // Selectable menu actions using unified primary tier.
    CFont::SetCentreSize(RsGlobal.screenWidth);
    CFont::SetFontStyle(FO_FONT_STYLE_SPACEAGE);
    CFont::SetEdge(2);
    CFont::SetDropColor(CRGBA(0, 0, 0, 255));
    CFont::SetOrientation(FO_CENTRE);
    const PortUiFrontendTier actionTier = actionCount >= 4 ? PORT_UI_TIER_MENU_COMPACT : PORT_UI_TIER_MENU_PRIMARY;
    const float actionStep = actionCount >= 4 ? 30.0f : 38.0f;
    float baseY = showBar ? (contentBottom + 10.0f) : MAX(contentBottom + 14.0f, actionCount >= 4 ? 244.0f : 248.0f);
    float maxBaseY = (actionCount >= 4 ? 382.0f : 368.0f) - (float)(actionCount - 1) * actionStep;
    if (baseY > maxBaseY)
        baseY = maxBaseY;
    for (int i = 0; i < actionCount; i++)
    {
        float itemY = baseY + i * actionStep;
        char optGxt[96];
        AsciiToGxtChar(labels[i], optGxt);
        float optSx = 0.0f;
        float optSy = 0.0f;
        PortUiFrontendFontScale(actionTier, (float)RsGlobal.screenWidth, (float)RsGlobal.screenHeight,
                                &optSx, &optSy);
        CFont::SetScale(optSx, optSy);
        float optWidth = CFont::GetStringWidth(optGxt, true, false);
        PortUiFitScaleUniform(StretchX(500.0f), optWidth, &optSx, &optSy);
        CFont::SetScale(optSx, optSy);
        CFont::SetColor(i == CurrentOption ? CRGBA(172, 203, 241, 255) : CRGBA(74, 90, 107, 255));
        CFont::PrintString(StretchX(320.0f), StretchY(itemY), optGxt);
        if (i == CurrentOption)
        {
            float arrowX =
                StretchX(320.0f) - StretchX(MENU_ARROW_GAP) - CFont::GetStringWidth(optGxt, true, false) / 2.0f;
            FrontEndSprites[SPRITEI_MENU_ARROW].Draw(
                CRect(arrowX, StretchY(itemY) - StretchY(5.0f), StretchX(32.0f) + arrowX,
                      StretchY(itemY) + StretchY(47.0f)),
                CRGBA(255, 255, 255, 255));
        }
    }

    // Bottom helper prompt in hint footer tier.
    CFont::SetFontStyle(FO_FONT_STYLE_STANDARD);
    CFont::SetOrientation(FO_RIGHT);
    CFont::SetRightJustifyWrap(StretchX(24.0f));
    PortSetMenuTierScale(PORT_UI_TIER_HINT_FOOTER, true);
    CFont::SetEdge(1);
    CFont::SetDropColor(CRGBA(0, 0, 0, 255));
    CFont::SetColor(CRGBA(172, 203, 241, 255));
    char helpGxt[160];
    AsciiToGxtChar(PortLocGet("hint.select_back"), helpGxt);
    CFont::PrintStringFromBottom(StretchX(HELPER_TEXT_X), RsGlobal.screenHeight - StretchY(HELPER_TEXT_BOTTOM), helpGxt);
}

void CMenuManager::ProcessUpdateScreenInput(bool8 GoDownMenu, bool8 GoUpMenu, bool8 EnterMenuOption,
                                            bool8 GoBackOneMenu, Int8 LeftRight)
{
    PortUpdateStatus status;
    PortUpdateGetStatus(&status);

    if (status.state == PORT_UPDATE_READY_RESTART && PortUpdateAutoRestartReady())
    {
        gUpdateSelectedAction = UPD_ACT_CHECK;
        PortUpdateRequestRestart();
        SwitchToNewScreen(SCR_QUITTING_TO_OS);
        return;
    }

    UpdateUiAction actions[4];
    const char *labels[4];
    int actionCount = PortUpdateActions(status, actions, labels);
    CurrentOption = ResolveUpdateSelectedOption(actions, actionCount);

    if (actionCount > 1 && GoDownMenu)
    {
        AudioEngine.ReportFrontendAudioEvent(AUDIO_EVENT_FRONTEND_HIGHLIGHT, 0.0f, 1.0f);
        CurrentOption = (CurrentOption + 1) % actionCount;
        gUpdateSelectedAction = actions[CurrentOption];
    }
    if (actionCount > 1 && GoUpMenu)
    {
        AudioEngine.ReportFrontendAudioEvent(AUDIO_EVENT_FRONTEND_HIGHLIGHT, 0.0f, 1.0f);
        CurrentOption = CurrentOption > 0 ? CurrentOption - 1 : actionCount - 1;
        gUpdateSelectedAction = actions[CurrentOption];
    }
    if (((LeftRight != 0 && !GoDownMenu && !GoUpMenu) || EnterMenuOption) && actions[CurrentOption] == UPD_ACT_TRACK)
    {
        PortUpdateChannel next = status.channel == PORT_UPDATE_CHANNEL_UNSTABLE
                                     ? PORT_UPDATE_CHANNEL_STABLE
                                     : PORT_UPDATE_CHANNEL_UNSTABLE;
        PortUpdateSetChannel(next);
        if (PortUpdateGetChannel() == next)
        {
            AudioEngine.ReportFrontendAudioEvent(AUDIO_EVENT_FRONTEND_SELECT, 0.0f, 1.0f);
            SetUpdateChannel(next);
            gUpdateSelectedAction = UPD_ACT_TRACK;
            PortUpdateCheckNow();
        }
        if (EnterMenuOption || !GoBackOneMenu)
            return;
    }
    if (EnterMenuOption)
    {
        AudioEngine.ReportFrontendAudioEvent(AUDIO_EVENT_FRONTEND_SELECT, 0.0f, 1.0f);
        switch (actions[CurrentOption])
        {
        case UPD_ACT_CHECK:
            PortUpdateCheckNow();
            break;
        case UPD_ACT_INSTALL:
            PortUpdateStartInstall();
            break;
        case UPD_ACT_TRACK:
            break;
        case UPD_ACT_CANCEL:
            PortUpdateCancel();
            break;
        case UPD_ACT_RESTART:
            gUpdateSelectedAction = UPD_ACT_CHECK;
            PortUpdateRequestRestart();
            SwitchToNewScreen(SCR_QUITTING_TO_OS);
            return;
        case UPD_ACT_BACK:
            gUpdateSelectedAction = UPD_ACT_CHECK;
            PortUpdateCancel();
            SwitchToNewScreen(aScreens[SCR_UPDATE].m_nParentScreen);
            CurrentOption = aScreens[SCR_UPDATE].m_nParentOption;
            return;
        }
    }
    if (GoBackOneMenu)
    {
        AudioEngine.ReportFrontendAudioEvent(AUDIO_EVENT_FRONTEND_BACK, 0.0f, 1.0f);
        gUpdateSelectedAction = UPD_ACT_CHECK;
        PortUpdateCancel();
        SwitchToNewScreen(aScreens[SCR_UPDATE].m_nParentScreen);
        CurrentOption = aScreens[SCR_UPDATE].m_nParentOption;
    }
}

bool PortCheatsIsKeyboardMode()
{
    EnsureCheatKbInitialized();
    return true;
}

const PortCheatKbLayout &PortCheatsKeyboardLayout()
{
    EnsureCheatKbInitialized();
    return gCheatKbLayout;
}

PortCheatKbState &PortCheatsKeyboardState()
{
    EnsureCheatKbInitialized();
    return gCheatKbState;
}

bool PortCheatsIsScreenActive()
{
    return FrontEndMenuManager.m_bMenuActive != 0 && FrontEndMenuManager.PortCurrentScreen() == SCR_3DS_CHEATS;
}

void PortCheatsHandleTouchDown(int x, int y)
{
    EnsureCheatKbInitialized();
    PortCheatKbTouchDown(gCheatKbLayout, &gCheatKbState, x, y);
    PortBottomUiMarkDirty();
}

void PortCheatsHandleTouchMove(int x, int y)
{
    EnsureCheatKbInitialized();
    PortCheatKbTouchMove(gCheatKbLayout, &gCheatKbState, x, y);
    PortBottomUiMarkDirty();
}

void PortCheatsHandleTouchUp(int x, int y)
{
    EnsureCheatKbInitialized();
    const PortCheatKbEvent event = PortCheatKbTouchUp(gCheatKbLayout, &gCheatKbState, x, y);
    if (event == PORT_CHEAT_KB_EVENT_SUBMIT)
        gCheatKbState.pendingSubmit = true;
    else if (event == PORT_CHEAT_KB_EVENT_BACK)
        gCheatKbState.pendingBack = true;
    else
        PlayCheatKbEventAudio(event);
    PortBottomUiMarkDirty();
}

void PortCheatsHandleTouchCancel()
{
    EnsureCheatKbInitialized();
    PortCheatKbTouchCancel(&gCheatKbState);
    PortBottomUiMarkDirty();
}

bool PortMissionRetryRequest()
{
    if (CCutsceneMgr::IsCutsceneRunning() || CCutsceneMgr::IsCutsceneProcessing() || TheCamera.m_WideScreenOn)
        return false;
    if (!PortMissionRetryArmLoadPending(PORT_MISSION_RETRY_SAVE_BYTES))
        return false;
    const bool wasMenuActive = FrontEndMenuManager.m_bMenuActive != 0;
    if (!FrontEndMenuManager.m_MainMenu)
        FrontEndMenuManager.DoSettingsBeforeStartingAGame();
    // Avoid triggering menu-close persistence when reloading directly from gameplay.
    FrontEndMenuManager.m_bWantsToCloseMenu = wasMenuActive;
    CGame::bMissionPackGame = 0;
    FrontEndMenuManager.WantsToLoad = true;
    FrontEndMenuManager.m_WantsToRestartGame = true;
    PortBottomUiMarkDirty();
    return true;
}

void CMenuManager::SyncPauseMenuCheatsEntry()
{
    sMenuScreen &pause = aScreens[SCR_PAUSEMENU];
    const bool retryDisabledInVehicle =
        PortMissionRetryIsSkippedInVehicle() &&
        (CTheScripts::IsPlayerOnAMission() || CTheScripts::bAlreadyRunningAMissionScript);
    const bool allowRetry = !m_MainMenu && (PortMissionRetryAvailable() || retryDisabledInVehicle) &&
                            CReplay::Mode != REPLAY_MODE_PLAYBACK && FindPlayerPed() != NULL;
    const bool allowCheats = !m_MainMenu && !CCutsceneMgr::IsCutsceneRunning() &&
                             !CCutsceneMgr::IsCutsceneProcessing() && CReplay::Mode != REPLAY_MODE_PLAYBACK &&
                             CWorld::Players[0].PlayerState == CPlayerInfo::PLAYERSTATE_PLAYING &&
                             FindPlayerPed() != NULL;

    uint8 expectedActions[4] = {MENUOPT_NONE, MENUOPT_NONE, MENUOPT_NONE, MENUOPT_NONE};
    int nextIdx = 6;
    if (allowRetry)
        expectedActions[nextIdx++ - 6] = MENUOPT_3DS_RETRY_MISSION;
    if (allowCheats)
        expectedActions[nextIdx++ - 6] = MENUOPT_CHEATS_OPEN;
    const int quitIdx = nextIdx++;
    expectedActions[quitIdx - 6] = MENUOPT_JUMP;

    bool layoutChanged = false;
    for (int i = 0; i < 4; i++)
    {
        if (pause.m_aEntries[6 + i].m_nAction != expectedActions[i])
        {
            layoutChanged = true;
            break;
        }
    }

    const int extraRows = (allowRetry ? 1 : 0) + (allowCheats ? 1 : 0);
    const int16 startY = (extraRows >= 2) ? 110 : (extraRows == 1 ? 124 : 140);
    if (pause.m_aEntries[0].m_nY != startY)
        layoutChanged = true;
    pause.m_aEntries[0].m_nY = startY;

    if (layoutChanged)
    {
        const uint8 prevAction = (CurrentScreen == SCR_PAUSEMENU && CurrentOption >= 0 &&
                                  CurrentOption < NUM_MENU_ENTRIES)
                                     ? pause.m_aEntries[CurrentOption].m_nAction
                                     : MENUOPT_NONE;
        const int8 prevTarget = (prevAction != MENUOPT_NONE)
                                    ? pause.m_aEntries[CurrentOption].m_nTargetMenu
                                    : 0;
        for (int i = 1; i <= 9; i++)
        {
            pause.m_aEntries[i].m_nX = 0;
            pause.m_aEntries[i].m_nY = 0;
        }
        int slot = 6;
        if (allowRetry)
        {
            sMenuEntry retryEntry = {MENUOPT_3DS_RETRY_MISSION, "3DS_RTM", TI_ENTER, 0, 0, 0, MENU_ALIGN_CENTRE};
            pause.m_aEntries[slot++] = retryEntry;
        }
        if (allowCheats)
        {
            sMenuEntry cheatsEntry = {MENUOPT_CHEATS_OPEN, "3DS_CHT", TI_ENTER, SCR_3DS_CHEATS, 0, 0,
                                      MENU_ALIGN_CENTRE};
            pause.m_aEntries[slot++] = cheatsEntry;
        }
        sMenuEntry quitEntry = {MENUOPT_JUMP, "FEP_QUI", TI_ENTER, SCR_QUIT, 0, 0, MENU_ALIGN_CENTRE};
        pause.m_aEntries[slot++] = quitEntry;
        for (int i = slot; i < NUM_MENU_ENTRIES; i++)
        {
            pause.m_aEntries[i].m_nAction = MENUOPT_NONE;
            pause.m_aEntries[i].m_szName[0] = '\0';
            pause.m_aEntries[i].m_nX = 0;
            pause.m_aEntries[i].m_nY = 0;
        }
        if (CurrentScreen == SCR_PAUSEMENU && prevAction != MENUOPT_NONE)
        {
            // Match both action and target menu because several rows share MENUOPT_JUMP.
            int8 newOption = 0;
            for (int i = 0; i <= quitIdx; i++)
            {
                if (pause.m_aEntries[i].m_nAction == prevAction &&
                    pause.m_aEntries[i].m_nTargetMenu == prevTarget)
                {
                    newOption = (int8)i;
                    break;
                }
            }
            CurrentOption = newOption;
        }
    }

    if (allowCheats)
        aScreens[SCR_3DS_CHEATS].m_nParentOption = allowRetry ? 7 : 6;
    aScreens[SCR_QUIT].m_nParentOption = (int8)quitIdx;
    if (CurrentScreen == SCR_PAUSEMENU && CurrentOption > quitIdx)
        CurrentOption = (int8)quitIdx;
}

void CMenuManager::DrawCheatsScreen()
{
    EnsureCheatKbInitialized();
    const PortCheatKbState &state = gCheatKbState;
    const uint32_t nowMs = (uint32_t)GETTIMEINMILLISECONDS();
    const bool caretVisible = ((nowMs / 500u) & 1u) == 0u;

    CFont::SetBackground(false, false);
    CFont::SetProportional(true);
    CFont::SetWrapx(RsGlobal.screenWidth - StretchX(24.0f));
    CFont::SetRightJustifyWrap(StretchX(24.0f));
    CFont::SetCentreSize(StretchX(540.0f));

    // Title styling matching standard frontend menus.
    CFont::SetOrientation(FO_LEFT);
    CFont::SetFontStyle(FO_FONT_STYLE_BANK);
    PortSetMenuTierScale(PORT_UI_TIER_TITLE, false);
    CFont::SetEdge(1);
    CFont::SetColor(HudColour.GetRGBA(HUD_COLOUR_LIGHTBLUE));
    CFont::SetDropColor(HudColour.GetRGBA(HUD_COLOUR_BLACK));
    PrintAsciiLine(StretchX(MENU_TITLE_X), StretchY(MENU_TITLE_Y), PortLocGet("menu.screen.cheats"));

    // Concise prompt above the code field.
    CFont::SetOrientation(FO_CENTRE);
    CFont::SetCentreSize(StretchX(580.0f));
    CFont::SetFontStyle(FO_FONT_STYLE_STANDARD);
    PortSetMenuTierScale(PORT_UI_TIER_SUBTITLE_BODY, true);
    CFont::SetEdge(2);
    CFont::SetDropColor(CRGBA(0, 0, 0, 255));
    CFont::SetColor(CRGBA(210, 218, 228, 255));
    PrintAsciiLine(StretchX(320.0f), StretchY(108.0f), PortLocGet("cheat.prompt"));

    // Recessed code display box showing typed characters and a blinking caret.
    const bool readyToSubmit = state.inputLen >= PORT_CHEAT_KB_MIN_CODE_LEN;
    const CRGBA inputBorder = readyToSubmit ? CRGBA(226, 192, 99, 255) : CRGBA(90, 108, 128, 255);
    DrawTopBorderedBox(StretchX(72.0f), StretchY(148.0f), StretchX(568.0f), StretchY(206.0f),
                       CRGBA(18, 20, 24, 232), inputBorder, NULL);

    CFont::SetOrientation(FO_CENTRE);
    CFont::SetCentreSize(StretchX(480.0f));
    CFont::SetFontStyle(FO_FONT_STYLE_SPACEAGE);
    CFont::SetEdge(2);
    CFont::SetDropColor(CRGBA(0, 0, 0, 255));
    if (state.inputLen > 0)
    {
        CFont::SetColor(CRGBA(245, 245, 240, 255));
        char codeGxt[64];
        AsciiToGxtChar(state.input, codeGxt);
        float sx = 0.0f;
        float sy = 0.0f;
        PortUiFrontendFontScale(PORT_UI_TIER_MENU_PRIMARY, (float)RsGlobal.screenWidth, (float)RsGlobal.screenHeight,
                                &sx, &sy);
        CFont::SetScale(sx, sy);
        const float maxW = StretchX(464.0f);
        float width = CFont::GetStringWidth(codeGxt, true, false);
        PortUiFitScaleUniform(maxW, width, &sx, &sy);
        CFont::SetScale(sx, sy);
        CFont::PrintString(StretchX(320.0f), StretchY(164.0f), codeGxt);
        if (caretVisible)
        {
            const float fittedW = CFont::GetStringWidth(codeGxt, true, false);
            const float caretX = StretchX(320.0f) + fittedW * 0.5f + StretchX(4.0f);
            if (caretX + StretchX(4.0f) < StretchX(560.0f))
                DrawTopSolidRect(caretX, StretchY(162.0f), caretX + StretchX(3.5f), StretchY(192.0f),
                                 CRGBA(226, 192, 99, 255));
        }
    }
    else
    {
        CFont::SetFontStyle(FO_FONT_STYLE_STANDARD);
        PortSetMenuTierScale(PORT_UI_TIER_SUBTITLE_BODY, true);
        CFont::SetColor(CRGBA(130, 140, 152, 255));
        PrintAsciiLine(StretchX(320.0f), StretchY(165.0f), PortLocGet("cheat.type_below"));
    }

    // PC-authentic activation/deactivation confirmation banner inside the Cheats menu.
    if (state.status != PORT_CHEAT_KB_STATUS_NONE)
    {
        CRGBA fill(24, 34, 26, 235);
        CRGBA edge(92, 184, 88, 255);
        CRGBA titleCol(168, 242, 160, 255);
        const char *gxtMessage = TheText.Get("CHEAT1");
        char fallbackGxt[96];

        if (state.status == PORT_CHEAT_KB_STATUS_DEACTIVATED)
        {
            fill = CRGBA(44, 34, 16, 235);
            edge = CRGBA(226, 192, 99, 255);
            titleCol = CRGBA(255, 228, 152, 255);
            gxtMessage = TheText.Get("CHEAT8");
        }
        else if (state.status == PORT_CHEAT_KB_STATUS_UNAVAILABLE)
        {
            fill = CRGBA(44, 34, 16, 235);
            edge = CRGBA(226, 192, 99, 255);
            titleCol = CRGBA(255, 228, 152, 255);
            AsciiToGxtChar(PortLocGet("cheat.not_possible"), fallbackGxt);
            gxtMessage = fallbackGxt;
        }
        else if (state.status == PORT_CHEAT_KB_STATUS_INVALID)
        {
            fill = CRGBA(48, 20, 20, 235);
            edge = CRGBA(215, 92, 92, 255);
            titleCol = CRGBA(255, 168, 168, 255);
            AsciiToGxtChar(PortLocGet("cheat.invalid"), fallbackGxt);
            gxtMessage = fallbackGxt;
        }
        else if (!gxtMessage || !gxtMessage[0])
        {
            AsciiToGxtChar(PortLocGet("cheat.activated"), fallbackGxt);
            gxtMessage = fallbackGxt;
        }

        DrawTopBorderedBox(StretchX(96.0f), StretchY(224.0f), StretchX(544.0f), StretchY(302.0f), fill, edge, &edge);

        CFont::SetOrientation(FO_CENTRE);
        CFont::SetCentreSize(StretchX(428.0f));
        CFont::SetFontStyle(FO_FONT_STYLE_STANDARD);
        PortSetMenuTierScale(PORT_UI_TIER_SUBTITLE_BODY, true);
        CFont::SetEdge(2);
        CFont::SetDropColor(CRGBA(0, 0, 0, 255));
        CFont::SetColor(titleCol);
        CFont::PrintString(StretchX(320.0f), StretchY(236.0f), (char *)gxtMessage);

        if (state.lastCode[0])
        {
            PortSetMenuTierScale(PORT_UI_TIER_HINT_FOOTER, true);
            CFont::SetEdge(1);
            CFont::SetColor(CRGBA(225, 225, 225, 255));
            char codeLine[96];
            snprintf(codeLine, sizeof(codeLine), PortLocGet("cheat.code_fmt"), state.lastCode);
            PrintAsciiLine(StretchX(320.0f), StretchY(270.0f), codeLine);
        }
    }

    // Warn players about GTA SA's cheated-save flag matching FES_CHE.
    CFont::SetOrientation(FO_CENTRE);
    CFont::SetCentreSize(StretchX(592.0f));
    CFont::SetFontStyle(FO_FONT_STYLE_STANDARD);
    PortSetMenuTierScale(PORT_UI_TIER_HINT_FOOTER, true);
    CFont::SetEdge(1);
    CFont::SetDropColor(CRGBA(0, 0, 0, 255));
    CFont::SetColor(CCheat::m_bHasPlayerCheated ? CRGBA(226, 192, 99, 255) : CRGBA(156, 168, 180, 255));
    PrintAsciiLine(StretchX(320.0f), StretchY(330.0f),
                   PortLocGet(CCheat::m_bHasPlayerCheated ? "cheat.warn_active" : "cheat.warn_idle"));

    // Bottom helper prompt fitted cleanly on one line.
    float hintSx = 0.0f;
    float hintSy = 0.0f;
    PortUiFrontendFontScale(PORT_UI_TIER_HINT_FOOTER, (float)RsGlobal.screenWidth, (float)RsGlobal.screenHeight,
                            &hintSx, &hintSy);
    CFont::SetFontStyle(FO_FONT_STYLE_STANDARD);
    CFont::SetOrientation(FO_RIGHT);
    CFont::SetRightJustifyWrap(StretchX(12.0f));
    CFont::SetEdge(1);
    CFont::SetDropColor(CRGBA(0, 0, 0, 255));
    CFont::SetColor(CRGBA(172, 203, 241, 255));
    char helpGxt[160];
    AsciiToGxtChar(PortLocGet("hint.cheats_footer"), helpGxt);
    PrintHelperFooter(helpGxt, hintSx, hintSy, StretchX(HELPER_TEXT_X - 16.0f), StretchX(HELPER_TEXT_X),
                      RsGlobal.screenHeight - StretchY(HELPER_TEXT_BOTTOM));
}

void CMenuManager::ProcessCheatsScreenInput(bool8 GoDownMenu, bool8 GoUpMenu, bool8 EnterMenuOption,
                                            bool8 GoBackOneMenu, Int8 LeftRight)
{
    EnsureCheatKbInitialized();
    CPad *pad = CPad::GetPad(0);

    bool doSubmit = gCheatKbState.pendingSubmit;
    bool doBack = gCheatKbState.pendingBack;
    gCheatKbState.pendingSubmit = false;
    gCheatKbState.pendingBack = false;

    if (GoDownMenu && PortCheatKbMoveFocus(gCheatKbLayout, &gCheatKbState, 1, 0))
    {
        AudioEngine.ReportFrontendAudioEvent(AUDIO_EVENT_FRONTEND_HIGHLIGHT, 0.0f, 1.0f);
        PortBottomUiMarkDirty();
    }
    if (GoUpMenu && PortCheatKbMoveFocus(gCheatKbLayout, &gCheatKbState, -1, 0))
    {
        AudioEngine.ReportFrontendAudioEvent(AUDIO_EVENT_FRONTEND_HIGHLIGHT, 0.0f, 1.0f);
        PortBottomUiMarkDirty();
    }
    if (LeftRight != 0 && PortCheatKbMoveFocus(gCheatKbLayout, &gCheatKbState, 0, LeftRight > 0 ? 1 : -1))
    {
        AudioEngine.ReportFrontendAudioEvent(AUDIO_EVENT_FRONTEND_HIGHLIGHT, 0.0f, 1.0f);
        PortBottomUiMarkDirty();
    }

    if (EnterMenuOption)
    {
        const PortCheatKbEvent event = PortCheatKbActivateKey(gCheatKbLayout, &gCheatKbState, gCheatKbState.focusIndex);
        if (event == PORT_CHEAT_KB_EVENT_SUBMIT)
            doSubmit = true;
        else if (event == PORT_CHEAT_KB_EVENT_BACK)
            doBack = true;
        else
            PlayCheatKbEventAudio(event);
        PortBottomUiMarkDirty();
    }

    if (pad->ButtonSquareJustDown())
    {
        PlayCheatKbEventAudio(PortCheatKbBackspace(&gCheatKbState));
        PortBottomUiMarkDirty();
    }
    if (pad->ButtonTriangleJustDown())
    {
        PlayCheatKbEventAudio(PortCheatKbClear(&gCheatKbState));
        PortBottomUiMarkDirty();
    }
    extern bool PadStartJustDownForMenu();
    if (pad->GetEscapeJustDown() || PadStartJustDownForMenu())
        doSubmit = true;

    if (doSubmit)
    {
        if (gCheatKbState.inputLen > 0)
        {
            char submitted[PORT_CHEAT_KB_MAX_INPUT + 1];
            memcpy(submitted, gCheatKbState.input, (size_t)gCheatKbState.inputLen + 1);
            const uint32_t nowMs = (uint32_t)GETTIMEINMILLISECONDS();
            const CCheat::eCheatSubmitResult result = CCheat::SubmitCheatCode(submitted);
            if (result == CCheat::CHEAT_SUBMIT_ACTIVATED)
            {
                PortCheatKbSetStatus(&gCheatKbState, PORT_CHEAT_KB_STATUS_ACTIVATED, submitted, nowMs);
                PortCheatKbClear(&gCheatKbState);
                AudioEngine.ReportFrontendAudioEvent(AUDIO_EVENT_FRONTEND_SELECT, 0.0f, 1.0f);
            }
            else if (result == CCheat::CHEAT_SUBMIT_DEACTIVATED)
            {
                PortCheatKbSetStatus(&gCheatKbState, PORT_CHEAT_KB_STATUS_DEACTIVATED, submitted, nowMs);
                PortCheatKbClear(&gCheatKbState);
                AudioEngine.ReportFrontendAudioEvent(AUDIO_EVENT_FRONTEND_SELECT, 0.0f, 1.0f);
            }
            else if (result == CCheat::CHEAT_SUBMIT_UNAVAILABLE)
            {
                PortCheatKbSetStatus(&gCheatKbState, PORT_CHEAT_KB_STATUS_UNAVAILABLE, submitted, nowMs);
                AudioEngine.ReportFrontendAudioEvent(AUDIO_EVENT_FRONTEND_ERROR, 0.0f, 1.0f);
            }
            else
            {
                PortCheatKbSetStatus(&gCheatKbState, PORT_CHEAT_KB_STATUS_INVALID, submitted, nowMs);
                AudioEngine.ReportFrontendAudioEvent(AUDIO_EVENT_FRONTEND_ERROR, 0.0f, 1.0f);
            }
        }
        else
        {
            AudioEngine.ReportFrontendAudioEvent(AUDIO_EVENT_FRONTEND_ERROR, 0.0f, 1.0f);
        }
        PortBottomUiMarkDirty();
    }

    if (GoBackOneMenu || doBack)
    {
        AudioEngine.ReportFrontendAudioEvent(AUDIO_EVENT_FRONTEND_BACK, 0.0f, 1.0f);
        PortCheatKbTouchCancel(&gCheatKbState);
        SwitchToNewScreen(aScreens[SCR_3DS_CHEATS].m_nParentScreen);
        CurrentOption = aScreens[SCR_3DS_CHEATS].m_nParentOption;
        PortBottomUiMarkDirty();
    }
}

void CMenuManager::DrawButtonMapScreen()
{
    const Port3dsControlMap &map = PortControlMap();
    const int set = gButtonMapSet;
    const int rows = ButtonRowCount(set);
    const int selection = ListSelection;
    if (selection < gButtonMapFirstRow)
        gButtonMapFirstRow = selection;
    if (selection >= gButtonMapFirstRow + kButtonMapVisible)
        gButtonMapFirstRow = selection - kButtonMapVisible + 1;

    const CRGBA bright(172, 203, 241, 255);
    const CRGBA dim(74, 90, 107, 255);
    const CRGBA gold(226, 192, 99, 255);

    CFont::SetBackground(false, false);
    CFont::SetProportional(true);
    CFont::SetWrapx(RsGlobal.screenWidth);
    CFont::SetRightJustifyWrap(0.0f);
    CFont::SetCentreSize(RsGlobal.screenWidth);

    CFont::SetOrientation(FO_LEFT);
    CFont::SetFontStyle(FO_FONT_STYLE_BANK);
    PortSetMenuTierScale(PORT_UI_TIER_TITLE, false);
    CFont::SetEdge(1);
    CFont::SetColor(HudColour.GetRGBA(HUD_COLOUR_LIGHTBLUE));
    CFont::SetDropColor(HudColour.GetRGBA(HUD_COLOUR_BLACK));
    PrintAsciiLine(StretchX(MENU_TITLE_X), StretchY(MENU_TITLE_Y), PortLocGet("menu.screen.buttons"));

    CFont::SetFontStyle(FO_FONT_STYLE_SPACEAGE);
    CFont::SetEdge(1);
    CFont::SetDropColor(CRGBA(0, 0, 0, 255));
    char gxt[128];
    static const char *const kTabKeys[PORT3DS_SETS] = {"val.gyro_on_foot", "val.in_vehicle"};
    static const float kTabLeft[PORT3DS_SETS + 1] = {34.0f, 178.0f, 366.0f};
    for (int tab = 0; tab < PORT3DS_SETS; tab++)
    {
        if (tab == set)
            DrawTopSolidRect(StretchX(kTabLeft[tab]), StretchY(kButtonMapTabs - 2.0f), StretchX(kTabLeft[tab + 1] - 6.0f),
                             StretchY(kButtonMapTabs + kButtonMapPitch - 5.0f), CRGBA(49, 101, 148, 255));
        AsciiToGxtChar(PortLocGet(kTabKeys[tab]), gxt);
        CFont::SetOrientation(FO_CENTRE);
        CFont::SetColor(tab == set ? bright : dim);
        PortPrintFitInBox(StretchX((kTabLeft[tab] + kTabLeft[tab + 1] - 6.0f) * 0.5f), StretchY(kButtonMapTabs), gxt,
                          PORT_UI_TIER_MENU_COMPACT, StretchX(kTabLeft[tab + 1] - kTabLeft[tab] - 18.0f));
    }
    const unsigned unused = Port3dsUnusedButtons(map, set);
    if (unused)
    {
        // The card has the whole list, so a long one ends early here.
        char list[sizeof(gxt)];
        snprintf(list, sizeof(list), "%s", PortLocGet("ctrl.unused_prefix"));
        AppendButtonList(list, sizeof(list), unused);
        AsciiToGxtChar(list, gxt);
        CFont::SetOrientation(FO_RIGHT);
        CFont::SetColor(bright);
        PortPrintFitInBox(StretchX(594.0f), StretchY(kButtonMapTabs), gxt, PORT_UI_TIER_MENU_COMPACT,
                          StretchX(220.0f));
    }

    for (int i = 0; i < kButtonMapVisible && gButtonMapFirstRow + i < rows; i++)
    {
        const int row = gButtonMapFirstRow + i;
        const int kind = ButtonRowAt(set, row);
        const bool selected = row == selection;
        const float y = kButtonMapTop + i * kButtonMapPitch;
        const CRGBA textColour = selected ? bright : dim;
        if (selected)
            DrawTopSolidRect(StretchX(34.0f), StretchY(y - 2.0f), StretchX(600.0f),
                             StretchY(y + kButtonMapPitch - 3.0f), CRGBA(49, 101, 148, 100));

        AsciiToGxtChar(ButtonRowLabel(set, kind), gxt);
        CFont::SetOrientation(FO_LEFT);
        CFont::SetColor(textColour);
        PortPrintFitInBox(StretchX(42.0f), StretchY(y), gxt, PORT_UI_TIER_MENU_COMPACT,
                          StretchX(kind == BUTTON_ROW_RESTORE ? 540.0f : 260.0f));

        char value[96];
        ButtonRowValue(set, kind, value, sizeof(value));
        // Gold marks the capture prompt and every binding that differs from the default.
        bool marked = kind < PORT3DS_FUNCTIONS &&
                      map.sets[set].inputs[kind] != Port3dsDefaultControlMap().sets[set].inputs[kind];
        if (selected && gButtonCapture.active)
        {
            marked = true;
            const unsigned gathered = gButtonCapture.gathered;
            value[0] = '\0';
            if (Port3dsInputAssignable(gathered) || Port3dsInputReserved(gathered))
                Port3dsInputName(gathered, value, sizeof(value));
            else
                AppendText(value, sizeof(value), "%s",
                           PortLocGet(gathered || gButtonNews == BUTTON_NEWS_TOO_MANY ? "ctrl.cap.too_many_val"
                                      : gButtonNews == BUTTON_NEWS_RESERVED           ? "ctrl.cap.reserved_val"
                                                                                      : "ctrl.cap.press_val"));
        }
        AsciiToGxtChar(value, gxt);
        CFont::SetOrientation(FO_RIGHT);
        CFont::SetColor(marked ? gold : textColour);
        PortPrintFitInBox(StretchX(594.0f), StretchY(y), gxt, PORT_UI_TIER_MENU_COMPACT, StretchX(280.0f));
    }

    const float height = kButtonMapVisible * kButtonMapPitch;
    const float thumbTop = kButtonMapTop + height * gButtonMapFirstRow / rows;
    DrawTopSolidRect(StretchX(kButtonMapScrollX), StretchY(kButtonMapTop), StretchX(kButtonMapScrollX + 6.0f),
                     StretchY(kButtonMapTop + height), dim);
    DrawTopSolidRect(StretchX(kButtonMapScrollX), StretchY(thumbTop), StretchX(kButtonMapScrollX + 6.0f),
                     StretchY(thumbTop + height * kButtonMapVisible / rows), bright);

    float hintSx = 0.0f;
    float hintSy = 0.0f;
    PortUiFrontendFontScale(PORT_UI_TIER_HINT_FOOTER, (float)RsGlobal.screenWidth, (float)RsGlobal.screenHeight,
                            &hintSx, &hintSy);
    CFont::SetFontStyle(FO_FONT_STYLE_STANDARD);
    CFont::SetOrientation(FO_RIGHT);
    CFont::SetRightJustifyWrap(StretchX(12.0f));
    CFont::SetColor(bright);
    const int kind = ButtonRowAt(set, selection);
    char help[128];
    AsciiToGxtChar(PortLocGet(gButtonCapture.active        ? "hint.btn_capture"
                              : kind < PORT3DS_FUNCTIONS   ? "hint.btn_row"
                              : kind == BUTTON_ROW_RESTORE ? "hint.btn_restore"
                                                           : "hint.btn_fixed"),
                   help);
    PrintHelperFooter(help, hintSx, hintSy, StretchX(HELPER_TEXT_X - 16.0f), StretchX(HELPER_TEXT_X),
                      RsGlobal.screenHeight - StretchY(HELPER_TEXT_BOTTOM));
}

// Take over what the capture gathered, if it is complete.
static void FinishButtonCapture(int function)
{
    unsigned input = 0;
    const Port3dsCaptureResult result = Port3dsCaptureTake(&gButtonCapture, &input);
    if (result == PORT3DS_CAPTURE_WAITING)
        return;
    if (result == PORT3DS_CAPTURE_TOO_MANY || result == PORT3DS_CAPTURE_RESERVED)
    {
        gButtonNews = result == PORT3DS_CAPTURE_TOO_MANY ? BUTTON_NEWS_TOO_MANY : BUTTON_NEWS_RESERVED;
        gButtonRefused = input;
        AudioEngine.ReportFrontendAudioEvent(AUDIO_EVENT_FRONTEND_ERROR, 0.0f, 1.0f);
    }
    else
    {
        gButtonCaptureSettling = true;
        gButtonNews = BUTTON_NEWS_START;
        if (result == PORT3DS_CAPTURE_INPUT)
        {
            Port3dsControlMap map = PortControlMap();
            const bool changed = Port3dsAssignInput(&map, gButtonMapSet, function, input, &gButtonAssigned);
            gButtonNews = changed ? BUTTON_NEWS_ASSIGNED : BUTTON_NEWS_SAME;
            if (changed)
                PortSetControlMap(map);
        }
        AudioEngine.ReportFrontendAudioEvent(result == PORT3DS_CAPTURE_INPUT ? AUDIO_EVENT_FRONTEND_SELECT
                                                                             : AUDIO_EVENT_FRONTEND_BACK,
                                             0.0f, 1.0f);
    }
    PortBottomUiMarkDirty();
}

static void RestoreButtonRow(int kind)
{
    bool changed = false;
    if (kind < PORT3DS_FUNCTIONS)
    {
        Port3dsControlMap map = PortControlMap();
        changed = Port3dsRestoreInput(&map, gButtonMapSet, kind, &gButtonAssigned);
        gButtonNews = changed ? BUTTON_NEWS_DEFAULT : BUTTON_NEWS_DEFAULT_SAME;
        if (changed)
            PortSetControlMap(map);
    }
    AudioEngine.ReportFrontendAudioEvent(changed ? AUDIO_EVENT_FRONTEND_SELECT : AUDIO_EVENT_FRONTEND_ERROR, 0.0f,
                                         1.0f);
    PortBottomUiMarkDirty();
}

void CMenuManager::ProcessButtonMapInput(bool8 GoDownMenu, bool8 GoUpMenu, bool8 EnterMenuOption, bool8 GoBackOneMenu,
                                         int8 LeftRight)
{
    // A tap that belongs to a capture is dropped here.
    const bool restoreRow = gSelectTapped;
    gSelectTapped = false;
    if (gButtonCaptureSettling)
    {
        gButtonCaptureSettling = gHeldButtons != 0;
        return;
    }
    const int kind = ButtonRowAt(gButtonMapSet, ListSelection);
    if (gButtonCapture.active)
    {
        FinishButtonCapture(kind);
        return;
    }
    if (restoreRow)
    {
        RestoreButtonRow(kind);
        return;
    }

    if (GoDownMenu || GoUpMenu || LeftRight)
    {
        if (LeftRight)
        {
            // Stay on the same function where the other set has it.
            gButtonMapSet = PORT3DS_SETS - 1 - gButtonMapSet;
            ListSelection = ButtonRowPosition(gButtonMapSet, kind);
        }
        else
        {
            const int rows = ButtonRowCount(gButtonMapSet);
            ListSelection = (ListSelection + (GoDownMenu ? 1 : rows - 1)) % rows;
        }
        gButtonNews = BUTTON_NEWS_NONE;
        AudioEngine.ReportFrontendAudioEvent(AUDIO_EVENT_FRONTEND_HIGHLIGHT, 0.0f, 1.0f);
        PortBottomUiMarkDirty();
    }
    else if (EnterMenuOption)
    {
        const bool changes = kind < PORT3DS_FUNCTIONS || kind == BUTTON_ROW_RESTORE;
        gButtonNews = BUTTON_NEWS_NONE;
        if (kind < PORT3DS_FUNCTIONS)
        {
            Port3dsCaptureBegin(&gButtonCapture);
        }
        else if (changes)
        {
            Port3dsControlMap map = PortControlMap();
            Port3dsResetButtons(&map);
            PortSetControlMap(map);
            gButtonNews = BUTTON_NEWS_RESTORED;
        }
        AudioEngine.ReportFrontendAudioEvent(changes ? AUDIO_EVENT_FRONTEND_SELECT : AUDIO_EVENT_FRONTEND_ERROR, 0.0f,
                                             1.0f);
        PortBottomUiMarkDirty();
    }
    else if (GoBackOneMenu)
    {
        AudioEngine.ReportFrontendAudioEvent(AUDIO_EVENT_FRONTEND_BACK, 0.0f, 1.0f);
        SwitchToNewScreen(aScreens[SCR_3DS_BUTTON_MAP].m_nParentScreen);
        CurrentOption = aScreens[SCR_3DS_BUTTON_MAP].m_nParentOption;
        PortBottomUiMarkDirty();
    }
}

namespace {

// Words of one calibration step; the rows are the choices A can take.
struct GyroPage
{
    const char *heading;
    const char *body;
    const char *rows[3];
    const char *hint;
};

// Indexed by the calibration step.
const GyroPage kGyroPages[] = {
    {NULL, NULL, {NULL, NULL, NULL}, NULL},
    {"gyro.prepare.head", "gyro.prepare.body", {"common.start", NULL, NULL}, "gyro.prepare.hint"},
    {"desc.title.gyro_hands_off", "gyro.ready.body", {NULL, NULL, NULL}, "gyro.back_hint"},
    {"gyro.measure.head", "gyro.measure.body", {NULL, NULL, NULL}, "gyro.back_hint"},
    {"gyro.moved.head", "gyro.moved.body", {NULL, NULL, NULL}, "gyro.back_hint"},
    {"desc.title.gyro_gave_up", "gyro.gave_up.body", {"common.try_again", NULL, NULL}, "gyro.gave_up.hint"},
    {"gyro.done.head",
     "gyro.done.body",
     {"common.finish", "gyro.done.centre", "common.repeat"},
     "gyro.done.hint"},
    {"gyro.no_sensor.head", "gyro.no_sensor.body", {"common.back", NULL, NULL}, "gyro.no_sensor.hint"},
};

enum { GYRO_ROW_FINISH, GYRO_ROW_CENTRE, GYRO_ROW_REPEAT };

// Field of the dot in menu units; a turn of 30 degrees moves the dot to its side.
const float kGyroFieldLeft = 48.0f;
const float kGyroFieldRight = 304.0f;
const float kGyroFieldTop = 194.0f;
const float kGyroFieldBottom = 398.0f;
const float kGyroFieldTurnRad = 30.0f * 3.14159265f / 180.0f;
const float kGyroDotX = 6.4f;
const float kGyroDotY = 7.5f;

int GyroRowCount(const GyroPage &page)
{
    int count = 0;
    while (count < 3 && page.rows[count])
        count++;
    return count;
}

}  // namespace

void CMenuManager::DrawGyroScreen()
{
    const int step = PortGyroCalibrationStep();
    const GyroPage &page = kGyroPages[step];
    const bool done = step == PORT_GYRO_CALIBRATION_DONE;

    CFont::SetBackground(false, false);
    CFont::SetProportional(true);
    CFont::SetWrapx(RsGlobal.screenWidth - StretchX(24.0f));
    CFont::SetRightJustifyWrap(StretchX(24.0f));

    CFont::SetOrientation(FO_LEFT);
    CFont::SetFontStyle(FO_FONT_STYLE_BANK);
    PortSetMenuTierScale(PORT_UI_TIER_TITLE, false);
    CFont::SetEdge(1);
    CFont::SetColor(HudColour.GetRGBA(HUD_COLOUR_LIGHTBLUE));
    CFont::SetDropColor(HudColour.GetRGBA(HUD_COLOUR_BLACK));
    PrintAsciiLine(StretchX(MENU_TITLE_X), StretchY(MENU_TITLE_Y), PortLocGet("menu.screen.calibrate_gyro"));

    CFont::SetOrientation(FO_CENTRE);
    CFont::SetDropColor(CRGBA(0, 0, 0, 255));
    CFont::SetCentreSize(RsGlobal.screenWidth);
    CFont::SetFontStyle(FO_FONT_STYLE_SPACEAGE);
    // Gold marks what the player should put right.
    const bool attention = step == PORT_GYRO_CALIBRATION_MOVED || step == PORT_GYRO_CALIBRATION_GAVE_UP ||
                           step == PORT_GYRO_CALIBRATION_NO_SENSOR;
    CFont::SetColor(attention ? CRGBA(226, 192, 99, 255) : CRGBA(172, 203, 241, 255));
    PortSetMenuTierScale(PORT_UI_TIER_MENU_PRIMARY, false);
    PrintAsciiLine(StretchX(320.0f), StretchY(done ? 92.0f : 112.0f), page.heading ? PortLocGet(page.heading) : "");

    CFont::SetFontStyle(FO_FONT_STYLE_STANDARD);
    PortSetMenuTierScale(PORT_UI_TIER_SUBTITLE_BODY, true);
    CFont::SetCentreSize(StretchX(500.0f));
    CFont::SetColor(CRGBA(225, 225, 225, 255));
    PrintAsciiLine(StretchX(320.0f), StretchY(done ? 126.0f : 154.0f), page.body ? PortLocGet(page.body) : "");

    if (step == PORT_GYRO_CALIBRATION_READY)
    {
        char number[8];
        snprintf(number, sizeof(number), "%d", PortGyroCalibrationCountdown());
        CFont::SetFontStyle(FO_FONT_STYLE_SPACEAGE);
        PortSetMenuTierScale(PORT_UI_TIER_TITLE, false);
        CFont::SetColor(CRGBA(172, 203, 241, 255));
        PrintAsciiLine(StretchX(320.0f), StretchY(214.0f), number);
    }
    else if (step == PORT_GYRO_CALIBRATION_MEASURE || step == PORT_GYRO_CALIBRATION_MOVED)
    {
        DisplaySlider(StretchX(160.0f), StretchY(230.0f), StretchY(8.0f), StretchY(28.0f), StretchX(320.0f),
                      PortGyroCalibrationProgress(), (int)StretchX(12.0f));
    }
    else if (done)
    {
        const CRGBA edge(74, 90, 107, 255);
        DrawTopBorderedBox(StretchX(kGyroFieldLeft), StretchY(kGyroFieldTop), StretchX(kGyroFieldRight),
                           StretchY(kGyroFieldBottom), CRGBA(18, 20, 24, 232), edge, NULL);
        const float middleX = 0.5f * (kGyroFieldLeft + kGyroFieldRight);
        const float middleY = 0.5f * (kGyroFieldTop + kGyroFieldBottom);
        DrawTopSolidRect(StretchX(kGyroFieldLeft), StretchY(middleY - 1.0f), StretchX(kGyroFieldRight),
                         StretchY(middleY + 1.0f), CRGBA(74, 90, 107, 140));
        DrawTopSolidRect(StretchX(middleX - 1.0f), StretchY(kGyroFieldTop), StretchX(middleX + 1.0f),
                         StretchY(kGyroFieldBottom), CRGBA(74, 90, 107, 140));

        // One degree covers as many pixels up as sideways.
        const float reachX = 0.5f * (kGyroFieldRight - kGyroFieldLeft) - kGyroDotX - 3.0f;
        const float reachY = 0.5f * (kGyroFieldBottom - kGyroFieldTop) - kGyroDotY - 3.0f;
        const float unitsX = 0.5f * (kGyroFieldRight - kGyroFieldLeft) / kGyroFieldTurnRad;
        const float unitsY = unitsX * PORT_UI_DIRECT_WIDTH / PORT_UI_VIRTUAL_WIDTH / PORT_UI_FRONTEND_PHYS_MULT_Y;
        float left = 0.0f;
        float up = 0.0f;
        PortGyroCalibrationDot(&left, &up);
        const float x = middleX - MAX(-reachX, MIN(reachX, left * unitsX));
        const float y = middleY - MAX(-reachY, MIN(reachY, up * unitsY));
        DrawTopSolidRect(StretchX(x - kGyroDotX), StretchY(y - kGyroDotY), StretchX(x + kGyroDotX),
                         StretchY(y + kGyroDotY), CRGBA(226, 192, 99, 255));
    }

    CFont::SetCentreSize(RsGlobal.screenWidth);
    CFont::SetFontStyle(FO_FONT_STYLE_SPACEAGE);
    PortSetMenuTierScale(PORT_UI_TIER_MENU_PRIMARY, false);
    CFont::SetEdge(2);
    const int rows = GyroRowCount(page);
    const float rowX = done ? 480.0f : 320.0f;
    const float rowY = done ? 236.0f : 296.0f;
    for (int i = 0; i < rows; i++)
    {
        const float y = rowY + i * 38.0f;
        const bool selected = i == CurrentOption || rows == 1;
        char gxt[64];
        AsciiToGxtChar(PortLocGet(page.rows[i]), gxt);
        CFont::SetColor(selected ? CRGBA(172, 203, 241, 255) : CRGBA(74, 90, 107, 255));
        CFont::PrintString(StretchX(rowX), StretchY(y), gxt);
        if (!selected)
            continue;
        const float arrowX = StretchX(rowX - MENU_ARROW_GAP) - CFont::GetStringWidth(gxt, true, false) / 2.0f;
        FrontEndSprites[SPRITEI_MENU_ARROW].Draw(
            CRect(arrowX, StretchY(y - 5.0f), arrowX + StretchX(32.0f), StretchY(y + 47.0f)),
            CRGBA(255, 255, 255, 255));
    }

    float hintSx = 0.0f;
    float hintSy = 0.0f;
    PortUiFrontendFontScale(PORT_UI_TIER_HINT_FOOTER, (float)RsGlobal.screenWidth, (float)RsGlobal.screenHeight,
                            &hintSx, &hintSy);
    CFont::SetFontStyle(FO_FONT_STYLE_STANDARD);
    CFont::SetOrientation(FO_RIGHT);
    CFont::SetEdge(1);
    CFont::SetColor(CRGBA(172, 203, 241, 255));
    char hint[128];
    AsciiToGxtChar(page.hint ? PortLocGet(page.hint) : "", hint);
    PrintHelperFooter(hint, hintSx, hintSy, StretchX(HELPER_TEXT_X - 16.0f), StretchX(HELPER_TEXT_X),
                      RsGlobal.screenHeight - StretchY(HELPER_TEXT_BOTTOM));
}

void CMenuManager::ProcessGyroScreenInput(bool8 GoDownMenu, bool8 GoUpMenu, bool8 EnterMenuOption, bool8 GoBackOneMenu)
{
    const int step = PortGyroCalibrationStep();
    const int rows = GyroRowCount(kGyroPages[step]);
    if (CurrentOption >= rows)
        CurrentOption = 0;
    if (rows > 1 && (GoDownMenu || GoUpMenu))
    {
        CurrentOption = (CurrentOption + (GoDownMenu ? 1 : rows - 1)) % rows;
        AudioEngine.ReportFrontendAudioEvent(AUDIO_EVENT_FRONTEND_HIGHLIGHT, 0.0f, 1.0f);
    }

    bool leave = GoBackOneMenu != 0;
    if (!leave && EnterMenuOption && rows > 0)
    {
        if (step == PORT_GYRO_CALIBRATION_NO_SENSOR ||
            (step == PORT_GYRO_CALIBRATION_DONE && CurrentOption == GYRO_ROW_FINISH))
        {
            leave = true;
        }
        else
        {
            if (step != PORT_GYRO_CALIBRATION_DONE)
                PortGyroCalibrationStart();
            else if (CurrentOption == GYRO_ROW_CENTRE)
                PortGyroCalibrationCentreDot();
            else
                PortGyroCalibrationOpen();
            AudioEngine.ReportFrontendAudioEvent(AUDIO_EVENT_FRONTEND_SELECT, 0.0f, 1.0f);
        }
    }
    if (leave)
    {
        AudioEngine.ReportFrontendAudioEvent(AUDIO_EVENT_FRONTEND_BACK, 0.0f, 1.0f);
        SwitchToNewScreen(aScreens[SCR_3DS_GYRO].m_nParentScreen);
        CurrentOption = aScreens[SCR_3DS_GYRO].m_nParentOption;
        PortBottomUiMarkDirty();
    }
}
