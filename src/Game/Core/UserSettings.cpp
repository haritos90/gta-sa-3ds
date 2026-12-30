// sa.ini (#5664): UserSettings.h says what it is. Nothing here is the game's
#include "UserSettings.h"

#include "../../../port/linux/platform/portlog.h" // PortLog: the ports' log, written by its own thread (#5733)
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <io.h>
#include <windows.h>
#else
#include <unistd.h>
#ifdef PLATFORM_3DS
#include "gyro_3ds.h"
#include "paths_public_3ds.h"
#include <windows.h>
#endif
#endif

// the Linux and macOS ports' compat header names its own fopen (a game path's
// case-insensitive lookup): this file works on real paths, as the port's
// settings.cpp did
#ifdef fopen
#undef fopen
#endif

char *InitUserDirectories(); // osw.cpp's (osw_linux.cpp's): the user folder

namespace {

bool SameText(const std::string &a, const char *b) {
  size_t length = strlen(b);
  if (a.size() != length)
    return false;
  for (size_t i = 0; i < length; i++) {
    if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i]))
      return false;
  }
  return true;
}

std::string Trim(const std::string &text) {
  size_t first = text.find_first_not_of(" \t\r\n");
  if (first == std::string::npos)
    return "";
  size_t last = text.find_last_not_of(" \t\r\n");
  return text.substr(first, last - first + 1);
}

// the key's place in UserSettingsKeys, or NUM_USER_SETTINGS_KEYS (after every
// key) for one the game doesn't write
int KeyIndex(const std::string &section, const std::string &key) {
  for (int i = 0; i < NUM_USER_SETTINGS_KEYS; i++) {
    if (SameText(section, UserSettingsKeys[i].section) &&
        SameText(key, UserSettingsKeys[i].key))
      return i;
  }
  return NUM_USER_SETTINGS_KEYS;
}

const UserSettingsKey *FindSchemaKey(const char *section, const char *key) {
  int i = KeyIndex(section, key);
  return i < NUM_USER_SETTINGS_KEYS ? &UserSettingsKeys[i] : nullptr;
}

} // namespace

// ---- the text file ----

void CIniDocument::Parse(const std::string &text) {
  lines.clear();
  unread.clear();
  std::string section;
  size_t start = 0;
  int number = 0;
  // a UTF-8 byte order mark, as Notepad may save one
  if (text.size() >= 3 && (unsigned char)text[0] == 0xef &&
      (unsigned char)text[1] == 0xbb && (unsigned char)text[2] == 0xbf)
    start = 3;
  while (start < text.size()) {
    size_t end = text.find('\n', start);
    if (end == std::string::npos)
      end = text.size();
    Line line;
    line.text = text.substr(start, end - start);
    if (!line.text.empty() && line.text[line.text.size() - 1] == '\r')
      line.text.erase(line.text.size() - 1);
    line.header = false;
    number++;
    std::string trimmed = Trim(line.text);
    if (!trimmed.empty() && trimmed[0] == '[' &&
        trimmed.find(']') != std::string::npos) {
      section = Trim(trimmed.substr(1, trimmed.find(']') - 1));
      line.header = true;
    } else if (!trimmed.empty() && trimmed[0] != ';' && trimmed[0] != '#') {
      size_t equals = trimmed.find('=');
      if (equals != std::string::npos && equals > 0) {
        line.key = Trim(trimmed.substr(0, equals));
        line.value = Trim(trimmed.substr(equals + 1));
      } else {
        unread.push_back(number);
      }
    }
    line.section = section;
    lines.push_back(line);
    start = end + 1;
  }
}

std::string CIniDocument::Write() const {
#ifdef _WIN32
  const char *newline = "\r\n"; // Notepad's
#else
  const char *newline = "\n";
#endif
  std::string text;
  for (size_t i = 0; i < lines.size(); i++) {
    text += lines[i].text;
    text += newline;
  }
  return text;
}

int CIniDocument::FindKey(const char *section, const char *key) const {
  for (size_t i = 0; i < lines.size(); i++) {
    if (!lines[i].key.empty() && SameText(lines[i].section, section) &&
        SameText(lines[i].key, key))
      return (int)i;
  }
  return -1;
}

int CIniDocument::FindSection(const char *section) const {
  for (size_t i = 0; i < lines.size(); i++) {
    if (lines[i].header && SameText(lines[i].section, section))
      return (int)i;
  }
  return -1;
}

bool CIniDocument::Get(const char *section, const char *key,
                       std::string *value) const {
  int i = FindKey(section, key);
  if (i < 0)
    return false;
  *value = lines[i].value;
  return true;
}

bool CIniDocument::Has(const char *section, const char *key) const {
  return FindKey(section, key) >= 0;
}

void CIniDocument::Set(const char *section, const char *key,
                       const std::string &value) {
  int i = FindKey(section, key);
  if (i >= 0) {
    if (lines[i].value == value)
      return;
    lines[i].value = value;
    lines[i].text = lines[i].key + "=" + value;
    return;
  }

  int header = FindSection(section);
  if (header < 0) {
    // a section the file doesn't have: at the end, after a blank line
    if (!lines.empty() && !Trim(lines[lines.size() - 1].text).empty()) {
      Line blank;
      blank.header = false;
      blank.section = lines[lines.size() - 1].section;
      lines.push_back(blank);
    }
    Line line;
    line.text = std::string("[") + section + "]";
    line.section = section;
    line.header = true;
    lines.push_back(line);
    header = (int)lines.size() - 1;
  }

  // after the last key of the section that comes before it in UserSettingsKeys
  // (a key the game doesn't write comes after them all), else right after the
  // header
  int mine = KeyIndex(section, key);
  size_t at = header + 1;
  for (size_t j = header + 1; j < lines.size() && !lines[j].header; j++) {
    if (!lines[j].key.empty() &&
        KeyIndex(lines[j].section, lines[j].key) <= mine)
      at = j + 1;
  }

  std::vector<Line> added;
  const UserSettingsKey *schema = FindSchemaKey(section, key);
  if (schema && schema->comment) {
    Line comment;
    comment.text = std::string("; ") + schema->comment;
    comment.section = lines[header].section;
    comment.header = false;
    added.push_back(comment);
  }
  Line line;
  line.text = std::string(key) + "=" + value;
  line.section = lines[header].section;
  line.key = key;
  line.value = value;
  line.header = false;
  added.push_back(line);
  lines.insert(lines.begin() + at, added.begin(), added.end());
}

void CIniDocument::Remove(const char *section, const char *key) {
  int i = FindKey(section, key);
  if (i < 0)
    return;
  lines.erase(lines.begin() + i);
  // its comment, if it's the one the game puts there
  const UserSettingsKey *schema = FindSchemaKey(section, key);
  if (i > 0 && schema && schema->comment &&
      lines[i - 1].text == std::string("; ") + schema->comment)
    lines.erase(lines.begin() + i - 1);
}

// ---- the keys ----

const char *const UserSettingsSections[] = {
    "Display",
    "Audio",
    "Controls",
    "Bindings",
#ifndef PLATFORM_3DS
    "Player2",
    "Player2Bindings",
#endif
    "Game",
    "Port"};
const int NUM_USER_SETTINGS_SECTIONS =
    sizeof(UserSettingsSections) / sizeof(UserSettingsSections[0]);

// each section's description, above its header in a new file
static const char *const SectionDescriptions[] = {
    // Display
    nullptr,
    // Audio
    nullptr,
    // Controls
    nullptr,
    // Bindings
    "; Each action's controls, in the order the menu lists them, separated by "
    "commas: Key:<key> and Key2:<key> (the\n"
    "; two keyboard keys an action can have), Mouse:<button> and Pad:<button>; "
    "nothing after the = for none.\n"
    "; Keys: A to Z, 0 to 9, the other characters as they are (Space and Comma "
    "by name), Esc, F1 to F12, Ins, Del,\n"
    "; Home, End, PgUp, PgDn, Up, Down, Left, Right, Num0 to Num9, Num/, Num*, "
    "Num-, Num+, Num., NumEnter, NumLock,\n"
    "; ScrollLock, Pause, Backspace, Tab, CapsLock, Enter, LShift, RShift, "
    "Shift, LCtrl, RCtrl, LAlt, RAlt, LWin,\n"
    "; RWin, Menu, or #<code> for any other. Mouse: Left, Middle, Right, "
    "WheelUp, WheelDown, X1, X2.\n"
    "; Pad (a game controller, as an Xbox pad names its buttons): B, A, X, Y, "
    "LT, RT, LB, RB, Back, LS, RS, Start,\n"
    "; DpadUp, DpadRight, DpadDown, DpadLeft, or 1 to 16 (another joypad's "
    "button numbers, PC's JOY1 to JOY16).",
#ifndef PLATFORM_3DS
    // Player2
    "; The second player's pad in the two-player games (#5954): the pad that "
    "starts a game at its 2 PLAYER pickup.",
    // Player2Bindings
    "; The second player's pad's controls: Pad:<button> only, as in "
    "[Bindings]; nothing after the = for none.",
#endif
    // Game
    nullptr,
// Port
#ifdef PLATFORM_3DS
    "; New Nintendo 3DS display, visual effect, and bottom-screen settings.",
#else
    "; What the game keeps for itself between starts (not settings).",
#endif
};

void CIniDocument::AddSkeleton() {
#ifdef PLATFORM_3DS
  static const char *const top =
      "; GTA: San Andreas settings for New Nintendo 3DS: menu options, "
      "controls, and port settings.\n"
      "; The game reads this file on startup and rewrites it when a setting "
      "changes; edit it while the\n"
      "; game is closed. Any unreadable value falls back to its default. "
      "Legacy gta_sa.set and\n"
      "; settings.ini are imported once when no sa.ini exists and ignored "
      "afterwards.";
#else
  static const char *const top =
      "; GTA: San Andreas's settings (sa_modern): the menu's settings, the "
      "controls and the builds' own settings.\n"
      "; The game reads this file when it starts and writes it again when a "
      "setting changes, so edit it while the\n"
      "; game isn't running. A value the game can't read is replaced by its "
      "default, with a line on its output.\n"
      "; docs/settings.md lists every key. Made from gta_sa.set and the "
      "registry (settings.ini on Linux and macOS)\n"
      "; when there was no sa.ini; those are no longer read.";
#endif
  std::string text = top;
  for (int i = 0; i < NUM_USER_SETTINGS_SECTIONS; i++) {
    text += "\n\n";
    if (SectionDescriptions[i]) {
      text += SectionDescriptions[i];
      text += "\n";
    }
    text += std::string("[") + UserSettingsSections[i] + "]";
  }
  text += "\n";
  Parse(text);
}

const UserSettingsKey UserSettingsKeys[] = {
    {"Display", "Renderer",
     "The renderer: d3d9, opengl or vulkan on Windows; gles2 or vulkan on "
     "Linux; metal on macOS"},
    {"Display", "Display",
     "The display (adapter) the game opens on: 0 the first, 1 the second..."},
    {"Display", "Resolution",
     "The screen's size and colour depth: <width>x<height>x<depth>, one the "
     "display has"},
#ifndef PLATFORM_3DS
    {"Display", "WindowMode",
     "fullscreen (the default), borderless (the whole monitor at the desktop's "
     "mode, the Resolution scaled to it) or"
     " windowed (a window that can be sized, first of the Resolution's size)"},
#endif
    {"Display", "SkipDeviceWindow",
     "1 starts without the device selection window (its \"Don't ask again\"), "
     "0 shows it at every start"},
#ifdef PLATFORM_3DS
    {"Display", "FrameLimit",
     "Frames a second at most: 30 (the default) or 20"},
#else
    {"Display", "FrameLimit",
     "Frames a second at most: 25, 30, 60, 90, 120, 140, 300, or 0 for no "
     "limit"},
#endif
    {"Display", "VerticalSync",
     "1 waits for the display's refresh (no tearing), 0 doesn't (the least "
     "latency)"},
    {"Display", "FramePacing",
     "1 starts a frame once the last one is shown (Vulkan), 0 doesn't"},
    {"Display", "Brightness", "0 to 384"},
#ifdef PLATFORM_3DS
    {"Display", "DrawDistance", "0.5 to 1.8"},
    {"Display", "DrawDistanceToFog",
     "0 (the default) uses each model's own range times DrawDistance; 1 draws "
     "the map out into the fog"},
#else
    {"Display", "DrawDistance",
     "Graphics' Draw Distance, 0.925 to 4.0 (PC's most was 1.8): how far each "
     "thing is drawn, as a scale on its own"
     " range, so how far detailed models reach. With DrawDistanceToFog on it "
     "still counts: each thing is drawn to"
     " whichever is further, its own range times this or where the fog hides "
     "it"},
    {"Display", "DrawDistanceToFog",
     "Graphics' Draw Into Fog: 1 (the default) also draws the map out into the "
     "fog, each thing as far as it can still"
     " be seen through it, so nothing pops in in clear air; it costs frame "
     "time (more is drawn). 0 is PC's: each"
     " thing to its own range times DrawDistance"},
    {"Display", "DrawBeyondFarClip",
     "1 (the default) draws what crosses the far clip whole, in the fog's "
     "colour past it, instead of cutting it off"
     " there with a straight edge; 0 is PC's"},
    {"Display", "FogFadeInMs",
     "Milliseconds the map's things (buildings, trees, rocks, props) fade in "
     "over when they come into range or load"
     " late, 0 to 5000 (500 the default); 0 is PC's: they appear at once"},
    {"Display", "FogFadePercent",
     "With DrawDistanceToFog, how much of its draw range a thing fades out "
     "over at the fog's edge, 0 to 50 percent"
     " (10 the default); 0 is PC's 20 m"},
    {"Display", "FogDrawPixels",
     "With DrawDistanceToFog, how many pixels a thing still shows through the "
     "fog where it starts to be drawn, 0 to"
     " 16 (3 the default; 4 was the first; 0 draws everything to the far "
     "clip): lower draws things deeper in the fog,"
     " and costs more"},
    {"Display", "GrassDistance",
     "1 (the default) to 3 times how far the grass goes: 1 is further out with "
     "DrawDistance above 1.8 (PC's most),"
     " fading out at its edge and thinning with distance, at most 500 m; it "
     "costs frame time. 0 is PC's: grass to"
     " 60-80 m whatever DrawDistance is"},
    {"Display", "FixAlphaEdges",
     "1 (the default) draws the soft edges of see-through textures (plants, "
     "bushes, grilles) after what's behind them,"
     " so they don't hide it or show a blue outline; 0 is PC's"},
#endif
    {"Display", "VisualFXQuality", "0 low, 1 medium, 2 high, 3 very high"},
    {"Display", "Antialiasing",
     "1 none, 2 to 4 (PC's levels), 8 or 16 samples, as far as the graphics "
     "card has them"},
    {"Display", "FXAA", "1 for FXAA (with any Antialiasing), 0 for none"},
    {"Display", "SmoothGradients",
     "1 smooths the colour bands in gradients, 0 is PC's 8-bit frame"},
#ifndef PLATFORM_3DS
    {"Display", "PS2Visuals",
     "Display > Graphics' PS2 Visuals: 1 takes the PlayStation 2's look (its "
     "post effects and timecycp.dat's colours"
     " so far), 0 (the default) is PC's"},
    {"Display", "VectorArt",
     "Display > Graphics' Vector Map and Icons: 1 (the default) draws the "
     "radar "
     "map and the icons from vector/'s SVG files, 0 is PC's textures"},
    {"Display", "RenderScale",
     "The 3D scene's resolution over the screen's, 0.5 to 4 (1 the default): "
     "above 1 supersampled, below 1 upscaled;"
     " the HUD and the menus stay at the screen's"},
    {"Display", "CarSpawnDistance",
     "How far out the traffic and the parked cars appear and go, 1 (PC's, the "
     "default) to 3 times PC's, with as many"
     " more cars to fill it (to 70): costs frame time"},
    {"Display", "PedSpawnDistance",
     "How far out the people in the streets appear and go, 1 (PC's, the "
     "default) to 3 times PC's, with as many more"
     " peds to fill it (to 110): costs frame time"},
    {"Display", "MenuStyle",
     "1 the PlayStation 2's menu (tabs, the default), 0 PC's menu"},
#endif
    {"Display", "MipMapping", "0 or 1"},
    {"Display", "Subtitles", "0 or 1"},
    {"Display", "HUD", "0 or 1"},
    {"Display", "RadarMode", "0 the map and blips, 1 the blips only, 2 off"},
    {"Display", "MapLegend", "0 or 1"},
    {"Display", "Widescreen",
     "PC's Widescreen row: kept, not used (the game is always widescreen)"},
    {"Display", "HudAspect",
     "0 the HUD in a 4:3 box in the middle (the default), 1 at the screen's "
     "edges (Widescreen)"},
    {"Display", "HudScale",
     "The HUD's size in percent, 50 to 150 (100 the default); not the menus"},
    {"Display", "SubtitleSize",
     "The subtitles' size in percent, 50 to 200 (100 the default)"},
    {"Display", "SubtitleColour",
     "0 white (the default), 1 yellow, 2 cyan, 3 green, 4 orange, 5 pink"},
    {"Display", "SubtitleBackground",
     "0 none (the default), 1 black, 2 grey, 3 dark blue"},
    {"Display", "SubtitleOpacity",
     "The subtitles' background's opacity in percent: 25, 50, 75 (the default) "
     "or 100"},
    {"Audio", "SfxVolume", "0 to 64"},
    {"Audio", "RadioVolume", "0 to 64"},
    {"Audio", "RadioStation",
     "0 police, 1 Playback FM, 2 K-Rose, 3 K-DST, 4 Bounce FM, 5 SF-UR, 6 "
     "Radio Los Santos, 7 Radio X, 8 CSR 103.9,"
     " 9 K-Jah West, 10 Master Sounds 98.3, 11 WCTR, 12 User Track Player, 13 "
     "off"},
    {"Audio", "RadioAutoTune", "0 or 1"},
    {"Audio", "RadioEQ", "0 or 1"},
    {"Audio", "UserTrackAutoScan", "0 or 1"},
    {"Audio", "UserTrackPlayMode", "0 radio, 1 random, 2 sequential"},
    {"Audio", "LastUserTrack",
     "The user track the User Track Player played last"},
    {"Controls", "ControlMethod", "0 the mouse and keyboard, 1 a joypad"},
    {"Controls", "MouseSensitivity", "Above 0, up to 0.005"},
    {"Controls", "InvertMouse", "The menu's Invert Mouse row: 1 on, 0 off"},
    {"Controls", "SteerWithMouse", "0 or 1"},
    {"Controls", "FlyWithMouse", "0 or 1"},
    {"Controls", "MouseSmoothing",
     "Milliseconds the mouse's movement is spread over (no menu row): 0 (none) "
     "to 50"},
    {"Controls", "InvertPadLeftX", "0 or 1"},
    {"Controls", "InvertPadLeftY", "0 or 1"},
    {"Controls", "InvertPadRightX", "0 or 1"},
    {"Controls", "InvertPadRightY", "0 or 1"},
    {"Controls", "InvertPadLeftAxis", "0 or 1"},
    {"Controls", "InvertPadRightAxis", "0 or 1"},
    {"Controls", "Vibration", "1 the pad shakes, 0 it doesn't"},
#ifdef PLATFORM_3DS
    {"Controls", "CirclePadSensitivity",
     "Circle Pad movement sensitivity in percent, 25 to 300 (100 the default)"},
    {"Controls", "CStickSensitivity",
     "C-Stick camera sensitivity in percent, 25 to 300 (100 the default)"},
    {"Controls", "CStickDeadzone",
     "C-Stick radial deadzone in percent, 5 to 40 (15 the default)"},
    {"Controls", "StickCurve",
     "Stick response curve: 0 linear, 1 smooth (the default), 2 fine"},
    {"Controls", "VehicleCamera",
     "0 swings back (the default), 1 stays where it is turned, 2 stays for "
     "turrets alone"},
    {"Controls", "FootCamera",
     "On foot: 0 swings back behind the player (the default), 1 stays where it "
     "is turned"},
    {"Controls", "SwapCStickDpad",
     "1 swaps the physical C-Stick and D-Pad in gameplay (Old 3DS bottom "
     "screen uses a compact touch D-Pad), 0 off (the default)"},
    {"Controls", "CirclePadPro",
     "1 polls an Old 3DS Circle Pad Pro over IR for C-Stick, ZL, ZR, and R, 0 "
     "off (the default)"},
    {"Controls", "TouchDebounce",
     "Touchscreen drop hold delay step: 0 off, 1 0.10 s, 2 0.15 s (the default), 3 0.20 s, 4..11 0.30..1.00 s"},
    {"Controls", "GyroAim",
     "0 off (New 3DS default), 1 on foot and in turret vehicles, 2 on foot only (Old 3DS default)"},
    {"Controls", "GyroSensitivityPercent",
     "Gyroscope aiming sensitivity in percent, 10 to 300 (50 the default)"},
    {"Controls", "GyroLockBreak",
     "Turn that releases a lock-on: 0 off, 1 small, 2 medium (the default), 3 "
     "large"},
    {"Controls", "GyroBias",
     "Learned gyroscope rate at rest, x,y,z in hundredths of a degree per "
     "second"},
    {"Controls", "ControlMap",
     "Button and stick mapping, written by the Controls menu (none: the "
     "default layout)"},
#else
    {"Controls", "StickSensitivity",
     "Joypad Settings' Stick Sensitivity: the right stick's camera and aim, 50 "
     "to 200 (percent; 100 the default, PC's)"},
#endif
#define BINDING(name) {"Bindings", #name, NULL}
    BINDING(PED_FIREWEAPON),
    BINDING(PED_FIREWEAPON_ALT),
    BINDING(PED_CYCLE_WEAPON_RIGHT),
    BINDING(PED_CYCLE_WEAPON_LEFT),
    BINDING(GO_FORWARD),
    BINDING(GO_BACK),
    BINDING(GO_LEFT),
    BINDING(GO_RIGHT),
    BINDING(PED_SNIPER_ZOOM_IN),
    BINDING(PED_SNIPER_ZOOM_OUT),
    BINDING(VEHICLE_ENTER_EXIT),
    BINDING(CAMERA_CHANGE_VIEW_ALL_SITUATIONS),
    BINDING(PED_JUMPING),
    BINDING(PED_SPRINT),
    BINDING(PED_LOOKBEHIND),
    BINDING(PED_DUCK),
    BINDING(PED_ANSWER_PHONE),
    BINDING(PED_WALK),
    BINDING(VEHICLE_FIREWEAPON),
    BINDING(VEHICLE_FIREWEAPON_ALT),
    BINDING(VEHICLE_STEER_LEFT),
    BINDING(VEHICLE_STEER_RIGHT),
    BINDING(VEHICLE_STEER_UP),
    BINDING(VEHICLE_STEER_DOWN),
    BINDING(VEHICLE_ACCELERATE),
    BINDING(VEHICLE_BRAKE),
    BINDING(VEHICLE_RADIO_STATION_UP),
    BINDING(VEHICLE_RADIO_STATION_DOWN),
    BINDING(VEHICLE_RADIO_TRACK_SKIP),
    BINDING(VEHICLE_HORN),
    BINDING(TOGGLE_SUBMISSIONS),
    BINDING(VEHICLE_HANDBRAKE),
    BINDING(PED_1RST_PERSON_LOOK_LEFT),
    BINDING(PED_1RST_PERSON_LOOK_RIGHT),
    BINDING(VEHICLE_LOOKLEFT),
    BINDING(VEHICLE_LOOKRIGHT),
    BINDING(VEHICLE_LOOKBEHIND),
    BINDING(VEHICLE_MOUSELOOK),
    BINDING(VEHICLE_TURRETLEFT),
    BINDING(VEHICLE_TURRETRIGHT),
    BINDING(VEHICLE_TURRETUP),
    BINDING(VEHICLE_TURRETDOWN),
    BINDING(PED_CYCLE_TARGET_LEFT),
    BINDING(PED_CYCLE_TARGET_RIGHT),
    BINDING(PED_CENTER_CAMERA_BEHIND_PLAYER),
    BINDING(PED_LOCK_TARGET),
    BINDING(NETWORK_TALK),
    BINDING(CONVERSATION_YES),
    BINDING(CONVERSATION_NO),
    BINDING(GROUP_CONTROL_FWD),
    BINDING(GROUP_CONTROL_BWD),
    BINDING(PED_1RST_PERSON_LOOK_UP),
    BINDING(PED_1RST_PERSON_LOOK_DOWN),
    BINDING(NUM_OF_1STPERSON_ACTIONS),
    BINDING(TOGGLE_DPAD),
    BINDING(SWITCH_DEBUG_CAM_ON),
    BINDING(TAKE_SCREEN_SHOT),
    BINDING(SHOW_MOUSE_POINTER_TOGGLE),
    BINDING(SWITCH_CAM_DEBUG_MENU),
#ifndef PLATFORM_3DS
    // the second player's pad (#5954): Controller Setup with Player 2
    // chosen. The keyboard and the mouse are always the first player's
    {"Player2", "InvertPadLeftX", "0 or 1"},
    {"Player2", "InvertPadLeftY", "0 or 1"},
    {"Player2", "InvertPadRightX", "0 or 1"},
    {"Player2", "InvertPadRightY", "0 or 1"},
    {"Player2", "InvertPadLeftAxis", "0 or 1"},
    {"Player2", "InvertPadRightAxis", "0 or 1"},
    {"Player2", "Vibration", "1 the pad shakes, 0 it doesn't"},
    {"Player2", "StickSensitivity",
     "The right stick's camera and aim, 50 to 200 (percent; 100 the default)"},
#define PLAYER2_BINDING(name) {"Player2Bindings", #name, NULL}
    PLAYER2_BINDING(PED_FIREWEAPON),
    PLAYER2_BINDING(PED_FIREWEAPON_ALT),
    PLAYER2_BINDING(PED_CYCLE_WEAPON_RIGHT),
    PLAYER2_BINDING(PED_CYCLE_WEAPON_LEFT),
    PLAYER2_BINDING(GO_FORWARD),
    PLAYER2_BINDING(GO_BACK),
    PLAYER2_BINDING(GO_LEFT),
    PLAYER2_BINDING(GO_RIGHT),
    PLAYER2_BINDING(PED_SNIPER_ZOOM_IN),
    PLAYER2_BINDING(PED_SNIPER_ZOOM_OUT),
    PLAYER2_BINDING(VEHICLE_ENTER_EXIT),
    PLAYER2_BINDING(CAMERA_CHANGE_VIEW_ALL_SITUATIONS),
    PLAYER2_BINDING(PED_JUMPING),
    PLAYER2_BINDING(PED_SPRINT),
    PLAYER2_BINDING(PED_LOOKBEHIND),
    PLAYER2_BINDING(PED_DUCK),
    PLAYER2_BINDING(PED_ANSWER_PHONE),
    PLAYER2_BINDING(PED_WALK),
    PLAYER2_BINDING(VEHICLE_FIREWEAPON),
    PLAYER2_BINDING(VEHICLE_FIREWEAPON_ALT),
    PLAYER2_BINDING(VEHICLE_STEER_LEFT),
    PLAYER2_BINDING(VEHICLE_STEER_RIGHT),
    PLAYER2_BINDING(VEHICLE_STEER_UP),
    PLAYER2_BINDING(VEHICLE_STEER_DOWN),
    PLAYER2_BINDING(VEHICLE_ACCELERATE),
    PLAYER2_BINDING(VEHICLE_BRAKE),
    PLAYER2_BINDING(VEHICLE_RADIO_STATION_UP),
    PLAYER2_BINDING(VEHICLE_RADIO_STATION_DOWN),
    PLAYER2_BINDING(VEHICLE_RADIO_TRACK_SKIP),
    PLAYER2_BINDING(VEHICLE_HORN),
    PLAYER2_BINDING(TOGGLE_SUBMISSIONS),
    PLAYER2_BINDING(VEHICLE_HANDBRAKE),
    PLAYER2_BINDING(PED_1RST_PERSON_LOOK_LEFT),
    PLAYER2_BINDING(PED_1RST_PERSON_LOOK_RIGHT),
    PLAYER2_BINDING(VEHICLE_LOOKLEFT),
    PLAYER2_BINDING(VEHICLE_LOOKRIGHT),
    PLAYER2_BINDING(VEHICLE_LOOKBEHIND),
    PLAYER2_BINDING(VEHICLE_MOUSELOOK),
    PLAYER2_BINDING(VEHICLE_TURRETLEFT),
    PLAYER2_BINDING(VEHICLE_TURRETRIGHT),
    PLAYER2_BINDING(VEHICLE_TURRETUP),
    PLAYER2_BINDING(VEHICLE_TURRETDOWN),
    PLAYER2_BINDING(PED_CYCLE_TARGET_LEFT),
    PLAYER2_BINDING(PED_CYCLE_TARGET_RIGHT),
    PLAYER2_BINDING(PED_CENTER_CAMERA_BEHIND_PLAYER),
    PLAYER2_BINDING(PED_LOCK_TARGET),
    PLAYER2_BINDING(NETWORK_TALK),
    PLAYER2_BINDING(CONVERSATION_YES),
    PLAYER2_BINDING(CONVERSATION_NO),
    PLAYER2_BINDING(GROUP_CONTROL_FWD),
    PLAYER2_BINDING(GROUP_CONTROL_BWD),
    PLAYER2_BINDING(PED_1RST_PERSON_LOOK_UP),
    PLAYER2_BINDING(PED_1RST_PERSON_LOOK_DOWN),
    PLAYER2_BINDING(NUM_OF_1STPERSON_ACTIONS),
    PLAYER2_BINDING(TOGGLE_DPAD),
    PLAYER2_BINDING(SWITCH_DEBUG_CAM_ON),
    PLAYER2_BINDING(TAKE_SCREEN_SHOT),
    PLAYER2_BINDING(SHOW_MOUSE_POINTER_TOGGLE),
    PLAYER2_BINDING(SWITCH_CAM_DEBUG_MENU),
#undef PLAYER2_BINDING
#endif
#undef BINDING
    {"Game", "Language", "English, French, German, Italian or Spanish"},
#ifdef PLATFORM_3DS
    {"Game", "SkipIntro",
     "0 (the default) shows the startup title screens, 1 skips straight into "
     "loading"},
#else
    {"Game", "SkipIntro",
     "1 skips the logos and the intro movie at the start, 0 shows them"},
#endif
    {"Game", "SavePhotosToGallery",
     "0 or 1: the camera's photos saved in the Gallery folder"},
#ifndef PLATFORM_3DS
    {"Game", "DiscordPresence",
     "1 shows what you're doing in Discord, 0 doesn't"},
    {"Game", "LogFile",
     "1 writes the game's log (what it says on its output) to gta_sa.log next "
     "to this file, made new at each start; 0"
     " (the default) doesn't"},
#endif
    {"Game", "StreamingBudgetMs",
     "Milliseconds a frame may spend loading the world's models as they stream "
     "in, 0 to 50 (3 the default); 0 is PC's"
     " one batch a frame"},
#ifdef PLATFORM_3DS
    {"Game", "SkyStreaming",
     "0 (the default) uses PC's 50 m ceiling; 1 streams what is ahead when "
     "flying high"},
    {"Game", "StreamingLookAheadMs",
     "Milliseconds ahead of a moving camera to stream in, 0 (the default) to "
     "5000"},
    {"Game", "StreamingBigBuildingsInView",
     "0 (the default) streams only nearby or ahead big buildings; 1 streams "
     "all on screen"},
#else
    {"Game", "SkyStreaming",
     "1 (the default) streams in what's ahead when flying high, 0 is PC's: "
     "nothing on screen is asked for above 50 m"},
    {"Game", "StreamingMemoryMB",
     "Megabytes of the world's models kept loaded before the least used go, 50 "
     "(PC's) to 1024 (512 on 32-bit builds),"
     " 512 the default"},
    {"Game", "StreamingVehicleModels",
     "Vehicle models kept loaded before the least used go, 22 (PC's) to 212 "
     "(every one), 100 the default; stream.ini's"
     " vehicles line no longer counts"},
    {"Game", "TrafficVariety",
     "Display > Other's Traffic Variety: 1 keeps more of the zone's car models "
     "loaded, changes them more often and"
     " picks those with fewer copies on the road; 0 (the default) is PC's"},
    {"Game", "KeepTrafficWhenTurning",
     "Display > Other's Keep Traffic When Turning: 1 keeps the cars and peds "
     "seen in the last 20 s when the camera turns"
     " away; 0 (the default) is PC's, which removes them 3 or 4 s after"},
    {"Game", "StreamingLookAheadMs",
     "Milliseconds ahead of a moving camera to stream in what will be in view, "
     "0 to 5000 (2000 the default); 0 is"
     " PC's"},
    {"Game", "StreamingKeepCurrentIpls",
     "1 (the default) keeps the map's sections around a fast vehicle loaded as "
     "well as those ahead, 0 is PC's: only"
     " those ahead, so above about 120 m/s one is dropped and loaded again "
     "with LOADCOL"},
    {"Game", "StreamingBigBuildingsInView",
     "1 (the default) streams in every big building and LOD on screen, 0 is "
     "PC's: only those ahead or close by"},
#endif
    {"Game", "ShowMissingAssets",
     "1 (the default) shows a checker for a texture and a MISSING box for a "
     "model the game couldn't load, 0 is PC's:"
     " nothing is drawn"},
#ifndef PLATFORM_3DS
    {"Game", "StreamingPrefetch",
     "Linux and macOS: how many of the files the streaming will read next are "
     "asked of the OS ahead, 0 to 64 (8 the"
     " default); 0 is PC's: nothing is read before it's needed"},
#endif
    {"Game", "StreamingBufferKB",
     "Kilobytes of the buffer the world's models are read into, 0 (the "
     "default: PC's, as big as the largest file) to"
     " 65536; never less than the largest file"},
#ifdef PLATFORM_3DS
    {"Port", "Lighting",
     "0 the colours of the PC version (the default), 1 of the PlayStation 2 "
     "version"},
    {"Port", "Bloom",
     "1 enables bloom / radiosity (the default), 0 disables it"},
    {"Port", "Shadows",
     "1 enables cast shadows (the default), 0 disables all cast shadows"},
    {"Port", "RealTimeShadow",
     "1 enables real-time player shadow in 2D (the default), 0 uses blob "
     "shadow"},
    {"Port", "StencilShadows",
     "0 off (the default), 1 enables stencil shadows at 20 FPS in 2D"},
    {"Port", "FragLighting",
     "1 enables per-fragment ped lighting in 2D (the default), 0 uses vertex "
     "lighting"},
    {"Port", "MatFxEnv",
     "1 enables vehicle reflections in 2D (the default), 0 disables them"},
    {"Port", "HqTextures",
     "0 uses 16-bit alpha textures (the default), 1 uses 32-bit textures after "
     "restart"},
    {"Port", "GpuSkinning",
     "1 enables hardware GPU skinning (the default), 0 uses CPU skinning"},
    {"Port", "Stereo3D", "0 off (the default), 1 enables Stereoscopic 3D"},
    {"Port", "Top2DMode",
     "Top screen 2D mode: 0 400x240 (the default), 2 800x240 wide (legacy 1 "
     "migrates to 2)"},
    {"Port", "TopHud",
     "Top screen HUD: 0 auto (the default), 1 full, 2 minimal"},
    {"Port", "BottomScreen",
     "Bottom screen: 0 full map (New 3DS default), 1 Grove split, 2 panorama, "
     "3 off, 4 touch sticks, 5 Old 3DS (Old 3DS default), 6 ZL/ZR + Map"},
    {"Port", "BottomBrightness",
     "Bottom screen brightness, 0 to 16 (16 the default)"},
    {"Port", "FpsCounter",
     "0 hides the frame counter (the default), 1 shows it"},
    {"Port", "BannerPreset",
     "HOME Menu banner preset: 0 default (the default), 1 Grove Drive-By, 2 "
     "Grove vs Ballas, 3 LSPD Chase, 4 Iconic Ride"},
#endif
    {"Port", "RendererNote", nullptr},
    {"Port", "RendererStarting", nullptr},
    {"Port", "CrashReportShown", nullptr},
    {"Port", "ImportedVideoMode", nullptr},
#ifdef PLATFORM_3DS
    {"Port", "WorldShadows", nullptr},
    {"Port", "HeatHaze", nullptr},
    {"Port", "SkyCut", nullptr},
    {"Port", "MipFilter", nullptr},
    {"Port", "BottomMapRate", nullptr},
    {"Port", "FontOutline", nullptr},
    {"Port", "WorldLimits", nullptr},
    {"Port", "PedDensity", nullptr},
    {"Port", "VehicleDensity", nullptr},
    {"Port", "FarStagger", nullptr},
#else
    {"Port", "WindowRect", nullptr},
#endif
};
const int NUM_USER_SETTINGS_KEYS =
    sizeof(UserSettingsKeys) / sizeof(UserSettingsKeys[0]);

// the [Bindings] keys: the action names, from UserSettingsKeys
const char *const UserSettingsActionNames[USER_SETTINGS_NUM_ACTIONS] = {
    "PED_FIREWEAPON",
    "PED_FIREWEAPON_ALT",
    "PED_CYCLE_WEAPON_RIGHT",
    "PED_CYCLE_WEAPON_LEFT",
    "GO_FORWARD",
    "GO_BACK",
    "GO_LEFT",
    "GO_RIGHT",
    "PED_SNIPER_ZOOM_IN",
    "PED_SNIPER_ZOOM_OUT",
    "VEHICLE_ENTER_EXIT",
    "CAMERA_CHANGE_VIEW_ALL_SITUATIONS",
    "PED_JUMPING",
    "PED_SPRINT",
    "PED_LOOKBEHIND",
    "PED_DUCK",
    "PED_ANSWER_PHONE",
    "PED_WALK",
    "VEHICLE_FIREWEAPON",
    "VEHICLE_FIREWEAPON_ALT",
    "VEHICLE_STEER_LEFT",
    "VEHICLE_STEER_RIGHT",
    "VEHICLE_STEER_UP",
    "VEHICLE_STEER_DOWN",
    "VEHICLE_ACCELERATE",
    "VEHICLE_BRAKE",
    "VEHICLE_RADIO_STATION_UP",
    "VEHICLE_RADIO_STATION_DOWN",
    "VEHICLE_RADIO_TRACK_SKIP",
    "VEHICLE_HORN",
    "TOGGLE_SUBMISSIONS",
    "VEHICLE_HANDBRAKE",
    "PED_1RST_PERSON_LOOK_LEFT",
    "PED_1RST_PERSON_LOOK_RIGHT",
    "VEHICLE_LOOKLEFT",
    "VEHICLE_LOOKRIGHT",
    "VEHICLE_LOOKBEHIND",
    "VEHICLE_MOUSELOOK",
    "VEHICLE_TURRETLEFT",
    "VEHICLE_TURRETRIGHT",
    "VEHICLE_TURRETUP",
    "VEHICLE_TURRETDOWN",
    "PED_CYCLE_TARGET_LEFT",
    "PED_CYCLE_TARGET_RIGHT",
    "PED_CENTER_CAMERA_BEHIND_PLAYER",
    "PED_LOCK_TARGET",
    "NETWORK_TALK",
    "CONVERSATION_YES",
    "CONVERSATION_NO",
    "GROUP_CONTROL_FWD",
    "GROUP_CONTROL_BWD",
    "PED_1RST_PERSON_LOOK_UP",
    "PED_1RST_PERSON_LOOK_DOWN",
    "NUM_OF_1STPERSON_ACTIONS",
    "TOGGLE_DPAD",
    "SWITCH_DEBUG_CAM_ON",
    "TAKE_SCREEN_SHOT",
    "SHOW_MOUSE_POINTER_TOGGLE",
    "SWITCH_CAM_DEBUG_MENU",
};

#ifdef PLATFORM_3DS
const int UserSettingsFrameLimits[] = {30, 20};
#else
const int UserSettingsFrameLimits[] = {25, 30, 60, 90, 120, 140, 300, 0};
#endif
const int NUM_USER_SETTINGS_FRAME_LIMITS =
    sizeof(UserSettingsFrameLimits) / sizeof(UserSettingsFrameLimits[0]);

bool IsUserSettingsFrameLimit(int limit) {
  for (int i = 0; i < NUM_USER_SETTINGS_FRAME_LIMITS; i++) {
    if (UserSettingsFrameLimits[i] == limit)
      return true;
  }
  return false;
}

// ---- values as text ----

namespace {

const char *const LanguageNames[USER_SETTINGS_NUM_LANGUAGES] = {
    "English", "French", "German", "Italian", "Spanish"};

std::string IntText(long value) {
  char text[32];
  sprintf(text, "%ld", value);
  return text;
}

// the shortest text that reads back as the same float
std::string FloatText(float value) {
  char text[64];
  for (int digits = 6; digits <= 9; digits++) {
    sprintf(text, "%.*g", digits, (double)value);
    if ((float)strtod(text, nullptr) == value)
      break;
  }
  return text;
}

bool ParseInt(const std::string &text, long *value) {
  if (text.empty())
    return false;
  char *end;
  errno = 0;
  long number = strtol(text.c_str(), &end, 10);
  if (*end != '\0' || errno != 0)
    return false;
  *value = number;
  return true;
}

bool ParseFloat(const std::string &text, float *value) {
  if (text.empty())
    return false;
  char *end;
  double number = strtod(text.c_str(), &end);
  // a number, not NaN or an infinity
  if (*end != '\0' || !isfinite(number))
    return false;
  *value = (float)number;
  return true;
}

void SayUnread(const char *section, const char *key, const std::string &value,
               const char *what) {
  PortLogWarn("sa.ini: [%s] %s=%s isn't %s; the default is used\n", section,
              key, value.c_str(), what);
}

// A key of the menu's: an integer from lowest to highest, a bool (0 or 1), a
// float in a range, or a name
bool ReadInt(const CIniDocument &document, const char *section, const char *key,
             long lowest, long highest, int *value, bool *present) {
  std::string text;
  if (!document.Get(section, key, &text))
    return false;
  *present = true;
  long number;
  if (!ParseInt(text, &number) || number < lowest || number > highest) {
    char what[64];
    sprintf(what, "a number from %ld to %ld", lowest, highest);
    SayUnread(section, key, text, what);
    return false;
  }
  *value = (int)number;
  return true;
}

void ReadBool(const CIniDocument &document, const char *section,
              const char *key, bool *value, bool *present) {
  int number;
  if (ReadInt(document, section, key, 0, 1, &number, present))
    *value = number != 0;
}

void ReadFloat(const CIniDocument &document, const char *section,
               const char *key, float lowest, float highest, float *value,
               bool *present) {
  std::string text;
  if (!document.Get(section, key, &text))
    return;
  *present = true;
  float number;
  // a little room for the text's rounding at the ends
  if (!ParseFloat(text, &number) || !(number >= lowest - 0.0001f) ||
      !(number <= highest + 0.0001f)) {
    char what[64];
    sprintf(what, "a number from %g to %g", (double)lowest, (double)highest);
    SayUnread(section, key, text, what);
    return;
  }
  *value = number;
}

const char *const JoyInvertKeys[6] = {
    "InvertPadLeftX",  "InvertPadLeftY",    "InvertPadRightX",
    "InvertPadRightY", "InvertPadLeftAxis", "InvertPadRightAxis"};

} // namespace

void MenuSettingsWrite(const CMenuSettings &settings, CIniDocument &document) {
  document.Set("Display", "Brightness", IntText(settings.brightness));
  document.Set("Display", "DrawDistance", FloatText(settings.lod));
  document.Set("Display", "VisualFXQuality", IntText(settings.fxQuality));
  document.Set("Display", "Antialiasing", IntText(settings.antiAliasing));
  document.Set("Display", "MipMapping", IntText(settings.mipMap));
  document.Set("Display", "Subtitles", IntText(settings.subtitles));
  document.Set("Display", "HUD", IntText(settings.hud));
  document.Set("Display", "RadarMode", IntText(settings.radarMode));
  document.Set("Display", "MapLegend", IntText(settings.legend));
  document.Set("Display", "Widescreen", IntText(settings.wideScreen));
  document.Set("Audio", "SfxVolume", IntText(settings.sfxVolume));
  document.Set("Audio", "RadioVolume", IntText(settings.musicVolume));
  document.Set("Audio", "RadioStation", IntText(settings.radioStation));
  document.Set("Audio", "RadioAutoTune", IntText(settings.autoRetune));
  document.Set("Audio", "RadioEQ", IntText(settings.bass));
  document.Set("Audio", "UserTrackAutoScan", IntText(settings.autoMediaScan));
  document.Set("Audio", "UserTrackPlayMode", IntText(settings.playMode));
  document.Set("Audio", "LastUserTrack", IntText((long)settings.lastUserTrack));
  document.Set("Controls", "ControlMethod", IntText(settings.controlMethod));
  document.Set("Controls", "MouseSensitivity", FloatText(settings.mouseAccel));
  document.Set("Controls", "InvertMouse", IntText(!settings.upAndDownInverted));
  document.Set("Controls", "SteerWithMouse", IntText(settings.mouseSteering));
  document.Set("Controls", "FlyWithMouse", IntText(settings.mouseFlying));
  for (int i = 0; i < 6; i++)
    document.Set("Controls", JoyInvertKeys[i], IntText(settings.joyInvert[i]));
  document.Set("Game", "Language",
               settings.language >= 0 &&
                       settings.language < USER_SETTINGS_NUM_LANGUAGES
                   ? std::string(LanguageNames[settings.language])
                   : IntText(settings.language));
  document.Set("Game", "SavePhotosToGallery", IntText(settings.savePhotos));
}

bool MenuSettingsRead(const CIniDocument &document, CMenuSettings *settings) {
  bool present = false;
  int number;

  if (ReadInt(document, "Display", "Brightness", 0,
              USER_SETTINGS_BRIGHTNESS_MAX, &number, &present))
    settings->brightness = number;
  ReadFloat(document, "Display", "DrawDistance", USER_SETTINGS_LOD_MIN,
            USER_SETTINGS_LOD_MAX, &settings->lod, &present);
  if (ReadInt(document, "Display", "VisualFXQuality", 0,
              USER_SETTINGS_NUM_FX_QUALITIES - 1, &number, &present))
    settings->fxQuality = number;
  if (ReadInt(document, "Display", "Antialiasing", 1, 16, &number, &present))
    settings->antiAliasing = number;
  ReadBool(document, "Display", "MipMapping", &settings->mipMap, &present);
  ReadBool(document, "Display", "Subtitles", &settings->subtitles, &present);
  ReadBool(document, "Display", "HUD", &settings->hud, &present);
  if (ReadInt(document, "Display", "RadarMode", 0, 2, &number, &present))
    settings->radarMode = number;
  ReadBool(document, "Display", "MapLegend", &settings->legend, &present);
  ReadBool(document, "Display", "Widescreen", &settings->wideScreen, &present);
  if (ReadInt(document, "Audio", "SfxVolume", 0, USER_SETTINGS_VOLUME_MAX,
              &number, &present))
    settings->sfxVolume = number;
  if (ReadInt(document, "Audio", "RadioVolume", 0, USER_SETTINGS_VOLUME_MAX,
              &number, &present))
    settings->musicVolume = number;
  if (ReadInt(document, "Audio", "RadioStation", 0,
              USER_SETTINGS_NUM_RADIO_STATIONS - 1, &number, &present))
    settings->radioStation = number;
  ReadBool(document, "Audio", "RadioAutoTune", &settings->autoRetune, &present);
  ReadBool(document, "Audio", "RadioEQ", &settings->bass, &present);
  ReadBool(document, "Audio", "UserTrackAutoScan", &settings->autoMediaScan,
           &present);
  if (ReadInt(document, "Audio", "UserTrackPlayMode", 0, 2, &number, &present))
    settings->playMode = number;
  {
    std::string text;
    if (document.Get("Audio", "LastUserTrack", &text)) {
      present = true;
      char *end;
      unsigned long track = strtoul(text.c_str(), &end, 10);
      if (text.empty() || *end != '\0' || track > 0xffffffffUL)
        SayUnread("Audio", "LastUserTrack", text, "a number");
      else
        settings->lastUserTrack = (unsigned)track;
    }
  }
  if (ReadInt(document, "Controls", "ControlMethod", 0, 1, &number, &present))
    settings->controlMethod = number;
  {
    // above 0: the camera divides by nothing, but a 0 leaves the mouse dead
    float accel = settings->mouseAccel;
    ReadFloat(document, "Controls", "MouseSensitivity", 0.0f,
              USER_SETTINGS_MOUSE_ACCEL_MAX, &accel, &present);
    if (accel > 0.0f)
      settings->mouseAccel = accel;
    else
      SayUnread("Controls", "MouseSensitivity", "0", "above 0");
  }
  bool invertMouse = !settings->upAndDownInverted;
  ReadBool(document, "Controls", "InvertMouse", &invertMouse, &present);
  settings->upAndDownInverted = !invertMouse;
  ReadBool(document, "Controls", "SteerWithMouse", &settings->mouseSteering,
           &present);
  ReadBool(document, "Controls", "FlyWithMouse", &settings->mouseFlying,
           &present);
  for (int i = 0; i < 6; i++)
    ReadBool(document, "Controls", JoyInvertKeys[i], &settings->joyInvert[i],
             &present);
  {
    std::string text;
    if (document.Get("Game", "Language", &text)) {
      present = true;
      long language;
      bool found = false;
      for (int i = 0; i < USER_SETTINGS_NUM_LANGUAGES; i++) {
        if (SameText(text, LanguageNames[i])) {
          settings->language = i;
          found = true;
        }
      }
      if (!found && ParseInt(text, &language) && language >= 0 &&
          language < USER_SETTINGS_NUM_LANGUAGES) {
        settings->language = (int)language;
        found = true;
      }
      if (!found)
        SayUnread("Game", "Language", text,
                  "English, French, German, Italian or Spanish");
    }
  }
  ReadBool(document, "Game", "SavePhotosToGallery", &settings->savePhotos,
           &present);
  return present;
}

// ---- the controls ----

namespace {

enum {
  WAY_KEYBOARD,
  WAY_KEYBOARD2,
  WAY_MOUSE,
  WAY_PAD,
};

const char *const WayPrefixes[USER_SETTINGS_NUM_WAYS] = {"Key", "Key2", "Mouse",
                                                         "Pad"};

// RsKeyCodes from rsESC, in order
const char *const
    SpecialKeyNames[USER_SETTINGS_KEY_NONE - USER_SETTINGS_KEY_FIRST] = {
        "Esc",       "F1",    "F2",       "F3",       "F4",         "F5",
        "F6",        "F7",    "F8",       "F9",       "F10",        "F11",
        "F12",       "Ins",   "Del",      "Home",     "End",        "PgUp",
        "PgDn",      "Up",    "Down",     "Left",     "Right",      "Num/",
        "Num*",      "Num+",  "Num-",     "Num.",     "Num1",       "Num2",
        "Num3",      "Num4",  "Num5",     "NumLock",  "Num6",       "Num7",
        "Num8",      "Num9",  "Num0",     "NumEnter", "ScrollLock", "Pause",
        "Backspace", "Tab",   "CapsLock", "Enter",    "LShift",     "RShift",
        "Shift",     "LCtrl", "RCtrl",    "LAlt",     "RAlt",       "LWin",
        "RWin",      "Menu",
};

const char *const MouseNames[USER_SETTINGS_MOUSE_HIGHEST] = {
    "Left", "Middle", "Right", "WheelUp", "WheelDown", "X1", "X2"};

// JOYBUTTON_ONE on: a game controller's buttons as SDL's pads give them
// (port/linux/platform/pads_sdl2.cpp's controllerButtons, the Windows exes'
// too), named as an Xbox pad names them
const char *const PadNames[USER_SETTINGS_JOY_HIGHEST] = {
    "B",    "A",  "X",  "Y",     "LT",     "RT",        "LB",       "RB",
    "Back", "LS", "RS", "Start", "DpadUp", "DpadRight", "DpadDown", "DpadLeft"};

bool IsBound(int way, unsigned initiator) {
  switch (way) {
  case WAY_KEYBOARD:
  case WAY_KEYBOARD2:
    return initiator != USER_SETTINGS_KEY_NONE;
  default:
    return initiator != 0;
  }
}

unsigned Unbound(int way) {
  return way == WAY_KEYBOARD || way == WAY_KEYBOARD2 ? USER_SETTINGS_KEY_NONE
                                                     : 0;
}

std::string KeyName(unsigned key) {
  char text[16];
  if (key == ' ')
    return "Space";
  if (key == ',')
    return "Comma";
  // a character as it is, but for the lower case letters, which a hand-written
  // letter isn't taken as (ParseKey takes one as the game's capital)
  if (key > ' ' && key < 127 && !(key >= 'a' && key <= 'z')) {
    text[0] = (char)key;
    text[1] = '\0';
    return text;
  }
  if (key >= USER_SETTINGS_KEY_FIRST && key < USER_SETTINGS_KEY_NONE)
    return SpecialKeyNames[key - USER_SETTINGS_KEY_FIRST];
  sprintf(text, "#%u", key);
  return text;
}

std::string BindingName(int way, unsigned initiator) {
  char text[16];
  switch (way) {
  case WAY_KEYBOARD:
  case WAY_KEYBOARD2:
    return KeyName(initiator);
  case WAY_MOUSE:
    if (initiator >= 1 && initiator <= USER_SETTINGS_MOUSE_HIGHEST)
      return MouseNames[initiator - 1];
    break;
  case WAY_PAD:
    if (initiator >= 1 && initiator <= USER_SETTINGS_JOY_HIGHEST)
      return PadNames[initiator - 1];
    break;
  }
  sprintf(text, "#%u", initiator);
  return text;
}

bool ParseKey(const std::string &name, unsigned *key) {
  if (name.size() == 1 && (unsigned char)name[0] > ' ' &&
      (unsigned char)name[0] < 127) {
    // a letter as the game keeps it, in capitals
    *key = (unsigned)toupper((unsigned char)name[0]);
    return true;
  }
  if (SameText(name, "Space")) {
    *key = ' ';
    return true;
  }
  if (SameText(name, "Comma")) {
    *key = ',';
    return true;
  }
  for (int i = 0; i < USER_SETTINGS_KEY_NONE - USER_SETTINGS_KEY_FIRST; i++) {
    if (SameText(name, SpecialKeyNames[i])) {
      *key = USER_SETTINGS_KEY_FIRST + i;
      return true;
    }
  }
  if (name.size() > 1 && name[0] == '#') {
    long code;
    if (ParseInt(name.substr(1), &code) && code >= 0 &&
        code < USER_SETTINGS_KEY_NONE) {
      *key = (unsigned)code;
      return true;
    }
  }
  return false;
}

bool ParseButton(const std::string &name, const char *const *names,
                 unsigned highest, unsigned *button) {
  for (unsigned i = 0; i < highest; i++) {
    if (SameText(name, names[i])) {
      *button = i + 1;
      return true;
    }
  }
  long number;
  std::string digits =
      name.size() > 1 && name[0] == '#' ? name.substr(1) : name;
  if (ParseInt(digits, &number) && number >= 1 && number <= (long)highest) {
    *button = (unsigned)number;
    return true;
  }
  return false;
}

} // namespace

std::string FormatBindings(const unsigned initiator[USER_SETTINGS_NUM_WAYS],
                           const unsigned order[USER_SETTINGS_NUM_WAYS]) {
  // the bindings by their order (one with none, which the game never makes,
  // after them)
  std::string text;
  for (unsigned place = 1; place <= USER_SETTINGS_ORDER_HIGHEST + 1; place++) {
    for (int way = 0; way < USER_SETTINGS_NUM_WAYS; way++) {
      unsigned its =
          order[way] >= 1 && order[way] <= USER_SETTINGS_ORDER_HIGHEST
              ? order[way]
              : USER_SETTINGS_ORDER_HIGHEST + 1;
      if (its != place || !IsBound(way, initiator[way]))
        continue;
      if (!text.empty())
        text += ", ";
      text += WayPrefixes[way];
      text += ":";
      text += BindingName(way, initiator[way]);
    }
  }
  return text;
}

bool ParseBindings(const char *text, unsigned initiator[USER_SETTINGS_NUM_WAYS],
                   unsigned order[USER_SETTINGS_NUM_WAYS], std::string *error) {
  unsigned newInitiator[USER_SETTINGS_NUM_WAYS];
  unsigned newOrder[USER_SETTINGS_NUM_WAYS];
  for (int way = 0; way < USER_SETTINGS_NUM_WAYS; way++) {
    newInitiator[way] = Unbound(way);
    newOrder[way] = 0;
  }

  std::string line = text;
  unsigned place = 0;
  size_t start = 0;
  while (start <= line.size()) {
    size_t end = line.find(',', start);
    if (end == std::string::npos)
      end = line.size();
    std::string part = Trim(line.substr(start, end - start));
    start = end + 1;
    if (part.empty()) {
      if (end == line.size())
        break;
      continue;
    }

    // "<way>:<name>"; a name alone is a keyboard key (the first key, else the
    // second)
    int way = -1;
    std::string name = part;
    size_t colon = part.find(':');
    if (colon != std::string::npos && colon > 0 && colon + 1 < part.size()) {
      std::string prefix = Trim(part.substr(0, colon));
      for (int i = 0; i < USER_SETTINGS_NUM_WAYS; i++) {
        if (SameText(prefix, WayPrefixes[i]))
          way = i;
      }
      if (way < 0) {
        *error = "\"" + prefix + "\" isn't Key, Key2, Mouse or Pad";
        return false;
      }
      name = Trim(part.substr(colon + 1));
    } else {
      way = IsBound(WAY_KEYBOARD, newInitiator[WAY_KEYBOARD]) ? WAY_KEYBOARD2
                                                              : WAY_KEYBOARD;
    }

    unsigned value;
    bool known =
        way == WAY_MOUSE
            ? ParseButton(name, MouseNames, USER_SETTINGS_MOUSE_HIGHEST, &value)
        : way == WAY_PAD
            ? ParseButton(name, PadNames, USER_SETTINGS_JOY_HIGHEST, &value)
            : ParseKey(name, &value);
    if (!known) {
      *error = "\"" + name + "\" isn't a " +
               (way == WAY_MOUSE ? "mouse button"
                : way == WAY_PAD ? "pad button"
                                 : "key");
      return false;
    }
    if (IsBound(way, newInitiator[way])) {
      *error = std::string(WayPrefixes[way]) +
               " is there twice (an action has one of each)";
      return false;
    }
    newInitiator[way] = value;
    newOrder[way] = ++place;
  }

  for (int way = 0; way < USER_SETTINGS_NUM_WAYS; way++) {
    initiator[way] = newInitiator[way];
    order[way] = newOrder[way];
  }
  return true;
}

// ---- gta_sa.set ----

namespace {

// a reader of the file's fields in order, as CFileMgr::Read reads them; past
// the end, `whole` is false
struct SetFileReader {
  const unsigned char *data;
  size_t size, at;
  bool whole;

  void Read(void *value, size_t length) {
    if (at + length > size) {
      whole = false;
      memset(value, 0, length);
      at = size;
      return;
    }
    memcpy(value, data + at, length);
    at += length;
  }
  int Int32() {
    int value; // the file's int32s are little-endian, as every platform the
               // game builds for has them
    Read(&value, 4);
    return value;
  }
  unsigned UInt32() {
    unsigned value;
    Read(&value, 4);
    return value;
  }
  float Float() {
    float value;
    Read(&value, 4);
    return value;
  }
  unsigned Byte() {
    unsigned char value;
    Read(&value, 1);
    return value;
  }
  int SignedByte() {
    signed char value;
    Read(&value, 1);
    return value;
  }
};

// Frontend.h's SETTINGS_CHECK1 to 3, and SETTINGS_FILE_VERSION
const unsigned SET_FILE_CHECK1 = 0x54, SET_FILE_CHECK2 = 0x1d,
               SET_FILE_CHECK3 = 0x5f;
const int SET_FILE_VERSION = 6;
// PCSave.cpp's TopLineEmptyFile
const char SET_FILE_EMPTY[] = "THIS FILE IS NOT VALID YET";

bool IsFiniteNumber(float value) { return isfinite(value); }

} // namespace

void ReadSetFile(const unsigned char *data, size_t size, CSetFile *file) {
  memset(file, 0, sizeof(*file));
  file->exists = true;
  if (size >= sizeof(SET_FILE_EMPTY) - 1 &&
      memcmp(data, SET_FILE_EMPTY, sizeof(SET_FILE_EMPTY) - 1) == 0)
    return;

  SetFileReader reader;
  reader.data = data;
  reader.size = size;
  reader.at = 0;
  reader.whole = true;
  int version = reader.Int32();
  if (version < SET_FILE_VERSION || !reader.whole)
    return; // ControlsManager.LoadSettings takes nothing from it (and the menu
            // its defaults)

  // ControlsManager.LoadSettings: every record's action number first, then the
  // bindings
  for (int way = 0; way < USER_SETTINGS_NUM_WAYS; way++) {
    for (int action = 0; action < USER_SETTINGS_NUM_ACTIONS; action++) {
      if (reader.Int32() != action || !reader.whole)
        return;
      file->initiator[action][way] = reader.UInt32();
      file->order[action][way] = reader.UInt32();
    }
  }
  // #4427's fix in LoadSettings: a key, button or order its way of control
  // can't have is left unbound
  for (int way = 0; way < USER_SETTINGS_NUM_WAYS; way++) {
    const unsigned highest = way == WAY_MOUSE ? USER_SETTINGS_MOUSE_HIGHEST
                             : way == WAY_PAD ? USER_SETTINGS_JOY_HIGHEST
                                              : USER_SETTINGS_KEY_NONE;
    for (int action = 0; action < USER_SETTINGS_NUM_ACTIONS; action++) {
      if (file->initiator[action][way] > highest ||
          file->order[action][way] > USER_SETTINGS_ORDER_HIGHEST) {
        file->initiator[action][way] = Unbound(way);
        file->order[action][way] = 0;
      }
    }
  }
  file->controlsValid = true;

  CMenuSettings &menu = file->menu;
  unsigned bytes[16];
  menu.mouseAccel = reader.Float();
  bytes[0] = reader.Byte(); // upAndDownInverted
  bytes[1] = reader.Byte(); // mouseSteering
  bytes[2] = reader.Byte(); // mouseFlying
  menu.sfxVolume = reader.SignedByte();
  menu.musicVolume = reader.SignedByte();
  menu.radioStation = reader.SignedByte();
  menu.autoRetune = reader.Byte() != 0;
  menu.bass = reader.Byte() != 0;
  menu.brightness = reader.Int32();
  bytes[3] = reader.Byte(); // mipMap
  bytes[4] = reader.Byte(); // autoMediaScan
  menu.antiAliasing = reader.Int32();
  menu.fxQuality = reader.Int32();
  unsigned check1 = reader.Byte();
  menu.lod = reader.Float();
  menu.subtitles = reader.Byte() != 0;
  menu.wideScreen = reader.Byte() != 0;
  file->frameLimiter = reader.Byte() != 0;
  file->resolution = reader.Int32();
  menu.controlMethod = reader.SignedByte();
  menu.language = reader.SignedByte();
  menu.hud = reader.Byte() != 0;
  menu.radarMode = reader.Int32();
  menu.playMode = reader.SignedByte();
  bytes[5] = reader.Byte(); // savePhotos
  unsigned check2 = reader.Byte();
  for (int i = 0; i < 6; i++)
    bytes[6 + i] = reader.Byte(); // the joypad's inversions
  menu.legend = reader.Byte() != 0;
  menu.lastUserTrack = reader.UInt32();
  file->subSystem = reader.Int32();
  unsigned check3 = reader.Byte();

  menu.upAndDownInverted = bytes[0] != 0;
  menu.mouseSteering = bytes[1] != 0;
  menu.mouseFlying = bytes[2] != 0;
  menu.mipMap = bytes[3] != 0;
  menu.autoMediaScan = bytes[4] != 0;
  menu.savePhotos = bytes[5] != 0;
  for (int i = 0; i < 6; i++)
    menu.joyInvert[i] = bytes[6 + i] != 0;

  // LoadSettings's checks (the check bytes, and #4427's: values PC can write)
  bool savedBools = true;
  for (int i = 0; i < 12; i++)
    savedBools = savedBools && bytes[i] <= 1;
  file->menuValid =
      reader.whole && check1 == SET_FILE_CHECK1 && check2 == SET_FILE_CHECK2 &&
      check3 == SET_FILE_CHECK3 && menu.radioStation >= 0 &&
      menu.radioStation < USER_SETTINGS_NUM_RADIO_STATIONS &&
      menu.fxQuality >= 0 && menu.fxQuality < USER_SETTINGS_NUM_FX_QUALITIES &&
      IsFiniteNumber(menu.mouseAccel) && IsFiniteNumber(menu.lod) && savedBools;
}

// ---- the import ----

namespace {

struct NamedKey {
  const char *name; // the registry's (settings.ini's) name
  const char *section;
  const char *key;
  bool inverted; // a 0/1 kept as its opposite
  // what the setting takes: a string, a bool (0 or 1) or a number from lowest
  // to highest
  enum {
    TEXT,
    BOOL,
    NUMBER,
#ifdef PLATFORM_3DS
    CLAMPED,
#endif
  } kind;
  long lowest, highest;
  // the value in sa.ini (VerticalSync's, not AllowTearing's) the game takes
  // when there's none, as its reader's default (Frontend_PC.cpp, Pad.cpp...);
  // NULL where there's no default to write (the selection window's choices)
  const char *byDefault;
};

const NamedKey NamedKeys[] = {
    {"Renderer", "Display", "Renderer", false, NamedKey::TEXT, 0, 0, nullptr},
    {"Adapter", "Display", "Display", false, NamedKey::NUMBER, 0, 63,
     nullptr}, // the Windows exes'
    {"Display", "Display", "Display", false, NamedKey::NUMBER, 0, 63,
     nullptr}, // the ports'
    {"VideoMode", "Display", "Resolution", false, NamedKey::TEXT, 0, 0,
     nullptr},
#ifndef PLATFORM_3DS
    {"WindowMode", "Display", "WindowMode", false, NamedKey::TEXT, 0, 0,
     "fullscreen"}, // #5808
#endif
    {"SkipDeviceWindow", "Display", "SkipDeviceWindow", false, NamedKey::BOOL,
     0, 1, "0"},
    {"FrameLimit", "Display", "FrameLimit", false, NamedKey::NUMBER, 0, 1000,
     nullptr},
    {"AllowTearing", "Display", "VerticalSync", true, NamedKey::BOOL, 0, 1,
     "1"},
    {"FramePacing", "Display", "FramePacing", false, NamedKey::BOOL, 0, 1, "0"},
    {"FXAA", "Display", "FXAA", false, NamedKey::BOOL, 0, 1, "0"},
    {"SmoothGradients", "Display", "SmoothGradients", false, NamedKey::BOOL, 0,
     1, "1"},
#ifdef PLATFORM_3DS
    {"DrawDistanceToFog", "Display", "DrawDistanceToFog", false, NamedKey::BOOL,
     0, 1, "0"},
#else
    {"PS2Visuals", "Display", "PS2Visuals", false, NamedKey::BOOL, 0, 1,
     "0"}, // #5791
    {"VectorArt", "Display", "VectorArt", false, NamedKey::BOOL, 0, 1,
     "1"}, // #5977
    {"RenderScale", "Display", "RenderScale", false, NamedKey::TEXT, 0, 0,
     "1.00"}, // #5816
    {"CarSpawnDistance", "Display", "CarSpawnDistance", false, NamedKey::TEXT,
     0, 0, "1.00"}, // #5824
    {"PedSpawnDistance", "Display", "PedSpawnDistance", false, NamedKey::TEXT,
     0, 0, "1.00"}, // #5824
    {"DrawDistanceToFog", "Display", "DrawDistanceToFog", false, NamedKey::BOOL,
     0, 1, "1"}, // #5729
    // #5782: Renderer.cpp's FOG_FADE_IN_MS_DEFAULT, FOG_FADE_PERCENT_DEFAULT
    // and FOG_DRAW_PIXELS_DEFAULT
    {"FogFadeInMs", "Display", "FogFadeInMs", false, NamedKey::NUMBER, 0, 5000,
     "500"},
    {"DrawBeyondFarClip", "Display", "DrawBeyondFarClip", false, NamedKey::BOOL,
     0, 1, "1"}, // #5781
    {"FogFadePercent", "Display", "FogFadePercent", false, NamedKey::NUMBER, 0,
     50, "10"},
    {"FogDrawPixels", "Display", "FogDrawPixels", false, NamedKey::NUMBER, 0,
     16, "3"},
    {"FixAlphaEdges", "Display", "FixAlphaEdges", false, NamedKey::BOOL, 0, 1,
     "1"}, // #5749
    {"GrassDistance", "Display", "GrassDistance", false, NamedKey::TEXT, 0, 0,
     "1.00"}, // #5777: CPlantMgr::GetRangeScale
    {"MenuStyle", "Display", "MenuStyle", false, NamedKey::BOOL, 0, 1,
     "1"}, // #5680
#endif
    {"HudAspect", "Display", "HudAspect", false, NamedKey::BOOL, 0, 1,
     "0"}, // Display's HUD page
    {"HudScale", "Display", "HudScale", false, NamedKey::NUMBER, 50, 150,
     "100"},
    {"SubtitleSize", "Display", "SubtitleSize", false, NamedKey::NUMBER, 50,
     200, "100"},
    {"SubtitleColour", "Display", "SubtitleColour", false, NamedKey::NUMBER, 0,
     5, "0"},
    {"SubtitleBackground", "Display", "SubtitleBackground", false,
     NamedKey::NUMBER, 0, 3, "0"},
    {"SubtitleOpacity", "Display", "SubtitleOpacity", false, NamedKey::NUMBER,
     25, 100, "75"},
    {"MouseSmoothing", "Controls", "MouseSmoothing", false, NamedKey::NUMBER, 0,
     50, "0"},
    {"Vibration", "Controls", "Vibration", false, NamedKey::BOOL, 0, 1, "1"},
#ifdef PLATFORM_3DS
    {"CirclePadSensitivity", "Controls", "CirclePadSensitivity", false,
     NamedKey::CLAMPED, 25, 300, "100"},
    {"CStickSensitivity", "Controls", "CStickSensitivity", false,
     NamedKey::CLAMPED, 25, 300, "100"},
    {"CStickDeadzone", "Controls", "CStickDeadzone", false, NamedKey::CLAMPED,
     5, 40, "15"},
    {"StickCurve", "Controls", "StickCurve", false, NamedKey::CLAMPED, 0, 2,
     "1"},
    {"VehicleCamera", "Controls", "VehicleCamera", false, NamedKey::NUMBER, 0,
     2, "0"},
    {"FootCamera", "Controls", "FootCamera", false, NamedKey::NUMBER, 0, 1,
     "0"},
    {"SwapCStickDpad", "Controls", "SwapCStickDpad", false, NamedKey::BOOL, 0,
     1, "0"},
    {"CirclePadPro", "Controls", "CirclePadPro", false, NamedKey::BOOL, 0, 1,
     "0"},
    {"TouchDebounce", "Controls", "TouchDebounce", false, NamedKey::NUMBER, 0,
     11, "2"},
    {"GyroAim", "Controls", "GyroAim", false, NamedKey::NUMBER, 0, 2, nullptr},
    {"GyroSensitivityPercent", "Controls", "GyroSensitivityPercent", false,
     NamedKey::CLAMPED, 10, 300, "50"},
    {"GyroLockBreak", "Controls", "GyroLockBreak", false, NamedKey::CLAMPED, 0,
     3, "2"},
    {"GyroBias", "Controls", "GyroBias", false, NamedKey::TEXT, 0, 0, nullptr},
    {"ControlMap", "Controls", "ControlMap", false, NamedKey::TEXT, 0, 0,
     nullptr},
    {"SkipIntro", "Game", "SkipIntro", false, NamedKey::BOOL, 0, 1, "0"},
#else
    // #5954: each player's right stick, and the second player's pad
    {"StickSensitivity", "Controls", "StickSensitivity", false,
     NamedKey::NUMBER, 50, 200, "100"},
    {"Player2InvertPadLeftX", "Player2", "InvertPadLeftX", false,
     NamedKey::BOOL, 0, 1, "0"},
    {"Player2InvertPadLeftY", "Player2", "InvertPadLeftY", false,
     NamedKey::BOOL, 0, 1, "0"},
    {"Player2InvertPadRightX", "Player2", "InvertPadRightX", false,
     NamedKey::BOOL, 0, 1, "0"},
    {"Player2InvertPadRightY", "Player2", "InvertPadRightY", false,
     NamedKey::BOOL, 0, 1, "0"},
    {"Player2InvertPadLeftAxis", "Player2", "InvertPadLeftAxis", false,
     NamedKey::BOOL, 0, 1, "0"},
    {"Player2InvertPadRightAxis", "Player2", "InvertPadRightAxis", false,
     NamedKey::BOOL, 0, 1, "0"},
    {"Player2Vibration", "Player2", "Vibration", false, NamedKey::BOOL, 0, 1,
     "1"},
    {"Player2StickSensitivity", "Player2", "StickSensitivity", false,
     NamedKey::NUMBER, 50, 200, "100"},
    {"SkipIntro", "Game", "SkipIntro", false, NamedKey::BOOL, 0, 1,
     "1"}, // on by default since #5683
    {"DiscordPresence", "Game", "DiscordPresence", false, NamedKey::BOOL, 0, 1,
     "1"},
    {"LogFile", "Game", "LogFile", false, NamedKey::BOOL, 0, 1,
     "0"}, // #5733: the ports' log's gta_sa.log
#endif
    {"StreamingBudgetMs", "Game", "StreamingBudgetMs", false, NamedKey::NUMBER,
     0, 50, "3"}, // #5706
#ifdef PLATFORM_3DS
    {"SkyStreaming", "Game", "SkyStreaming", false, NamedKey::BOOL, 0, 1, "0"},
    {"StreamingLookAheadMs", "Game", "StreamingLookAheadMs", false,
     NamedKey::NUMBER, 0, 5000, "0"},
    {"StreamingBigBuildingsInView", "Game", "StreamingBigBuildingsInView",
     false, NamedKey::BOOL, 0, 1, "0"},
#else
    {"SkyStreaming", "Game", "SkyStreaming", false, NamedKey::BOOL, 0, 1,
     "1"}, // #5704
    // #5708: streaming.cpp's STREAMING_MEMORY_* (the most: 64-bit, 32-bit)
    {"StreamingMemoryMB", "Game", "StreamingMemoryMB", false, NamedKey::NUMBER,
     50, sizeof(void *) == 8 ? 1024 : 512, "512"},
    // #5778: streaming.cpp's STREAMING_VEHICLE_MODELS_DEFAULT; 22 is PC's
    // (STREAMING_DEFAULT_VEHICLES_LOADED), 212 every vehicle model
    // (NUM_VEHICLE_MODEL_INFOS)
    {"StreamingVehicleModels", "Game", "StreamingVehicleModels", false,
     NamedKey::NUMBER, 22, 212, "100"},
    {"TrafficVariety", "Game", "TrafficVariety", false, NamedKey::BOOL, 0, 1,
     "0"}, // #5807
    {"KeepTrafficWhenTurning", "Game", "KeepTrafficWhenTurning", false,
     NamedKey::BOOL, 0, 1, "0"}, // #5851
    // #5721: Renderer.cpp's STREAMING_LOOK_AHEAD_MS
    {"StreamingLookAheadMs", "Game", "StreamingLookAheadMs", false,
     NamedKey::NUMBER, 0, 5000, "2000"},
    {"StreamingBigBuildingsInView", "Game", "StreamingBigBuildingsInView",
     false, NamedKey::BOOL, 0, 1, "1"}, // #5721
    {"StreamingKeepCurrentIpls", "Game", "StreamingKeepCurrentIpls", false,
     NamedKey::BOOL, 0, 1, "1"}, // #5710
    {"StreamingPrefetch", "Game", "StreamingPrefetch", false, NamedKey::NUMBER,
     0, 64, "8"}, // #5705 (the ports)
#endif
    // #5712: streaming.cpp's STREAMING_BUFFER_MOST_KB; 0 is PC's size, from the
    // largest file
    {"ShowMissingAssets", "Game", "ShowMissingAssets", false, NamedKey::BOOL, 0,
     1, "1"}, // #5711, #5712
    {"StreamingBufferKB", "Game", "StreamingBufferKB", false, NamedKey::NUMBER,
     0, 65536, "0"},
#ifdef PLATFORM_3DS
    {"Lighting", "Port", "Lighting", false, NamedKey::BOOL, 0, 1, "0"},
    {"Bloom", "Port", "Bloom", false, NamedKey::BOOL, 0, 1, "1"},
    {"Shadows", "Port", "Shadows", false, NamedKey::BOOL, 0, 1, "1"},
    {"RealTimeShadow", "Port", "RealTimeShadow", false, NamedKey::BOOL, 0, 1,
     "1"},
    {"StencilShadows", "Port", "StencilShadows", false, NamedKey::BOOL, 0, 1,
     "0"},
    {"FragLighting", "Port", "FragLighting", false, NamedKey::BOOL, 0, 1, "1"},
    {"MatFxEnv", "Port", "MatFxEnv", false, NamedKey::BOOL, 0, 1, "1"},
    {"HqTextures", "Port", "HqTextures", false, NamedKey::BOOL, 0, 1, "0"},
    {"GpuSkinning", "Port", "GpuSkinning", false, NamedKey::BOOL, 0, 1, "1"},
    {"Stereo3D", "Port", "Stereo3D", false, NamedKey::BOOL, 0, 1, "0"},
    {"Top2DMode", "Port", "Top2DMode", false, NamedKey::NUMBER, 0, 2, "0"},
    {"TopHud", "Port", "TopHud", false, NamedKey::NUMBER, 0, 2, "0"},
    {"BottomScreen", "Port", "BottomScreen", false, NamedKey::NUMBER, 0, 6,
     nullptr},
    {"BottomBrightness", "Port", "BottomBrightness", false, NamedKey::CLAMPED,
     0, 16, "16"},
    {"FpsCounter", "Port", "FpsCounter", false, NamedKey::BOOL, 0, 1, "0"},
    {"BannerPreset", "Port", "BannerPreset", false, NamedKey::NUMBER, 0, 4,
     "0"},
#endif
    {"RendererNote", "Port", "RendererNote", false, NamedKey::TEXT, 0, 0,
     nullptr},
    {"RendererStarting", "Port", "RendererStarting", false, NamedKey::TEXT, 0,
     0, nullptr},
    {"CrashReportShown", "Port", "CrashReportShown", false, NamedKey::TEXT, 0,
     0, nullptr},
#ifndef PLATFORM_3DS
    {"WindowRect", "Port", "WindowRect", false, NamedKey::TEXT, 0, 0,
     nullptr}, // #5808: the window's place
#endif
};

const NamedKey *FindNamed(const char *name) {
  for (size_t i = 0; i < sizeof(NamedKeys) / sizeof(NamedKeys[0]); i++) {
    if (strcmp(NamedKeys[i].name, name) == 0)
      return &NamedKeys[i];
  }
  return nullptr;
}

// a 0/1 value's opposite, as the registry's AllowTearing is VerticalSync's: "1"
// for "0", "0" for anything else (both ways, a value that isn't 1 is the
// default: AllowTearing's "anything else is vertical sync on")
std::string Inverted(const std::string &value) {
  return value == "1" ? "0" : value == "0" ? "1" : value;
}

} // namespace

void UserSettingsNamedKey(const char *name, const char **section,
                          const char **key, bool *inverted) {
  const NamedKey *named = FindNamed(name);
  *section = named ? named->section : "Port";
  *key = named ? named->key : name;
  *inverted = named ? named->inverted : false;
}

void UserSettingsImport(const std::vector<CLegacySetting> &legacy,
                        const CSetFile &setFile, CIniDocument *document) {
  document->AddSkeleton();

  std::string legacyFrameLimit;
  for (size_t i = 0; i < legacy.size(); i++) {
    const char *section, *key;
    bool inverted;
    UserSettingsNamedKey(legacy[i].name.c_str(), &section, &key, &inverted);
    if (legacy[i].name == "FrameLimit")
      legacyFrameLimit = legacy[i].value;
    // AllowTearing: "1" allows tearing (VerticalSync 0); anything else was
    // vertical sync on
    document->Set(section, key,
                  inverted ? std::string(legacy[i].value == "1" ? "0" : "1")
                           : legacy[i].value);
  }

  if (setFile.controlsValid) {
    for (int action = 0; action < USER_SETTINGS_NUM_ACTIONS; action++)
      document->Set(
          "Bindings", UserSettingsActionNames[action],
          FormatBindings(setFile.initiator[action], setFile.order[action]));
  }

  if (setFile.menuValid) {
    MenuSettingsWrite(setFile.menu, *document);
    // the frame limit as GetFrameLimit gave it: gta_sa.set's Frame Limiter on
    // is 30, off the registry's limit
    long limit = 0;
    if (setFile.frameLimiter)
      limit = 30;
    else if (ParseInt(legacyFrameLimit, &limit) &&
             (!IsUserSettingsFrameLimit((int)limit) || limit == 30))
      limit = 0;
    document->Set("Display", "FrameLimit", IntText(limit));
    // the menu's resolution, a number in the mode list: its size is known once
    // the list is (the first start's psSelectDevice), unless settings.ini kept
    // it (the ports' VideoMode)
    if (setFile.resolution > 0 && !document->Has("Display", "Resolution"))
      document->Set("Port", "ImportedVideoMode", IntText(setFile.resolution));
  } else {
    // PC's defaults (the Frame Limiter on), as the game has them with no
    // gta_sa.set or a damaged one, whatever limit the registry kept
    document->Remove("Display", "FrameLimit");
    // a damaged one's: LoadSettings's defaults take the radio station Playback
    // FM, where a first start's is random
    if (setFile.exists)
      document->Set("Audio", "RadioStation", "1");
  }
}

// ---- sa.ini itself ----

namespace {

bool loaded;
bool loadedExisting;
bool changed;
bool saidUnwritable;
#ifdef PLATFORM_3DS
// sa.ini holds text the game could not read, so no write may replace it
bool unreadThere;
bool saveFailed;
const int READ_ATTEMPTS = 4;
const unsigned READ_RETRY_US = 25000;
const int MAX_SET_ASIDE = 9;
// the document as the card has it, empty while that is not known
std::string &SavedText() {
  static std::string text;
  return text;
}
#endif
// as functions' statics, so that a use from another unit's static
// initialisation finds them made
std::string &FolderForTests() {
  static std::string folder;
  return folder;
}

CIniDocument &TheDocument() {
  static CIniDocument document;
  return document;
}

std::string FolderPath(const char *name) {
  std::string folder = FolderForTests().empty()
                           ? std::string(InitUserDirectories())
                           : FolderForTests();
#ifdef _WIN32
  return folder + "\\" + name;
#else
  return folder + "/" + name;
#endif
}

bool ReadWholeFile(const std::string &path, std::string *text, bool *missing) {
  *missing = false;
  FILE *file = fopen(path.c_str(), "rb");
  if (!file) {
    *missing = errno == ENOENT;
    return false;
  }
  char buffer[4096];
  size_t length;
  text->clear();
#ifdef PLATFORM_3DS
  // the size tells a read that stopped early from the file's end
  long size = fseek(file, 0, SEEK_END) == 0 ? ftell(file) : -1;
  bool whole = size >= 0 && fseek(file, 0, SEEK_SET) == 0;
#endif
  // a short read is the end (or an error): stop there
  do {
    length = fread(buffer, 1, sizeof(buffer), file);
    text->append(buffer, length);
  } while (length == sizeof(buffer));
#ifdef PLATFORM_3DS
  whole = whole && !ferror(file) && text->size() == (size_t)size;
#endif
  fclose(file);
#ifdef PLATFORM_3DS
  if (!whole) {
    errno = EIO;
    return false;
  }
#endif
  return true;
}

#ifdef PLATFORM_3DS
// A card error can pass, so a failed read is tried again a few times.
bool ReadSettingsFile(const std::string &path, std::string *text,
                      bool *missing) {
  for (int attempt = 1; !ReadWholeFile(path, text, missing); attempt++) {
    // The settings are still there when start-up could not put their backup
    // back.
    if (*missing && PortPersistOnlyBackup(path.c_str())) {
      *missing = false;
      errno = EIO;
    }
    if (*missing || attempt == READ_ATTEMPTS)
      return false;
    usleep(READ_RETRY_US);
  }
  return true;
}

// Keep the unread sa.ini beside the new one, under a name not taken yet:
// - sa.ini.bad first, then sa.ini.bad2 to sa.ini.bad9
bool SetUnreadAside(const std::string &path) {
  for (int i = 1; i <= MAX_SET_ASIDE; i++) {
    std::string aside = path + ".bad";
    if (i > 1)
      aside += (char)('0' + i);
    if (access(aside.c_str(), F_OK) == 0)
      continue;
    if (!MoveFileExA(path.c_str(), aside.c_str(), 0))
      return false;
    fprintf(stderr, "sa.ini: the unread file is kept as %s\n", aside.c_str());
    unreadThere = false;
    return true;
  }
  return false;
}

// Take over the gyroscope sensitivity of older versions, whose key held a level
// or a percentage.
void ConvertGyroSensitivity() {
  std::string older;
  long stored;
  if (TheDocument().Has("Controls", "GyroSensitivityPercent") ||
      !TheDocument().Get("Controls", "GyroSensitivity", &older) ||
      !ParseInt(older, &stored))
    return;
  TheDocument().Set("Controls", "GyroSensitivityPercent",
                    IntText(PortGyroSensitivityFromOlder(stored)));
  changed = true;
}

// Migrate retired 2x AA (1) to 800x240 wide (2) so existing configs keep sharp
// 2D output.
void MigrateLegacyTop2DMode() {
  std::string stored;
  long mode;
  if (!TheDocument().Get("Port", "Top2DMode", &stored) ||
      !ParseInt(stored, &mode) || mode != 1)
    return;
  TheDocument().Set("Port", "Top2DMode", "2");
  changed = true;
}
#endif

void LoadDocument() {
  std::string path = UserSettingsPath();
  std::string text;
  bool missing;
#ifdef PLATFORM_3DS
  if (ReadSettingsFile(path, &text, &missing)) {
#else
  if (ReadWholeFile(path, &text, &missing)) {
#endif
    if (text.find('\0') != std::string::npos) {
      // not a text file (a disk's damage, another program's file): kept aside
      // as sa.ini.bad, and the defaults
#ifdef PLATFORM_3DS
      unreadThere = true;
      bool kept = SetUnreadAside(path);
#else
      std::string aside = path + ".bad";
      remove(aside.c_str());
      bool kept = rename(path.c_str(), aside.c_str()) == 0;
#endif
      PortLogWarn("sa.ini: the user folder's sa.ini isn't a text file; %s, and "
                  "the defaults are used\n",
                  kept ? "it's kept as sa.ini.bad" : "it's left as it is");
      TheDocument().AddSkeleton();
      changed = true;
      return;
    }
    TheDocument().Parse(text);
    loadedExisting = true;
#ifdef PLATFORM_3DS
    SavedText() = TheDocument().Write();
    ConvertGyroSensitivity();
    MigrateLegacyTop2DMode();
#endif
    const std::vector<int> &unread = TheDocument().UnreadLines();
    for (size_t i = 0; i < unread.size(); i++)
      PortLogWarn("sa.ini: line %d isn't a setting (key=value), a section or a "
                  "comment; it's kept as it is\n",
                  unread[i]);
    return;
  }
  if (!missing) {
    // there, but not readable: the defaults, and nothing imported over it
    PortLogWarn("sa.ini: the user folder's sa.ini can't be read (%s); the "
                "defaults are used\n",
                strerror(errno));
#ifdef PLATFORM_3DS
    unreadThere = true;
#endif
    TheDocument().AddSkeleton();
    return;
  }

  // the first start with sa.ini: what gta_sa.set and the registry
  // (settings.ini) kept
  std::vector<CLegacySetting> legacy;
  LegacySettingsRead(&legacy);
  CSetFile setFile;
  std::string setText;
  memset(&setFile, 0, sizeof(setFile));
  if (ReadWholeFile(FolderPath("gta_sa.set"), &setText, &missing))
    ReadSetFile((const unsigned char *)setText.data(), setText.size(),
                &setFile);
  UserSettingsImport(legacy, setFile, &TheDocument());
#ifdef PLATFORM_3DS
  MigrateLegacyTop2DMode();
#endif
  loadedExisting =
      !legacy.empty() || setFile.menuValid || setFile.controlsValid;
  changed = true;
  PortLogInfo(
      "sa.ini: none in the user folder; made from %s and %u values of the %s\n",
      !setFile.exists     ? "no gta_sa.set"
      : setFile.menuValid ? "gta_sa.set"
      : setFile.controlsValid
          ? "gta_sa.set's controls (its settings were damaged)"
          : "no readable gta_sa.set",
      (unsigned)legacy.size(),
#ifdef _WIN32
      "registry"
#else
      "old settings.ini"
#endif
  );
}

// sa.ini read, then the ports' log file (#5733): [Game] LogFile=1 writes
// gta_sa.log next to it, from the start's first lines (kept in memory until
// now, 64 KB at most); 0, the default, drops those and writes none
void Load() {
  if (loaded)
    return;
  loaded = true;
  LoadDocument();
#ifndef PLATFORM_3DS
  std::string logFile;
  bool logged =
      TheDocument().Get("Game", "LogFile", &logFile) && logFile == "1";
  PortLogSetFile(logged ? FolderPath("gta_sa.log").c_str() : nullptr);
#endif
}

} // namespace

std::string UserSettingsPath() { return FolderPath("sa.ini"); }

void UserSettingsSetFolder(const char *folder) {
  FolderForTests() = folder ? folder : "";
  loaded = false;
  loadedExisting = false;
  changed = false;
  TheDocument() = CIniDocument();
#ifdef PLATFORM_3DS
  SavedText().clear();
  unreadThere = false;
  saveFailed = false;
#endif
}

CIniDocument &UserSettings() {
  Load();
  return TheDocument();
}

bool UserSettingsLoadedExisting() {
  Load();
  return loadedExisting;
}

bool UserSettingsGet(const char *section, const char *key, std::string *value) {
  return UserSettings().Get(section, key, value);
}

void UserSettingsSet(const char *section, const char *key,
                     const std::string &value) {
  std::string now;
  if (UserSettings().Get(section, key, &now) && now == value)
    return;
  TheDocument().Set(section, key, value);
  changed = true;
}

void UserSettingsRemove(const char *section, const char *key) {
  if (!UserSettings().Has(section, key))
    return;
  TheDocument().Remove(section, key);
  changed = true;
}

void UserSettingsMarkChanged() {
  Load();
  changed = true;
}

bool UserSettingsSave() {
  Load();
  if (!changed)
    return true;

  // to sa.ini.new, then over sa.ini: a crash or a full disk while writing
  // leaves the old file whole
  std::string path = UserSettingsPath();
#ifdef PLATFORM_3DS
  std::string temporary = path + ".tmp";
#else
  std::string temporary = path + ".new";
#endif
  std::string text = TheDocument().Write();
#ifdef PLATFORM_3DS
  // SaveSettings marks a change even when every value is the same, so the text
  // decides
  if (text == SavedText()) {
    changed = false;
    saveFailed = false;
    return true;
  }
#endif
  FILE *file = fopen(temporary.c_str(), "wb");
  bool written = file &&
                 fwrite(text.data(), 1, text.size(), file) == text.size() &&
                 fflush(file) == 0;
  if (file) {
#ifdef _WIN32
    written = written && _commit(_fileno(file)) == 0;
#elif !defined(PLATFORM_3DS)
    written = written && fsync(fileno(file)) == 0;
#endif
    written = fclose(file) == 0 && written;
  }
#ifdef PLATFORM_3DS
  written = written && (!unreadThere || SetUnreadAside(path));
#endif
#if defined(_WIN32) || defined(PLATFORM_3DS)
  written = written &&
            MoveFileExA(temporary.c_str(), path.c_str(),
                        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
#else
  written = written && rename(temporary.c_str(), path.c_str()) == 0;
#endif
  if (!written) {
    if (file)
      remove(temporary.c_str());
    if (!saidUnwritable)
      PortLogWarn("sa.ini: the user folder's sa.ini can't be written; the "
                  "settings aren't kept\n");
    saidUnwritable = true;
#ifdef PLATFORM_3DS
    saveFailed = true;
#endif
    return false;
  }
#ifdef PLATFORM_3DS
  SavedText().swap(text);
  saveFailed = false;
#endif
  changed = false;
  return true;
}

#ifdef PLATFORM_3DS
bool UserSettingsSaveFailed() { return saveFailed; }
#endif

bool UserSettingsHasMenuAndControls() {
  CIniDocument &settings = UserSettings();
  for (int i = 0; i < NUM_USER_SETTINGS_KEYS; i++) {
    const char *section = UserSettingsKeys[i].section;
    if ((strcmp(section, "Audio") == 0 || strcmp(section, "Bindings") == 0) &&
        !settings.Has(section, UserSettingsKeys[i].key))
      return false;
  }
  return true;
}

bool UserSettingsGetNamed(const char *name, char *value, unsigned size) {
  const char *section, *key;
  bool inverted;
  UserSettingsNamedKey(name, &section, &key, &inverted);
  std::string text;
  if (size == 0 || !UserSettingsGet(section, key, &text))
    return false;

  // a value the setting doesn't take is said (once a start) and taken as
  // missing: the caller's default
  const NamedKey *named = FindNamed(name);
  if (named && named->kind != NamedKey::TEXT) {
    long number;
#ifdef PLATFORM_3DS
    if (named->kind == NamedKey::CLAMPED) {
      if (!ParseInt(text, &number)) {
        static std::vector<std::string> saidClamped;
        bool before = false;
        for (size_t i = 0; i < saidClamped.size(); i++)
          before = before || saidClamped[i] == name;
        if (!before) {
          char what[64];
          sprintf(what, "a number from %ld to %ld", named->lowest,
                  named->highest);
          SayUnread(section, key, text, what);
          saidClamped.push_back(name);
        }
        return false;
      }
      if (number < named->lowest)
        number = named->lowest;
      else if (number > named->highest)
        number = named->highest;
      text = IntText(number);
    } else
#endif
        if (!ParseInt(text, &number) || number < named->lowest ||
            number > named->highest) {
      static std::vector<std::string> said;
      bool before = false;
      for (size_t i = 0; i < said.size(); i++)
        before = before || said[i] == name;
      if (!before) {
        char what[64];
        if (named->kind == NamedKey::BOOL)
          sprintf(what, "0 or 1");
        else
          sprintf(what, "a number from %ld to %ld", named->lowest,
                  named->highest);
        SayUnread(section, key, text, what);
        said.push_back(name);
      }
      return false;
    }
  }
  if (inverted)
    text = Inverted(text);
  strncpy(value, text.c_str(), size - 1);
  value[size - 1] = '\0';
  return true;
}

void UserSettingsFillDefaults() {
  for (size_t i = 0; i < sizeof(NamedKeys) / sizeof(NamedKeys[0]); i++) {
    if (NamedKeys[i].byDefault &&
        !UserSettings().Has(NamedKeys[i].section, NamedKeys[i].key))
      UserSettingsSet(NamedKeys[i].section, NamedKeys[i].key,
                      NamedKeys[i].byDefault);
  }
}

void UserSettingsSetNamed(const char *name, const char *value) {
  const char *section, *key;
  bool inverted;
  UserSettingsNamedKey(name, &section, &key, &inverted);
  // AllowTearing's "1" is VerticalSync 0, anything else 1
  UserSettingsSet(section, key,
                  inverted ? std::string(strcmp(value, "1") == 0 ? "0" : "1")
                           : std::string(value));
#ifdef PLATFORM_3DS
  if (UserSettingsHeld())
    return;
#endif
  UserSettingsSave();
}
