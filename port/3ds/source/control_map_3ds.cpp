#include "control_map_3ds.h"
#include "loc_3ds.h"

#include <stdio.h>
#include <string.h>

#include "input_3ds.h"

namespace {

const char VERSION_PREFIX[] = "3:";
// Functions with a virtual pad button or an action, all that versions 1 and 2 knew.
const int PAD_FUNCTIONS = PORT3DS_FUNCTION_LOOK_BACK;
const char PAD_VERSION_PREFIX[] = "2:";
const int PAD_CONTROL_MAP_TEXT = 2 + PORT3DS_SETS * (2 * PAD_FUNCTIONS + 1) + PORT3DS_AXES + 1 + PORT3DS_AXES;
// Version 1 held one letter per function, which named one of these inputs.
const char OLD_VERSION_PREFIX[] = "1:";
const int OLD_CONTROL_MAP_TEXT = 2 + PAD_FUNCTIONS + 1 + PORT3DS_AXES + 1 + PORT3DS_AXES;
const char NO_BUTTON = '-';
const unsigned char BUTTON_DOWN = 0x80;
// Virtual joypad button 12 is Start, which always pauses.
const int START_SLOT = 11;

const unsigned SELECT = PORT3DS_BUTTON_SELECT;
const unsigned DPAD = PORT3DS_BUTTON_DPAD_UP | PORT3DS_BUTTON_DPAD_RIGHT | PORT3DS_BUTTON_DPAD_DOWN |
                      PORT3DS_BUTTON_DPAD_LEFT;
const unsigned SCREEN_PAGE_INPUT = SELECT | PORT3DS_BUTTON_DPAD_RIGHT;
const unsigned SCREEN_LOG_INPUT = SELECT | PORT3DS_BUTTON_DPAD_LEFT;
// Functions that look to a side, and the frames of a new look before a side shot fires.
const unsigned SIDE_LOOKS = 1u << PORT3DS_FUNCTION_LEFT | 1u << PORT3DS_FUNCTION_RIGHT;
const unsigned FIRE = 1u << PORT3DS_FUNCTION_FIRE;
const int SIDE_SHOT_DELAY = 2;
// Buttons that some menu page reads; L, R and Select do nothing there.
const unsigned MENU_BUTTONS = PORT3DS_BUTTON_A | PORT3DS_BUTTON_B | PORT3DS_BUTTON_X | PORT3DS_BUTTON_Y |
                              PORT3DS_BUTTON_ZL | PORT3DS_BUTTON_ZR | DPAD;

#define DEFAULT_BUTTONS                                                                                                \
    {                                                                                                                  \
        {                                                                                                              \
            PORT3DS_BUTTON_B, PORT3DS_BUTTON_A, PORT3DS_BUTTON_X, PORT3DS_BUTTON_Y, PORT3DS_BUTTON_ZL,                 \
                PORT3DS_BUTTON_ZR, PORT3DS_BUTTON_L, PORT3DS_BUTTON_R, SELECT, SELECT | PORT3DS_BUTTON_L,              \
                SELECT | PORT3DS_BUTTON_R, PORT3DS_BUTTON_DPAD_UP, PORT3DS_BUTTON_DPAD_RIGHT,                          \
                PORT3DS_BUTTON_DPAD_DOWN, PORT3DS_BUTTON_DPAD_LEFT, SELECT | PORT3DS_BUTTON_DPAD_UP,                   \
                SELECT | PORT3DS_BUTTON_DPAD_DOWN, 0, 0, 0                                                             \
        }                                                                                                              \
    }

const Port3dsControlMap defaultMap = {
    {DEFAULT_BUTTONS, DEFAULT_BUTTONS},
    {PORT3DS_SOURCE_CIRCLE_X, PORT3DS_SOURCE_CIRCLE_Y, PORT3DS_SOURCE_CSTICK_X, PORT3DS_SOURCE_CSTICK_Y},
    {0, 0, 0, 0},
};

const unsigned char swappedSticks[PORT3DS_AXES] = {
    PORT3DS_SOURCE_CSTICK_X,
    PORT3DS_SOURCE_CSTICK_Y,
    PORT3DS_SOURCE_CIRCLE_X,
    PORT3DS_SOURCE_CIRCLE_Y,
};

struct ButtonName
{
    unsigned button;
    const char *name;
};

// Combinations are named in this order, so Select always comes first.
const ButtonName buttonNames[] = {
    {SELECT, "Select"},
    {PORT3DS_BUTTON_L, "L"},
    {PORT3DS_BUTTON_R, "R"},
    {PORT3DS_BUTTON_ZL, "ZL"},
    {PORT3DS_BUTTON_ZR, "ZR"},
    {PORT3DS_BUTTON_A, "A"},
    {PORT3DS_BUTTON_B, "B"},
    {PORT3DS_BUTTON_X, "X"},
    {PORT3DS_BUTTON_Y, "Y"},
    {PORT3DS_BUTTON_DPAD_UP, "D-Pad Up"},
    {PORT3DS_BUTTON_DPAD_RIGHT, "D-Pad Right"},
    {PORT3DS_BUTTON_DPAD_DOWN, "D-Pad Down"},
    {PORT3DS_BUTTON_DPAD_LEFT, "D-Pad Left"},
};
const int BUTTON_NAMES = sizeof(buttonNames) / sizeof(buttonNames[0]);

struct FunctionInfo
{
    // Both are NULL in a set where the function does nothing.
    const char *label;
    const char *text;
};

const FunctionInfo functions[PORT3DS_FUNCTIONS][PORT3DS_SETS] = {
    {{"ctrl.fn.fire.label", "ctrl.fn.fire.foot_text"}, {"ctrl.fn.fire.label", "ctrl.fn.fire.veh_text"}},
    {{"ctrl.fn.sprint.label", "ctrl.fn.sprint.text"}, {"ctrl.fn.accel.label", "ctrl.fn.accel.text"}},
    {{"ctrl.fn.jump.label", "ctrl.fn.jump.text"}, {"ctrl.fn.brake.label", "ctrl.fn.brake.text"}},
    {{"ctrl.fn.enter_veh.label", "ctrl.fn.enter_veh.text"}, {"ctrl.fn.exit_veh.label", "ctrl.fn.exit_veh.text"}},
    {{"ctrl.fn.prev_wpn.label", "ctrl.fn.prev_wpn.text"}, {"ctrl.fn.look_left.label", "ctrl.fn.look_left.text"}},
    {{"ctrl.fn.next_wpn.label", "ctrl.fn.next_wpn.text"}, {"ctrl.fn.look_right.label", "ctrl.fn.look_right.text"}},
    {{"ctrl.fn.alt_fire_phone.label", "ctrl.fn.alt_fire_phone.text"},
     {"ctrl.fn.alt_fire.label", "ctrl.fn.alt_fire.text"}},
    {{"ctrl.fn.aim.label", "ctrl.fn.aim.text"}, {"ctrl.fn.handbrake.label", "ctrl.fn.handbrake.text"}},
    {{"ctrl.fn.cam_view.label", "ctrl.fn.cam_view.foot_text"},
     {"ctrl.fn.cam_view.label", "ctrl.fn.cam_view.veh_text"}},
    {{"ctrl.fn.crouch.label", "ctrl.fn.crouch.text"}, {"ctrl.fn.horn.label", "ctrl.fn.horn.text"}},
    {{"ctrl.fn.look_behind.label", "ctrl.fn.look_behind.text"},
     {"ctrl.fn.sub_mission.label", "ctrl.fn.sub_mission.text"}},
    {{"ctrl.fn.grp_fwd.label", "ctrl.fn.grp_fwd.text"}, {"ctrl.fn.next_stn.label", "ctrl.fn.next_stn.text"}},
    {{"ctrl.fn.ans_yes.label", "ctrl.fn.ans_yes.text"}, {"ctrl.fn.yes_skip.label", "ctrl.fn.yes_skip.text"}},
    {{"ctrl.fn.grp_back.label", "ctrl.fn.grp_back.text"}, {"ctrl.fn.prev_stn.label", "ctrl.fn.prev_stn.text"}},
    {{"ctrl.fn.ans_no.label", "ctrl.fn.ans_no.text"}, {"ctrl.fn.ans_no.label", "ctrl.fn.ans_no.text"}},
    {{"ctrl.fn.walk.label", "ctrl.fn.walk.text"}, {NULL, NULL}},
    {{NULL, NULL}, {"ctrl.fn.skip_track.label", "ctrl.fn.skip_track.text"}},
    {{NULL, NULL}, {"ctrl.fn.look_back.label", "ctrl.fn.look_back.text"}},
    {{NULL, NULL}, {"ctrl.fn.shoot_left.label", "ctrl.fn.shoot_left.text"}},
    {{NULL, NULL}, {"ctrl.fn.shoot_right.label", "ctrl.fn.shoot_right.text"}},
};

bool IsPermutation(const unsigned char *values, int count)
{
    unsigned seen = 0;
    for (int i = 0; i < count; i++) {
        if (values[i] >= count || (seen & (1u << values[i])))
            return false;
        seen |= 1u << values[i];
    }
    return true;
}

int Exchange(unsigned char *values, int count, int target, int value)
{
    if (target < 0 || target >= count || value < 0 || value >= count || values[target] == value)
        return -1;
    int holder = 0;
    while (holder < count && values[holder] != value)
        holder++;
    if (holder == count)
        return -1;
    values[holder] = values[target];
    values[target] = (unsigned char)value;
    return holder;
}

int FunctionSlot(int function)
{
    return function < START_SLOT ? function : function + 1;
}

unsigned FunctionAction(int function)
{
    return function == PORT3DS_FUNCTION_WALK ? PORT3DS_ACTION_WALK : PORT3DS_ACTION_RADIO_TRACK_SKIP;
}

int CountButtons(unsigned buttons)
{
    int count = 0;
    for (; buttons; buttons &= buttons - 1)
        count++;
    return count;
}

int FunctionOf(const Port3dsButtonSet &set, unsigned input)
{
    for (int i = 0; input && i < PORT3DS_FUNCTIONS; i++)
        if (set.inputs[i] == input)
            return i;
    return -1;
}

// Function that an input runs in play, or -1.
int RunningFunction(const Port3dsButtonSet &set, int setId, unsigned input)
{
    const int function = Port3dsInputReserved(input) ? -1 : FunctionOf(set, input);
    return Port3dsFunctionListed(setId, function) ? function : -1;
}

// One or two buttons, without Start and the unused bits.
bool InputKnown(unsigned input)
{
    unsigned known = 0;
    for (int i = 0; i < BUTTON_NAMES; i++)
        known |= buttonNames[i].button;
    const int count = CountButtons(input);
    return count >= 1 && count <= 2 && !(input & ~known);
}

// The button that stands for an input, its lowest one besides Select.
unsigned KeyButton(unsigned input)
{
    const unsigned others = input & ~SELECT;
    return others ? others & (0u - others) : input;
}

bool SetValid(const Port3dsButtonSet &buttons)
{
    for (int i = 0; i < PORT3DS_FUNCTIONS; i++) {
        const unsigned input = buttons.inputs[i];
        if (input != 0 && (!InputKnown(input) || FunctionOf(buttons, input) != i))
            return false;
    }
    return true;
}

char *EncodeInput(unsigned input, char *out)
{
    out[0] = NO_BUTTON;
    out[1] = NO_BUTTON;
    for (int bit = 0, count = 0; bit < PORT3DS_BUTTON_BITS && count < 2; bit++)
        if (input & (1u << bit))
            out[count++] = (char)('A' + bit);
    return out + 2;
}

// Returns zero for no input, and an unassignable value for malformed characters.
unsigned DecodeInput(const char *in)
{
    if (in[0] == NO_BUTTON)
        return in[1] == NO_BUTTON ? 0 : PORT3DS_BUTTON_START;
    const int first = in[0] - 'A';
    const int second = in[1] - 'A';
    if (first < 0 || first >= PORT3DS_BUTTON_BITS)
        return PORT3DS_BUTTON_START;
    if (in[1] == NO_BUTTON)
        return 1u << first;
    if (second <= first || second >= PORT3DS_BUTTON_BITS)
        return PORT3DS_BUTTON_START;
    return 1u << first | 1u << second;
}

// Reads the source digits and the inversion digits, each group after a colon.
// The old format has one inversion for both sets.
bool DecodeSticks(const char *in, bool oldFormat, Port3dsControlMap *map)
{
    if (*in++ != ':')
        return false;
    // Out-of-range characters wrap to large values that validation rejects.
    for (int i = 0; i < PORT3DS_AXES; i++)
        map->axes[i] = (unsigned char)(*in++ - '0');
    if (*in++ != ':')
        return false;
    for (int i = 0; i < PORT3DS_AXES; i++) {
        map->inverted[i] = (unsigned char)(*in++ - '0');
        if (oldFormat && map->inverted[i] > 1)
            return false;
        if (oldFormat && map->inverted[i])
            map->inverted[i] = PORT3DS_ALL_SETS;
    }
    return true;
}

// Follow presses and releases of the buttons, and tell which inputs act now.
// - active holds each acting input at its key button
void ReadHeldButtons(const Port3dsButtonSet &set, unsigned buttons, bool dpadTaken, Port3dsHeldButtons *held,
                     unsigned short *active)
{
    unsigned fresh = buttons & ~held->buttons;
    const bool selectReleased = (held->buttons & ~buttons & SELECT) != 0;
    held->buttons = buttons;

    // A combination ends with either button, and the other one stays held back.
    for (int bit = 0; bit < PORT3DS_BUTTON_BITS; bit++)
        if (!(buttons & (1u << bit)) || (held->pressedFor[bit] & ~buttons))
            held->pressedFor[bit] = 0;

    if (fresh & SELECT)
        held->selectUsed = false;
    fresh &= ~SELECT;
    for (int bit = 0; (buttons & SELECT) && bit < PORT3DS_BUTTON_BITS; bit++) {
        const unsigned input = SELECT | 1u << bit;
        if (!(fresh & (1u << bit)) || (!Port3dsInputReserved(input) && FunctionOf(set, input) < 0))
            continue;
        held->pressedFor[bit] = (unsigned short)input;
        held->selectUsed = true;
        fresh &= ~input;
    }

    for (int i = 0; i < PORT3DS_FUNCTIONS; i++) {
        const unsigned input = set.inputs[i];
        if (!Port3dsInputCombination(input) || (input & SELECT) || (input & ~buttons) || !(input & fresh) ||
            (dpadTaken && (input & DPAD)))
            continue;
        // The combination completed first keeps its buttons until it ends.
        bool taken = false;
        for (int bit = 0; bit < PORT3DS_BUTTON_BITS; bit++)
            taken = taken || ((input & (1u << bit)) && Port3dsInputCombination(held->pressedFor[bit]));
        if (taken)
            continue;
        for (int bit = 0; bit < PORT3DS_BUTTON_BITS; bit++)
            if (input & (1u << bit))
                held->pressedFor[bit] = (unsigned short)input;
        fresh &= ~input;
    }

    for (int bit = 0; bit < PORT3DS_BUTTON_BITS; bit++) {
        const unsigned button = 1u << bit;
        if (fresh & button)
            held->pressedFor[bit] = (unsigned short)button;
        const unsigned input = held->pressedFor[bit];
        active[bit] = (unsigned short)(input && KeyButton(input) == button ? input : 0);
        if (button == SELECT && selectReleased && !held->selectUsed)
            active[bit] = (unsigned short)SELECT;
    }
}

// Hold back the fire of a side shot until the view has turned.
unsigned DelaySideShot(unsigned running, bool ownFire, Port3dsSideShot *shot)
{
    const unsigned looks = running & SIDE_LOOKS;
    if (looks != shot->looks)
        shot->frames = shot->ownFire ? SIDE_SHOT_DELAY : 0;
    else if (shot->frames < SIDE_SHOT_DELAY)
        shot->frames++;
    shot->looks = looks;
    shot->ownFire = ownFire;
    return ownFire || shot->frames == SIDE_SHOT_DELAY ? running : running & ~FIRE;
}

// Follow a side shot over the menu, and return the functions that work again without fire held back.
unsigned ResumeSideShot(unsigned resumed, bool ownFire, Port3dsSideShot *shot)
{
    if ((resumed & SIDE_LOOKS) != shot->looks) {
        shot->looks = resumed & SIDE_LOOKS;
        shot->frames = 0;
    }
    shot->ownFire = false;
    return ownFire || shot->frames == SIDE_SHOT_DELAY ? resumed : resumed & ~FIRE;
}

}  // namespace

const Port3dsControlMap &Port3dsDefaultControlMap()
{
    return defaultMap;
}

bool Port3dsControlMapValid(const Port3dsControlMap &map)
{
    for (int set = 0; set < PORT3DS_SETS; set++)
        if (!SetValid(map.sets[set]))
            return false;
    if (!IsPermutation(map.axes, PORT3DS_AXES))
        return false;
    for (int i = 0; i < PORT3DS_AXES; i++)
        if (map.inverted[i] > PORT3DS_ALL_SETS ||
            (i < PORT3DS_AXIS_CAMERA_X && map.inverted[i] != 0 && map.inverted[i] != PORT3DS_ALL_SETS))
            return false;
    return true;
}

bool Port3dsFunctionListed(int set, int function)
{
    return set >= 0 && set < PORT3DS_SETS && function >= 0 && function < PORT3DS_FUNCTIONS &&
           functions[function][set].label != NULL;
}

const char *Port3dsFunctionLabel(int set, int function)
{
    return Port3dsFunctionListed(set, function) ? PortLocGet(functions[function][set].label) : "";
}

const char *Port3dsFunctionText(int set, int function)
{
    return Port3dsFunctionListed(set, function) ? PortLocGet(functions[function][set].text) : "";
}

unsigned Port3dsFunctionParts(int function)
{
    switch (function) {
    case PORT3DS_FUNCTION_LOOK_BACK:
        return 1u << PORT3DS_FUNCTION_LEFT | 1u << PORT3DS_FUNCTION_RIGHT;
    case PORT3DS_FUNCTION_SHOOT_LEFT:
        return 1u << PORT3DS_FUNCTION_LEFT | 1u << PORT3DS_FUNCTION_FIRE;
    case PORT3DS_FUNCTION_SHOOT_RIGHT:
        return 1u << PORT3DS_FUNCTION_RIGHT | 1u << PORT3DS_FUNCTION_FIRE;
    default:
        return 1u << function;
    }
}

bool Port3dsInputAssignable(unsigned input)
{
    return InputKnown(input) && !Port3dsInputReserved(input);
}

bool Port3dsInputReserved(unsigned input)
{
    return PORT3DS_SCREEN_COMBINATIONS && (input == SCREEN_PAGE_INPUT || input == SCREEN_LOG_INPUT);
}

bool Port3dsInputCombination(unsigned input)
{
    return (input & (input - 1)) != 0;
}

const char *Port3dsInputName(unsigned input, char *text, size_t size)
{
    size_t used = 0;
    if (size)
        text[0] = '\0';
    for (int i = 0; i < BUTTON_NAMES && used < size; i++)
        if (input & buttonNames[i].button)
            used += (size_t)snprintf(text + used, size - used, "%s%s", used ? "+" : "", buttonNames[i].name);
    return text;
}

int Port3dsInputHolder(const Port3dsControlMap &map, int set, unsigned input)
{
    const int function = FunctionOf(map.sets[set], input);
    return Port3dsFunctionListed(set, function) ? function : -1;
}

unsigned Port3dsUnusedButtons(const Port3dsControlMap &map, int set)
{
    unsigned unused = 0;
    for (int i = 0; i < BUTTON_NAMES; i++)
        if (Port3dsInputHolder(map, set, buttonNames[i].button) < 0)
            unused |= buttonNames[i].button;
    return unused;
}

bool Port3dsAssignInput(Port3dsControlMap *map, int set, int function, unsigned input, Port3dsAssignResult *result)
{
    result->exchanged = -1;
    result->freed = 0;
    if (!Port3dsFunctionListed(set, function) || !Port3dsInputAssignable(input) ||
        map->sets[set].inputs[function] == input)
        return false;
    unsigned short *const inputs = map->sets[set].inputs;
    const int holder = FunctionOf(map->sets[set], input);
    if (Port3dsFunctionListed(set, holder)) {
        const unsigned standard = defaultMap.sets[set].inputs[holder];
        const bool returns = inputs[function] == 0 && FunctionOf(map->sets[set], standard) < 0;
        inputs[holder] = returns ? (unsigned short)standard : inputs[function];
        result->exchanged = holder;
    } else {
        if (holder >= 0)
            inputs[holder] = 0;
        result->freed = inputs[function];
    }
    inputs[function] = (unsigned short)input;
    return true;
}

bool Port3dsRestoreInput(Port3dsControlMap *map, int set, int function, Port3dsAssignResult *result)
{
    result->exchanged = -1;
    result->freed = 0;
    if (!Port3dsFunctionListed(set, function))
        return false;
    const unsigned standard = defaultMap.sets[set].inputs[function];
    if (standard)
        return Port3dsAssignInput(map, set, function, standard, result);
    result->freed = map->sets[set].inputs[function];
    map->sets[set].inputs[function] = 0;
    return result->freed != 0;
}

int Port3dsAssignAxis(Port3dsControlMap *map, int axis, int source)
{
    return Exchange(map->axes, PORT3DS_AXES, axis, source);
}

void Port3dsCycleAxis(Port3dsAxisCycle *cycle, Port3dsControlMap *map, int axis, int step)
{
    if (axis < 0 || axis >= PORT3DS_AXES)
        return;
    if (!cycle->started || cycle->axis != axis || memcmp(cycle->last, map->axes, sizeof(cycle->last)) != 0) {
        cycle->started = true;
        cycle->axis = axis;
        memcpy(cycle->base, map->axes, sizeof(cycle->base));
    }
    const int source = (map->axes[axis] + (step < 0 ? PORT3DS_AXES - 1 : 1)) % PORT3DS_AXES;
    memcpy(map->axes, cycle->base, sizeof(map->axes));
    Port3dsAssignAxis(map, axis, source);
    memcpy(cycle->last, map->axes, sizeof(cycle->last));
}

void Port3dsResetButtons(Port3dsControlMap *map)
{
    memcpy(map->sets, defaultMap.sets, sizeof(map->sets));
}

void Port3dsResetSticks(Port3dsControlMap *map)
{
    memcpy(map->axes, defaultMap.axes, sizeof(map->axes));
    memcpy(map->inverted, defaultMap.inverted, sizeof(map->inverted));
}

void Port3dsSetStickPreset(Port3dsControlMap *map, int preset)
{
    if (preset == PORT3DS_STICKS_DEFAULT)
        memcpy(map->axes, defaultMap.axes, sizeof(map->axes));
    else if (preset == PORT3DS_STICKS_SWAPPED)
        memcpy(map->axes, swappedSticks, sizeof(map->axes));
}

int Port3dsGetStickPreset(const Port3dsControlMap &map)
{
    if (memcmp(map.axes, defaultMap.axes, sizeof(map.axes)) == 0)
        return PORT3DS_STICKS_DEFAULT;
    if (memcmp(map.axes, swappedSticks, sizeof(map.axes)) == 0)
        return PORT3DS_STICKS_SWAPPED;
    return PORT3DS_STICKS_CUSTOM;
}

void Port3dsImportStickInversions(Port3dsControlMap *map, const bool flags[6])
{
    for (int stick = 0; stick < 2; stick++) {
        const int x = stick * 2;
        const int y = x + 1;
        // A stick swap sent its X axis to the game's Y axis and back.
        const bool swap = flags[4 + stick];
        map->axes[x] = (unsigned char)(swap ? y : x);
        map->axes[y] = (unsigned char)(swap ? x : y);
        map->inverted[x] = flags[map->axes[x]] ? PORT3DS_ALL_SETS : 0;
        map->inverted[y] = flags[map->axes[y]] ? PORT3DS_ALL_SETS : 0;
    }
}

bool Port3dsEncodeControlMap(const Port3dsControlMap &map, char *text, size_t size)
{
    if (size < (size_t)PORT3DS_CONTROL_MAP_TEXT || !Port3dsControlMapValid(map))
        return false;
    char *out = text;
    memcpy(out, VERSION_PREFIX, 2);
    out += 2;
    for (int set = 0; set < PORT3DS_SETS; set++) {
        for (int i = 0; i < PORT3DS_FUNCTIONS; i++)
            out = EncodeInput(map.sets[set].inputs[i], out);
        *out++ = ':';
    }
    for (int i = 0; i < PORT3DS_AXES; i++)
        *out++ = (char)('0' + map.axes[i]);
    *out++ = ':';
    for (int i = 0; i < PORT3DS_AXES; i++)
        *out++ = (char)('0' + map.inverted[i]);
    *out = '\0';
    return true;
}

bool Port3dsDecodeControlMap(const char *text, Port3dsControlMap *map)
{
    *map = defaultMap;
    if (!text)
        return false;
    // Functions that an older text does not name keep their defaults, which are no inputs.
    Port3dsControlMap read = defaultMap;
    const char *in = text + 2;
    const bool oldFormat = strncmp(text, OLD_VERSION_PREFIX, 2) == 0;
    const bool padFormat = strncmp(text, PAD_VERSION_PREFIX, 2) == 0;
    const int named = padFormat ? PAD_FUNCTIONS : PORT3DS_FUNCTIONS;
    const size_t length = padFormat ? PAD_CONTROL_MAP_TEXT : PORT3DS_CONTROL_MAP_TEXT - 1;
    if ((padFormat || strncmp(text, VERSION_PREFIX, 2) == 0) && strlen(text) == length) {
        for (int set = 0; set < PORT3DS_SETS; set++) {
            if (set && *in++ != ':')
                return false;
            for (int i = 0; i < named; i++, in += 2)
                read.sets[set].inputs[i] = (unsigned short)DecodeInput(in);
        }
    } else if (oldFormat && strlen(text) == (size_t)OLD_CONTROL_MAP_TEXT) {
        for (int i = 0; i < PAD_FUNCTIONS; i++) {
            const int input = *in++ - 'A';
            if (input < 0 || input >= PAD_FUNCTIONS)
                return false;
            for (int set = 0; set < PORT3DS_SETS; set++)
                read.sets[set].inputs[i] = defaultMap.sets[set].inputs[input];
        }
    } else {
        return false;
    }
    if (!DecodeSticks(in, oldFormat, &read) || !Port3dsControlMapValid(read))
        return false;
    *map = read;
    return true;
}

int Port3dsJoyButtonFunction(int joyButton)
{
    const int slot = joyButton - 1;
    if (slot < 0 || slot == START_SLOT || slot > FunctionSlot(PORT3DS_FUNCTION_NO))
        return -1;
    return slot < START_SLOT ? slot : slot - 1;
}

const char *Port3dsAxisSourceName(int source)
{
    static const char *const keys[PORT3DS_AXES] = {"ctrl.axis.cpad_x", "ctrl.axis.cpad_y", "ctrl.axis.cstick_x",
                                                   "ctrl.axis.cstick_y"};
    return source >= 0 && source < PORT3DS_AXES ? PortLocGet(keys[source]) : "";
}

const char *Port3dsAxisDirectionName(const Port3dsControlMap &map, int set, int axis, bool positive)
{
    static const char *const keys[PORT3DS_AXES][2] = {
        {"ctrl.dir.cpad_left", "ctrl.dir.cpad_right"},
        {"ctrl.dir.cpad_up", "ctrl.dir.cpad_down"},
        {"ctrl.dir.cstick_left", "ctrl.dir.cstick_right"},
        {"ctrl.dir.cstick_up", "ctrl.dir.cstick_down"},
    };
    if (axis < 0 || axis >= PORT3DS_AXES)
        return "";
    const bool physical = Port3dsAxisInverted(map, set, axis) ? !positive : positive;
    return PortLocGet(keys[map.axes[axis]][physical ? 1 : 0]);
}

void Port3dsCycleInversion(Port3dsControlMap *map, int axis, int step)
{
    if (axis < 0 || axis >= PORT3DS_AXES)
        return;
    const int values = PORT3DS_ALL_SETS + 1;
    if (axis < PORT3DS_AXIS_CAMERA_X)
        map->inverted[axis] = map->inverted[axis] ? 0 : PORT3DS_ALL_SETS;
    else
        map->inverted[axis] = (unsigned char)((map->inverted[axis] + (step < 0 ? values - 1 : 1)) % values);
}

const char *Port3dsInversionName(const Port3dsControlMap &map, int axis)
{
    static const char *const keys[PORT3DS_ALL_SETS + 1] = {"common.off", "val.gyro_on_foot", "val.in_vehicle",
                                                           "val.both"};
    const int inverted = map.inverted[axis] & PORT3DS_ALL_SETS;
    return axis < PORT3DS_AXIS_CAMERA_X && inverted ? PortLocGet("common.on") : PortLocGet(keys[inverted]);
}

unsigned Port3dsRemapButtons(const Port3dsControlMap &map, int setId, unsigned buttons, bool inMenu, bool dpadTaken,
                             Port3dsRemapState *remap, Port3dsMappedState *state)
{
    const Port3dsButtonSet &set = map.sets[setId];
    unsigned short active[PORT3DS_BUTTON_BITS];
    if (!remap->started && !inMenu) {
        remap->started = true;
        remap->set = set;
        remap->setId = setId;
    }
    ReadHeldButtons(set, buttons, dpadTaken, &remap->held, active);

    unsigned dpad = 0;
    unsigned held = 0;
    unsigned pressed = 0;
    for (int bit = 0; bit < PORT3DS_BUTTON_BITS; bit++) {
        const unsigned button = 1u << bit;
        if (Port3dsInputReserved(active[bit]))
            state->actions |= active[bit] == SCREEN_PAGE_INPUT ? PORT3DS_ACTION_SCREEN_PAGE : PORT3DS_ACTION_SCREEN_LOG;
        if (dpadTaken && active[bit] == button && (button & DPAD)) {
            dpad |= button;
            active[bit] = 0;
        }
        if (active[bit])
            held |= button;
        if (active[bit] == remap->active[bit])
            continue;
        // Another input of the same button starts afresh, as a completed combination does.
        remap->carried &= ~button;
        remap->menuPressed &= ~button;
        remap->suppressed &= ~button;
        if (active[bit])
            pressed |= button;
        remap->active[bit] = active[bit];
    }

    if (inMenu && !remap->inMenu) {
        remap->carried = held;
    } else if (inMenu) {
        for (int bit = 0; bit < PORT3DS_BUTTON_BITS; bit++)
            if ((pressed & MENU_BUTTONS & (1u << bit)) && active[bit] == 1u << bit)
                remap->menuPressed |= 1u << bit;
    }

    remap->resumed = 0;
    if (!inMenu) {
        // A press made in the menu was never used under the old assignment.
        // A Select tap acts on release, so it began earlier than this frame.
        const unsigned used = (remap->inMenu ? remap->carried : held & ~pressed) | (held & SELECT);
        for (int bit = 0; bit < PORT3DS_BUTTON_BITS; bit++)
            if ((used & (1u << bit)) &&
                RunningFunction(remap->set, remap->setId, active[bit]) != RunningFunction(set, setId, active[bit]))
                remap->suppressed |= 1u << bit;
        // A held Select loses its tap when the tap means something else now.
        if (RunningFunction(remap->set, remap->setId, SELECT) != RunningFunction(set, setId, SELECT))
            remap->held.selectUsed = true;
        remap->set = set;
        remap->setId = setId;
        remap->suppressed |= remap->menuPressed;
        const unsigned resumed = remap->carried & ~remap->suppressed;
        bool ownFire = false;
        for (int bit = 0; bit < PORT3DS_BUTTON_BITS; bit++) {
            const int function = resumed & (1u << bit) ? RunningFunction(set, setId, active[bit]) : -1;
            if (function >= 0)
                remap->resumed |= Port3dsFunctionParts(function);
            ownFire = ownFire || function == PORT3DS_FUNCTION_FIRE;
        }
        if (remap->inMenu)
            remap->resumed = ResumeSideShot(remap->resumed, ownFire, &remap->sideShot);
        remap->carried = 0;
        remap->menuPressed = 0;
    }
    remap->inMenu = inMenu;

    unsigned running = 0;
    bool ownFire = false;
    const unsigned acting = held & ~remap->suppressed & ~remap->carried;
    for (int bit = 0; bit < PORT3DS_BUTTON_BITS; bit++) {
        const int function = acting & (1u << bit) ? RunningFunction(set, setId, active[bit]) : -1;
        if (function >= 0)
            running |= Port3dsFunctionParts(function);
        ownFire = ownFire || function == PORT3DS_FUNCTION_FIRE;
    }
    if (!inMenu)
        running = DelaySideShot(running, ownFire, &remap->sideShot);
    Port3dsRunFunctions(running, state);
    return dpad;
}

unsigned Port3dsRunningFunctions(const Port3dsMappedState &state)
{
    unsigned running = 0;
    for (int i = 0; i < PAD_FUNCTIONS; i++)
        if (i < PORT3DS_FUNCTION_WALK ? state.buttons[FunctionSlot(i)] != 0 : (state.actions & FunctionAction(i)) != 0)
            running |= 1u << i;
    return running;
}

void Port3dsRunFunctions(unsigned functions, Port3dsMappedState *state)
{
    for (int i = 0; i < PAD_FUNCTIONS; i++) {
        const bool runs = (functions & (1u << i)) != 0;
        if (i < PORT3DS_FUNCTION_WALK)
            state->buttons[FunctionSlot(i)] = runs ? BUTTON_DOWN : 0;
        else if (runs)
            state->actions |= FunctionAction(i);
        else
            state->actions &= ~FunctionAction(i);
    }
}

void Port3dsCaptureBegin(Port3dsCaptureState *capture)
{
    capture->active = true;
    capture->released = false;
    capture->gathered = 0;
    capture->result = PORT3DS_CAPTURE_WAITING;
}

void Port3dsCaptureCancel(Port3dsCaptureState *capture)
{
    capture->active = false;
    capture->released = false;
    capture->gathered = 0;
    capture->result = PORT3DS_CAPTURE_IDLE;
}

void Port3dsCaptureFeed(Port3dsCaptureState *capture, unsigned buttons)
{
    if (!capture->active || capture->result != PORT3DS_CAPTURE_WAITING)
        return;
    if (!capture->released) {
        capture->released = buttons == 0;
        return;
    }
    if (buttons & PORT3DS_BUTTON_START) {
        capture->result = PORT3DS_CAPTURE_CANCELLED;
        return;
    }
    capture->gathered |= buttons;
    if (buttons || !capture->gathered)
        return;
    if (CountButtons(capture->gathered) > 2)
        capture->result = PORT3DS_CAPTURE_TOO_MANY;
    else if (Port3dsInputReserved(capture->gathered))
        capture->result = PORT3DS_CAPTURE_RESERVED;
    else
        capture->result = PORT3DS_CAPTURE_INPUT;
}

Port3dsCaptureResult Port3dsCaptureTake(Port3dsCaptureState *capture, unsigned *input)
{
    const Port3dsCaptureResult result = capture->active ? capture->result : PORT3DS_CAPTURE_IDLE;
    *input = capture->gathered;
    if (result == PORT3DS_CAPTURE_CANCELLED || result == PORT3DS_CAPTURE_INPUT)
        Port3dsCaptureCancel(capture);
    else if (result == PORT3DS_CAPTURE_TOO_MANY || result == PORT3DS_CAPTURE_RESERVED)
        Port3dsCaptureBegin(capture);
    return result;
}

bool Port3dsSelectTapped(Port3dsSelectTap *tap, unsigned buttons)
{
    if (buttons == SELECT && tap->buttons == 0)
        tap->armed = true;
    else if (buttons & ~SELECT)
        tap->armed = false;
    tap->buttons = buttons;
    if (buttons != 0 || !tap->armed)
        return false;
    tap->armed = false;
    return true;
}
