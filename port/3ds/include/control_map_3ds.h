#ifndef GTASA_3DS_CONTROL_MAP_H
#define GTASA_3DS_CONTROL_MAP_H

#include <stddef.h>

struct Port3dsMappedState;

// Game functions of the buttons; most act differently on foot and in a vehicle.
enum Port3dsFunctionId
{
    PORT3DS_FUNCTION_FIRE,
    // Sprint, or accelerate.
    PORT3DS_FUNCTION_SPRINT,
    // Jump, or brake.
    PORT3DS_FUNCTION_JUMP,
    PORT3DS_FUNCTION_ENTER_EXIT,
    // Previous weapon, or look left.
    PORT3DS_FUNCTION_LEFT,
    // Next weapon, or look right.
    PORT3DS_FUNCTION_RIGHT,
    PORT3DS_FUNCTION_ALT_FIRE,
    // Aim, or handbrake.
    PORT3DS_FUNCTION_AIM,
    PORT3DS_FUNCTION_CAMERA,
    // Crouch, or horn.
    PORT3DS_FUNCTION_CROUCH,
    // Look behind, or sub-mission.
    PORT3DS_FUNCTION_LOOK_BEHIND,
    // Group forward, or next radio station.
    PORT3DS_FUNCTION_UP,
    PORT3DS_FUNCTION_YES,
    // Group back, or previous radio station.
    PORT3DS_FUNCTION_DOWN,
    PORT3DS_FUNCTION_NO,
    PORT3DS_FUNCTION_WALK,
    PORT3DS_FUNCTION_SKIP_TRACK,
    // The rest run two of the functions above at once:
    // - a combination holds back its buttons, so it could not do both by itself
    PORT3DS_FUNCTION_LOOK_BACK,
    PORT3DS_FUNCTION_SHOOT_LEFT,
    PORT3DS_FUNCTION_SHOOT_RIGHT,
    PORT3DS_FUNCTIONS,
};

enum Port3dsButtonSetId
{
    PORT3DS_SET_ON_FOOT,
    PORT3DS_SET_IN_VEHICLE,
    PORT3DS_SETS,
    // Bits of both sets, for values that keep one bit for each.
    PORT3DS_ALL_SETS = (1 << PORT3DS_SETS) - 1,
};

enum Port3dsGameAxis
{
    PORT3DS_AXIS_MOVE_X,
    PORT3DS_AXIS_MOVE_Y,
    PORT3DS_AXIS_CAMERA_X,
    PORT3DS_AXIS_CAMERA_Y,
    PORT3DS_AXES,
};

// Whole stick axes; each value also names the game axis it drives by default.
enum Port3dsAxisSource
{
    PORT3DS_SOURCE_CIRCLE_X,
    PORT3DS_SOURCE_CIRCLE_Y,
    PORT3DS_SOURCE_CSTICK_X,
    PORT3DS_SOURCE_CSTICK_Y,
};

enum Port3dsStickPreset
{
    PORT3DS_STICKS_DEFAULT,
    PORT3DS_STICKS_SWAPPED,
    PORT3DS_STICKS_CUSTOM,
};

// Native button bits cover 16 positions, Start and unused ones included.
const int PORT3DS_BUTTON_BITS = 16;
// Encoded text is "2:", two characters per input of each set, source digits, and inversion digits.
const int PORT3DS_CONTROL_MAP_TEXT =
    2 + PORT3DS_SETS * (2 * PORT3DS_FUNCTIONS + 1) + PORT3DS_AXES + 1 + PORT3DS_AXES + 1;
// Longest input name with its NUL byte, "D-Pad Right+D-Pad Down".
const int PORT3DS_INPUT_NAME = 23;
// Select+D-Pad Left and Right turn the diagnostic pages, which only development builds have.
#ifdef GTASA_3DS_DIAGNOSTICS_SCREEN
const bool PORT3DS_SCREEN_COMBINATIONS = true;
#else
const bool PORT3DS_SCREEN_COMBINATIONS = false;
#endif

// Input of every function as Port3dsButton bits: one button, or two for a combination.
// Zero is no input, the default of the functions that run two others.
struct Port3dsButtonSet
{
    unsigned short inputs[PORT3DS_FUNCTIONS];
};

struct Port3dsControlMap
{
    Port3dsButtonSet sets[PORT3DS_SETS];
    unsigned char axes[PORT3DS_AXES];
    // Sets in which an axis is inverted, one bit each.
    // A movement axis has the bits of all sets or none.
    unsigned char inverted[PORT3DS_AXES];
};

inline bool Port3dsAxisInverted(const Port3dsControlMap &map, int set, int axis)
{
    return (map.inverted[axis] & (1 << set)) != 0;
}

const Port3dsControlMap &Port3dsDefaultControlMap();
bool Port3dsControlMapValid(const Port3dsControlMap &map);

// Whether a function does something on foot or in a vehicle.
bool Port3dsFunctionListed(int set, int function);
const char *Port3dsFunctionLabel(int set, int function);
const char *Port3dsFunctionText(int set, int function);
// Bits of the functions that a function runs, which is itself for most.
unsigned Port3dsFunctionParts(int function);

// One or two buttons without Start that no fixed combination uses.
bool Port3dsInputAssignable(unsigned input);
// The combinations of the diagnostic pages, in builds that have those:
// - a stored map may assign one to a function, which then does nothing in such a build
bool Port3dsInputReserved(unsigned input);
bool Port3dsInputCombination(unsigned input);
const char *Port3dsInputName(unsigned input, char *text, size_t size);
// Listed function that an input drives in a set, or -1 when the input is free.
int Port3dsInputHolder(const Port3dsControlMap &map, int set, unsigned input);
// Buttons that no listed function of a set uses alone.
unsigned Port3dsUnusedButtons(const Port3dsControlMap &map, int set);

struct Port3dsAssignResult
{
    // Function that lost the input and took the released one, or -1:
    // - without a released input it returns to a free default, or has none
    int exchanged;
    // Input that no function uses any more, or zero.
    unsigned freed;
};

// Assign an input to a listed function; a free input is taken, a used one exchanged.
// Returns false when nothing changed.
bool Port3dsAssignInput(Port3dsControlMap *map, int set, int function, unsigned input, Port3dsAssignResult *result);
// Assign the default input of a function in the same way, or take its input where the default is none.
bool Port3dsRestoreInput(Port3dsControlMap *map, int set, int function, Port3dsAssignResult *result);
// Assign a whole stick axis; the axis that held it takes the released source.
int Port3dsAssignAxis(Port3dsControlMap *map, int axis, int source);

// Steps an axis through the sources relative to the map it started from.
// A full turn therefore restores every other axis to its first source.
struct Port3dsAxisCycle
{
    bool started;
    int axis;
    unsigned char base[PORT3DS_AXES];
    unsigned char last[PORT3DS_AXES];
};

void Port3dsCycleAxis(Port3dsAxisCycle *cycle, Port3dsControlMap *map, int axis, int step);

void Port3dsResetButtons(Port3dsControlMap *map);
void Port3dsResetSticks(Port3dsControlMap *map);
// Apply a whole-stick preset while keeping each game axis inversion.
void Port3dsSetStickPreset(Port3dsControlMap *map, int preset);
int Port3dsGetStickPreset(const Port3dsControlMap &map);
// Import separate per-stick inversion flags ordered left X, left Y, right X, right Y, left swap, right swap.
void Port3dsImportStickInversions(Port3dsControlMap *map, const bool flags[6]);

bool Port3dsEncodeControlMap(const Port3dsControlMap &map, char *text, size_t size);
// Leaves the map at defaults and returns false on any malformed text.
// Text of version 1 held one set of buttons, which both sets take over.
// Text of version 2 ends before the functions that run two others.
bool Port3dsDecodeControlMap(const char *text, Port3dsControlMap *map);

// Function of a virtual joypad button from 1 to 16, or -1 for Start and unknown ones.
int Port3dsJoyButtonFunction(int joyButton);
const char *Port3dsAxisSourceName(int source);
// Name the physical stick direction that moves a game axis right or down.
const char *Port3dsAxisDirectionName(const Port3dsControlMap &map, int set, int axis, bool positive);
// Step an axis through its inversions:
// - a movement axis is inverted always or never
// - a camera axis is inverted never, on foot, in vehicles or always
void Port3dsCycleInversion(Port3dsControlMap *map, int axis, int step);
const char *Port3dsInversionName(const Port3dsControlMap &map, int axis);

// Follows every held button from its press to its release:
// - a combination acts from the press that completes it, and holds back both its buttons
// - Select begins combinations, so it is pressed first and acts alone as a tap on release
struct Port3dsHeldButtons
{
    unsigned buttons;
    // Input that each button was pressed for, zero while it is held back.
    unsigned short pressedFor[PORT3DS_BUTTON_BITS];
    // Select began a combination, so its release is no tap.
    bool selectUsed;
};

// Lets the view turn before a side shot fires, as two buttons held by hand do:
// - the game takes a side look only from its second frame on
// - fire that ran without a look spends a nitrous boost, and a motorcycle's rider shoots ahead
struct Port3dsSideShot
{
    // Side looks of the last frame, and the frames since they changed.
    unsigned looks;
    int frames;
    // Fire ran through its own input in the last frame, so a side shot continues it.
    bool ownFire;
};

// Keeps each press on the side of the menu and in the set it began in.
// The masks hold one button of each input, its lowest one besides Select.
struct Port3dsRemapState
{
    Port3dsHeldButtons held;
    bool started;
    bool inMenu;
    // Assignment last used in play, because menus always use the default layout.
    Port3dsButtonSet set;
    int setId;
    unsigned short active[PORT3DS_BUTTON_BITS];
    // Down since before the menu opened: nothing in the menu, working again in play.
    unsigned carried;
    // Pressed in the menu on a button that menus use: held back in play.
    unsigned menuPressed;
    // Does nothing on either side until the button is released.
    unsigned suppressed;
    // Functions of carried inputs that work again on this first frame of play, otherwise zero.
    unsigned resumed;
    Port3dsSideShot sideShot;
};

// Turn the native buttons into the functions of a set.
// - an input of a function that the set does not list is held back and runs nothing
// - with dpadTaken a rhythm challenge reads the D-Pad, which then runs nothing alone
// - returns the D-Pad buttons that the challenge gets
unsigned Port3dsRemapButtons(const Port3dsControlMap &map, int setId, unsigned buttons, bool inMenu, bool dpadTaken,
                             Port3dsRemapState *remap, Port3dsMappedState *state);

// Bit mask of the functions that a state runs.
unsigned Port3dsRunningFunctions(const Port3dsMappedState &state);
// Replace the functions that a state runs.
void Port3dsRunFunctions(unsigned functions, Port3dsMappedState *state);

enum Port3dsCaptureResult
{
    PORT3DS_CAPTURE_IDLE,
    PORT3DS_CAPTURE_WAITING,
    PORT3DS_CAPTURE_CANCELLED,
    PORT3DS_CAPTURE_TOO_MANY,
    PORT3DS_CAPTURE_RESERVED,
    PORT3DS_CAPTURE_INPUT,
};

// Waits for all buttons to be released, then gathers a press until everything is released again.
struct Port3dsCaptureState
{
    bool active;
    bool released;
    unsigned gathered;
    Port3dsCaptureResult result;
};

void Port3dsCaptureBegin(Port3dsCaptureState *capture);
void Port3dsCaptureCancel(Port3dsCaptureState *capture);
void Port3dsCaptureFeed(Port3dsCaptureState *capture, unsigned buttons);
// Returns each result once; a refused press leaves the capture waiting for another one.
Port3dsCaptureResult Port3dsCaptureTake(Port3dsCaptureState *capture, unsigned *input);

// Finds a press and release of Select without any other button.
struct Port3dsSelectTap
{
    unsigned buttons;
    bool armed;
};

bool Port3dsSelectTapped(Port3dsSelectTap *tap, unsigned buttons);

// The stored gameplay map and its button capture, owned by the frontend.
const Port3dsControlMap &PortControlMap();
void PortSetControlMap(const Port3dsControlMap &map);
void PortControlCaptureFeed(unsigned buttons);
// Button set in force for what the player does now.
int PortControlSet();

#endif
