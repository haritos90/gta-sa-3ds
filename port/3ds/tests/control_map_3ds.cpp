#include "../source/input_3ds.h"
#include "control_map_3ds.h"
#include "touch_sticks_3ds.h"
#include "special_stick_3ds.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);                                            \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

static bool Same(const Port3dsControlMap &a, const Port3dsControlMap &b)
{
    return memcmp(&a, &b, sizeof(a)) == 0;
}

const unsigned A = PORT3DS_BUTTON_A, B = PORT3DS_BUTTON_B, X = PORT3DS_BUTTON_X, Y = PORT3DS_BUTTON_Y;
const unsigned L = PORT3DS_BUTTON_L, R = PORT3DS_BUTTON_R, ZL = PORT3DS_BUTTON_ZL, ZR = PORT3DS_BUTTON_ZR;
const unsigned SELECT = PORT3DS_BUTTON_SELECT, START = PORT3DS_BUTTON_START;
const unsigned UP = PORT3DS_BUTTON_DPAD_UP, RIGHT = PORT3DS_BUTTON_DPAD_RIGHT;
const unsigned DOWN = PORT3DS_BUTTON_DPAD_DOWN, LEFT = PORT3DS_BUTTON_DPAD_LEFT;
const unsigned singles[13] = {A, B, X, Y, L, R, ZL, ZR, SELECT, UP, RIGHT, DOWN, LEFT};
const int FOOT = PORT3DS_SET_ON_FOOT, VEHICLE = PORT3DS_SET_IN_VEHICLE;

static unsigned Bit(int function)
{
    return 1u << function;
}

// What a function runs in a set, nothing where the set does not list it.
static unsigned Runs(int set, int function)
{
    return Port3dsFunctionListed(set, function) ? Port3dsFunctionParts(function) : 0;
}

static bool Assign(Port3dsControlMap *map, int set, int function, unsigned input)
{
    Port3dsAssignResult result;
    return Port3dsAssignInput(map, set, function, input, &result);
}

// The player who presses the buttons of a test.
struct Player
{
    Port3dsControlMap map;
    int set;
    bool inMenu;
    bool dpadTaken;
    unsigned dpad;
    unsigned actions;
    Port3dsRemapState remap;

    explicit Player(const Port3dsControlMap &start = Port3dsDefaultControlMap())
        : map(start), set(PORT3DS_SET_ON_FOOT), inMenu(false), dpadTaken(false), dpad(0), actions(0), remap()
    {
    }

    // One frame with these buttons down; returns the functions that run.
    unsigned Hold(unsigned buttons)
    {
        Port3dsMappedState state = {};
        const Port3dsControlMap &layout = inMenu ? Port3dsDefaultControlMap() : map;
        dpad = Port3dsRemapButtons(layout, set, buttons, inMenu, dpadTaken, &remap, &state);
        actions = state.actions;
        return Port3dsRunningFunctions(state);
    }

    // Hold an input from nothing, releasing Select where it acts on release.
    unsigned Press(unsigned input)
    {
        Hold(0);
        const unsigned running = Hold(input);
        return input == SELECT ? Hold(0) : running;
    }
};

static bool NameIs(unsigned input, const char *expected)
{
    char name[PORT3DS_INPUT_NAME];
    return strcmp(Port3dsInputName(input, name, sizeof(name)), expected) == 0;
}

static void CheckDefaults()
{
    const Port3dsControlMap &map = Port3dsDefaultControlMap();
    CHECK(Port3dsControlMapValid(map));
    CHECK(Port3dsGetStickPreset(map) == PORT3DS_STICKS_DEFAULT);
    CHECK(memcmp(&map.sets[FOOT], &map.sets[VEHICLE], sizeof(map.sets[FOOT])) == 0);
    for (int set = 0; set < PORT3DS_SETS; set++) {
        Player player;
        player.set = set;
        int listed = 0;
        for (int i = 0; i < PORT3DS_FUNCTIONS; i++) {
            const unsigned input = map.sets[set].inputs[i];
            // The functions that run two others begin without an input of their own.
            const bool combined = i >= PORT3DS_FUNCTION_LOOK_BACK;
            CHECK(combined ? input == 0 : Port3dsInputAssignable(input));
            CHECK(player.Press(input) == (combined ? 0 : Runs(set, i)));
            CHECK(player.actions == 0 || Port3dsFunctionListed(set, i));
            CHECK((Port3dsFunctionParts(i) == Bit(i)) != combined);
            CHECK(Port3dsFunctionListed(set, i) == (Port3dsFunctionLabel(set, i)[0] != '\0'));
            CHECK(Port3dsFunctionListed(set, i) == (Port3dsFunctionText(set, i)[0] != '\0'));
            CHECK(Port3dsInputHolder(map, set, input) == (Port3dsFunctionListed(set, i) && !combined ? i : -1));
            listed += Port3dsFunctionListed(set, i);
        }
        // Walking is for the set on foot, and four functions are for vehicles.
        CHECK(listed == PORT3DS_FUNCTIONS - (set == FOOT ? 4 : 1));
        CHECK(Port3dsUnusedButtons(map, set) == 0);
    }
    CHECK(!Port3dsFunctionListed(FOOT, PORT3DS_FUNCTION_SKIP_TRACK));
    CHECK(!Port3dsFunctionListed(VEHICLE, PORT3DS_FUNCTION_WALK));

    // Select+D-Pad Up walks on foot and does nothing in a vehicle, D-Pad Up and Select included.
    Player player;
    CHECK(player.Hold(SELECT) == 0 && player.Hold(SELECT | UP) == Bit(PORT3DS_FUNCTION_WALK));
    CHECK(player.actions == PORT3DS_ACTION_WALK && player.Hold(0) == 0);
    player.set = VEHICLE;
    const unsigned frames[] = {SELECT, SELECT | UP, SELECT | UP, UP, 0, SELECT, SELECT | UP, SELECT, 0, 0};
    for (int i = 0; i < 10; i++)
        CHECK(player.Hold(frames[i]) == 0 && player.actions == 0);
}

static void CheckInputs()
{
    // All 13 buttons and all their pairs can be assigned but for the two of the diagnostic pages.
    int pairs = 0;
    for (int i = 0; i < 13; i++) {
        CHECK(Port3dsInputAssignable(singles[i]));
        for (int j = i + 1; j < 13; j++) {
            const unsigned input = singles[i] | singles[j];
            CHECK(Port3dsInputAssignable(input) != Port3dsInputReserved(input));
            pairs += Port3dsInputAssignable(input);
            // Every pair has room for its whole name.
            char first[PORT3DS_INPUT_NAME], second[PORT3DS_INPUT_NAME], pair[PORT3DS_INPUT_NAME];
            Port3dsInputName(singles[i], first, sizeof(first));
            Port3dsInputName(singles[j], second, sizeof(second));
            Port3dsInputName(input, pair, sizeof(pair));
            CHECK(strlen(pair) == strlen(first) + 1 + strlen(second));
        }
    }
    CHECK(pairs == (PORT3DS_SCREEN_COMBINATIONS ? 78 - 2 : 78));
#ifdef GTASA_3DS_DIAGNOSTICS_SCREEN
    CHECK(Port3dsInputReserved(SELECT | LEFT) && Port3dsInputReserved(SELECT | RIGHT));
#else
    CHECK(Port3dsInputAssignable(SELECT | LEFT) && Port3dsInputAssignable(SELECT | RIGHT));
#endif
    CHECK(!Port3dsInputAssignable(0) && !Port3dsInputAssignable(START) && !Port3dsInputAssignable(A | START));
    CHECK(!Port3dsInputAssignable(A | B | X) && !Port3dsInputAssignable(1u << 12));

    CHECK(NameIs(SELECT | L, "Select+L") && NameIs(SELECT | B, "Select+B") && NameIs(B | A, "A+B"));
    CHECK(NameIs(Y | X, "X+Y") && NameIs(ZR | L, "L+ZR") && NameIs(0, ""));
}

static void CheckAssign()
{
    Port3dsControlMap map = Port3dsDefaultControlMap();
    Port3dsAssignResult result;

    // A free pair is taken: nothing else moves, and the old button becomes free.
    Port3dsControlMap expected = map;
    expected.sets[FOOT].inputs[PORT3DS_FUNCTION_FIRE] = (unsigned short)(X | Y);
    CHECK(Port3dsAssignInput(&map, FOOT, PORT3DS_FUNCTION_FIRE, Y | X, &result));
    CHECK(result.exchanged == -1 && result.freed == B);
    CHECK(Same(map, expected) && Port3dsControlMapValid(map));
    CHECK(Port3dsUnusedButtons(map, FOOT) == B && Port3dsUnusedButtons(map, VEHICLE) == 0);
    CHECK(Port3dsInputHolder(map, FOOT, B) == -1 && Port3dsInputHolder(map, FOOT, X | Y) == PORT3DS_FUNCTION_FIRE);

    // The freed button is simply taken by another function.
    CHECK(Port3dsAssignInput(&map, FOOT, PORT3DS_FUNCTION_CROUCH, B, &result));
    CHECK(result.exchanged == -1 && result.freed == (SELECT | L));
    CHECK(Port3dsUnusedButtons(map, FOOT) == 0);

    // A used input exchanges places, a combination as well as a button.
    CHECK(Port3dsAssignInput(&map, FOOT, PORT3DS_FUNCTION_JUMP, X | Y, &result));
    CHECK(result.exchanged == PORT3DS_FUNCTION_FIRE && result.freed == 0);
    CHECK(map.sets[FOOT].inputs[PORT3DS_FUNCTION_FIRE] == X);
    CHECK(map.sets[FOOT].inputs[PORT3DS_FUNCTION_JUMP] == (X | Y));

    // The other set has not changed, and may use the same inputs for other functions.
    CHECK(memcmp(&map.sets[VEHICLE], &Port3dsDefaultControlMap().sets[VEHICLE], sizeof(map.sets[VEHICLE])) == 0);
    CHECK(Port3dsAssignInput(&map, VEHICLE, PORT3DS_FUNCTION_CROUCH, X | Y, &result));
    CHECK(result.exchanged == -1 && result.freed == (SELECT | L));

    // The input of a function that does nothing in the set counts as free.
    CHECK(Port3dsInputHolder(map, VEHICLE, SELECT | UP) == -1);
    CHECK(Port3dsAssignInput(&map, VEHICLE, PORT3DS_FUNCTION_AIM, SELECT | UP, &result));
    CHECK(result.exchanged == -1 && result.freed == R);
    CHECK(map.sets[VEHICLE].inputs[PORT3DS_FUNCTION_WALK] == 0 && Port3dsControlMapValid(map));
    CHECK(map.sets[FOOT].inputs[PORT3DS_FUNCTION_WALK] == (SELECT | UP));

    // The present input, fixed inputs, and functions without a row change nothing.
    const Port3dsControlMap before = map;
    CHECK(!Port3dsAssignInput(&map, VEHICLE, PORT3DS_FUNCTION_AIM, SELECT | UP, &result));
    CHECK(!Port3dsAssignInput(&map, VEHICLE, PORT3DS_FUNCTION_WALK, A, &result));
    CHECK(!PORT3DS_SCREEN_COMBINATIONS ||
          !Port3dsAssignInput(&map, FOOT, PORT3DS_FUNCTION_FIRE, SELECT | LEFT, &result));
    CHECK(!Port3dsAssignInput(&map, FOOT, PORT3DS_FUNCTION_FIRE, START, &result));
    CHECK(!Port3dsAssignInput(&map, FOOT, PORT3DS_FUNCTION_FIRE, A | B | X, &result));
    CHECK(!Port3dsAssignInput(&map, FOOT, PORT3DS_FUNCTIONS, A, &result));
    CHECK(!Port3dsAssignInput(&map, PORT3DS_SETS, PORT3DS_FUNCTION_FIRE, A, &result));
    CHECK(Port3dsAssignAxis(&map, PORT3DS_AXES, 0) == -1);
    CHECK(Same(before, map));

    // Any assignment sequence keeps the inputs apart and moves two functions at most.
    unsigned seed = 1;
    for (int i = 0; i < 5000; i++) {
        seed = seed * 1103515245u + 12345u;
        const unsigned input = singles[(seed >> 8) % 13] | singles[(seed >> 16) % 13];
        const int set = (seed >> 24) & 1;
        const int function = (int)((seed >> 12) % PORT3DS_FUNCTIONS);
        const Port3dsControlMap old = map;
        const int holder = Port3dsInputHolder(map, set, input);
        const bool changed = Port3dsAssignInput(&map, set, function, input, &result);
        CHECK(Port3dsControlMapValid(map));
        CHECK(!changed || result.exchanged == holder);
        CHECK(!changed || result.freed == (holder < 0 ? old.sets[set].inputs[function] : 0));
        // The holder takes the released input, or a free default where nothing was released.
        if (changed && holder >= 0 && old.sets[set].inputs[function])
            CHECK(map.sets[set].inputs[holder] == old.sets[set].inputs[function]);
        int moved = 0;
        for (int f = 0; f < PORT3DS_FUNCTIONS; f++) {
            if (Port3dsFunctionListed(set, f))
                moved += old.sets[set].inputs[f] != map.sets[set].inputs[f];
            CHECK(old.sets[!set].inputs[f] == map.sets[!set].inputs[f]);
        }
        CHECK(moved == (changed ? (holder < 0 ? 1 : 2) : 0));
        Port3dsAssignAxis(&map, (seed >> 8) % PORT3DS_AXES, (seed >> 16) % PORT3DS_AXES);
        CHECK(Port3dsControlMapValid(map));
    }
    Port3dsResetButtons(&map);
    Port3dsResetSticks(&map);
    CHECK(Same(map, Port3dsDefaultControlMap()));
}

static void CheckRestore()
{
    Port3dsControlMap map = Port3dsDefaultControlMap();
    Port3dsAssignResult result;
    CHECK(!Port3dsRestoreInput(&map, FOOT, PORT3DS_FUNCTION_FIRE, &result) && result.exchanged == -1);

    // Fire on X+Y returns to the free B, and the other set is not touched.
    CHECK(Assign(&map, FOOT, PORT3DS_FUNCTION_FIRE, X | Y) && Assign(&map, VEHICLE, PORT3DS_FUNCTION_FIRE, A | B));
    CHECK(Port3dsRestoreInput(&map, FOOT, PORT3DS_FUNCTION_FIRE, &result));
    CHECK(result.exchanged == -1 && result.freed == (X | Y) && map.sets[FOOT].inputs[PORT3DS_FUNCTION_FIRE] == B);
    CHECK(map.sets[VEHICLE].inputs[PORT3DS_FUNCTION_FIRE] == (A | B));

    // A default that another function uses is exchanged, so both keep an input.
    CHECK(Assign(&map, FOOT, PORT3DS_FUNCTION_FIRE, X) && map.sets[FOOT].inputs[PORT3DS_FUNCTION_JUMP] == B);
    CHECK(Assign(&map, FOOT, PORT3DS_FUNCTION_JUMP, A) && map.sets[FOOT].inputs[PORT3DS_FUNCTION_SPRINT] == B);
    CHECK(Port3dsRestoreInput(&map, FOOT, PORT3DS_FUNCTION_JUMP, &result));
    CHECK(result.exchanged == PORT3DS_FUNCTION_FIRE && map.sets[FOOT].inputs[PORT3DS_FUNCTION_FIRE] == A);
    CHECK(map.sets[FOOT].inputs[PORT3DS_FUNCTION_JUMP] == X);

    // Looking back loses its own input again, and takes nothing from another function.
    CHECK(Assign(&map, VEHICLE, PORT3DS_FUNCTION_LOOK_BACK, X | Y));
    CHECK(Port3dsRestoreInput(&map, VEHICLE, PORT3DS_FUNCTION_LOOK_BACK, &result));
    CHECK(result.exchanged == -1 && result.freed == (X | Y));
    CHECK(map.sets[VEHICLE].inputs[PORT3DS_FUNCTION_LOOK_BACK] == 0);
    CHECK(!Port3dsRestoreInput(&map, VEHICLE, PORT3DS_FUNCTION_LOOK_BACK, &result));
    CHECK(!Port3dsRestoreInput(&map, FOOT, PORT3DS_FUNCTION_LOOK_BACK, &result));
    CHECK(!Port3dsRestoreInput(&map, FOOT, PORT3DS_FUNCTIONS, &result));

    // Restoring every row in any order ends at the default layout.
    unsigned seed = 3;
    for (int round = 0; round < 200; round++) {
        for (int i = 0; i < 40; i++) {
            seed = seed * 1103515245u + 12345u;
            Assign(&map, (seed >> 24) & 1, (int)((seed >> 12) % PORT3DS_FUNCTIONS),
                   singles[(seed >> 8) % 13] | singles[(seed >> 16) % 13]);
        }
        const int first = (int)((seed >> 12) % PORT3DS_FUNCTIONS);
        for (int i = 0; i < PORT3DS_FUNCTIONS; i++)
            for (int set = 0; set < PORT3DS_SETS; set++)
                Port3dsRestoreInput(&map, set, (first + i) % PORT3DS_FUNCTIONS, &result);
        for (int i = 0; i < PORT3DS_FUNCTIONS; i++)
            for (int set = 0; set < PORT3DS_SETS; set++)
                CHECK(!Port3dsFunctionListed(set, i) ||
                      map.sets[set].inputs[i] == Port3dsDefaultControlMap().sets[set].inputs[i]);
        CHECK(Port3dsControlMapValid(map));
    }
}

static void CheckSelectTap()
{
    Port3dsSelectTap tap = {};
    CHECK(!Port3dsSelectTapped(&tap, 0) && !Port3dsSelectTapped(&tap, SELECT) && !Port3dsSelectTapped(&tap, SELECT));
    CHECK(Port3dsSelectTapped(&tap, 0) && !Port3dsSelectTapped(&tap, 0));
    // Another button before, during or after the press makes it no tap.
    const unsigned others[3][4] = {{A, A | SELECT, SELECT, 0}, {SELECT, SELECT | L, SELECT, 0}, {SELECT, SELECT | L, L, 0}};
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 4; j++)
            CHECK(!Port3dsSelectTapped(&tap, others[i][j]));
    CHECK(!Port3dsSelectTapped(&tap, SELECT) && Port3dsSelectTapped(&tap, 0));
}

static void CheckLookBackAndShooting()
{
    const unsigned fire = Bit(PORT3DS_FUNCTION_FIRE), left = Bit(PORT3DS_FUNCTION_LEFT);
    const unsigned right = Bit(PORT3DS_FUNCTION_RIGHT);
    // The default layout does all of it with two held functions, tap by tap.
    Player standard;
    standard.set = VEHICLE;
    CHECK(standard.Hold(ZL) == left && standard.Hold(ZL | B) == (left | fire));
    CHECK(standard.Hold(ZL) == left && standard.Hold(ZL | B) == (left | fire) && standard.Hold(B) == fire);
    CHECK(standard.Hold(0) == 0 && standard.Hold(ZL | ZR) == (left | right) && standard.Hold(ZR) == right);

    // L accelerates, R brakes, ZR fires, ZL pulls the handbrake, X looks back.
    const int order[7] = {PORT3DS_FUNCTION_SPRINT, PORT3DS_FUNCTION_JUMP,       PORT3DS_FUNCTION_FIRE,
                          PORT3DS_FUNCTION_AIM,    PORT3DS_FUNCTION_LOOK_BACK,  PORT3DS_FUNCTION_SHOOT_LEFT,
                          PORT3DS_FUNCTION_SHOOT_RIGHT};
    const unsigned inputs[7] = {L, R, ZR, ZL, X, ZR | X, ZL | X};
    for (int first = 0; first < 7; first++) {
        Player player;
        player.set = VEHICLE;
        // The rows may be filled in any order; one round more settles what later ones exchanged.
        for (int i = 0; i < 14; i++)
            Assign(&player.map, VEHICLE, order[(first + i) % 7], inputs[(first + i) % 7]);
        CHECK(Port3dsControlMapValid(player.map));
        for (int i = 0; i < 7; i++) {
            CHECK(player.map.sets[VEHICLE].inputs[order[i]] == inputs[i]);
            // A side shot turns the view first.
            const bool shot = order[i] >= PORT3DS_FUNCTION_SHOOT_LEFT;
            CHECK(player.Press(inputs[i]) == (Port3dsFunctionParts(order[i]) & ~(shot ? fire : 0)));
            player.Hold(inputs[i]);
            CHECK(player.Hold(inputs[i]) == Port3dsFunctionParts(order[i]));
        }
        // Firing goes on while the view turns, and driving with it.
        CHECK(player.Hold(0) == 0 && player.Hold(L | ZR) == (Bit(PORT3DS_FUNCTION_SPRINT) | fire));
        CHECK(player.Hold(L | ZR | X) == (Bit(PORT3DS_FUNCTION_SPRINT) | left | fire));
        CHECK(player.Hold(0) == 0 && player.Hold(X) == (left | right));
        CHECK(player.Hold(X | ZL) == right && player.Hold(X | ZL) == right);
        CHECK(player.Hold(X | ZL) == (right | fire) && player.Hold(0) == 0);

        // Held through the menu it works again afterwards, both parts of it.
        CHECK(player.Hold(ZR | X) == left && player.Hold(ZR | X) == left && player.Hold(ZR | X) == (left | fire));
        player.inMenu = true;
        CHECK(player.Hold(ZR | X) == 0);
        player.inMenu = false;
        CHECK(player.Hold(ZR | X) == (left | fire) && player.remap.resumed == (left | fire));
        CHECK(memcmp(&player.map.sets[FOOT], &Port3dsDefaultControlMap().sets[FOOT], sizeof(player.map.sets[FOOT])) == 0);
    }

    // A function without an input to give leaves the other one without, unless its default is free.
    Port3dsControlMap map = Port3dsDefaultControlMap();
    Port3dsAssignResult result;
    CHECK(Port3dsAssignInput(&map, VEHICLE, PORT3DS_FUNCTION_LOOK_BACK, X, &result));
    CHECK(result.exchanged == PORT3DS_FUNCTION_JUMP && result.freed == 0);
    CHECK(map.sets[VEHICLE].inputs[PORT3DS_FUNCTION_JUMP] == 0 && Port3dsControlMapValid(map));
    CHECK(Port3dsAssignInput(&map, VEHICLE, PORT3DS_FUNCTION_JUMP, A | B, &result));
    CHECK(result.exchanged == -1 && result.freed == 0);
    CHECK(Port3dsAssignInput(&map, VEHICLE, PORT3DS_FUNCTION_LOOK_BACK, X | Y, &result) && result.freed == X);
    CHECK(Port3dsAssignInput(&map, VEHICLE, PORT3DS_FUNCTION_SHOOT_LEFT, A | B, &result));
    CHECK(result.exchanged == PORT3DS_FUNCTION_JUMP && map.sets[VEHICLE].inputs[PORT3DS_FUNCTION_JUMP] == X);
}

static void CheckSideShots()
{
    const unsigned fire = Bit(PORT3DS_FUNCTION_FIRE), left = Bit(PORT3DS_FUNCTION_LEFT);
    const unsigned right = Bit(PORT3DS_FUNCTION_RIGHT);
    Port3dsControlMap map = Port3dsDefaultControlMap();
    CHECK(Assign(&map, VEHICLE, PORT3DS_FUNCTION_SHOOT_LEFT, L));
    CHECK(Assign(&map, VEHICLE, PORT3DS_FUNCTION_SHOOT_RIGHT, R));

    // Buttons of each frame, and what they run: B fires, ZL looks left, and L and R shoot to the sides.
    struct Frame
    {
        unsigned buttons;
        unsigned runs;
    };
    const Frame plays[][8] = {
        // The view turns for two frames, then fire joins it, and both end together.
        {{L, left}, {L, left}, {L, left | fire}, {L, left | fire}, {0, 0}, {L, left}, {L, left}, {L, left | fire}},
        // Another side begins again, directly and over both.
        {{L, left}, {L, left}, {L, left | fire}, {R, right}, {R, right}, {R, right | fire}, {0, 0}, {0, 0}},
        {{L, left}, {L, left}, {L, left | fire}, {L | R, left | right}, {L | R, left | right},
         {L | R, left | right | fire}, {R, right}, {R, right}},
        // A view that already looks there needs no more time.
        {{ZL, left}, {ZL, left}, {ZL, left}, {ZL | L, left | fire}, {L, left | fire}, {0, 0}, {0, 0}, {0, 0}},
        {{ZL, left}, {ZL | L, left}, {ZL | L, left | fire}, {ZL, left}, {0, 0}, {0, 0}, {0, 0}, {0, 0}},
        // Fire that already runs goes on, as with two buttons held by hand.
        {{B, fire}, {B, fire}, {B | L, left | fire}, {L, left | fire}, {L, left | fire}, {0, 0}, {0, 0}, {0, 0}},
        {{B, fire}, {L, left | fire}, {L, left | fire}, {R, right}, {R, right}, {R, right | fire}, {0, 0}, {0, 0}},
        {{B, fire}, {0, 0}, {L, left}, {L, left}, {L, left | fire}, {0, 0}, {0, 0}, {0, 0}},
    };
    for (unsigned play = 0; play < sizeof(plays) / sizeof(plays[0]); play++) {
        Player player(map);
        player.set = VEHICLE;
        for (int i = 0; i < 8; i++)
            CHECK(player.Hold(plays[play][i].buttons) == plays[play][i].runs);
    }

    // The menu opened before the shot began: only the look goes on, and the shot follows it.
    Player player(map);
    player.set = VEHICLE;
    CHECK(player.Hold(L) == left);
    player.inMenu = true;
    CHECK(player.Hold(L) == 0);
    player.inMenu = false;
    CHECK(player.Hold(L) == left && player.remap.resumed == left && player.Hold(L) == (left | fire));
    // Released and pressed anew in the menu, it is a new shot, also after one or after fire alone.
    const unsigned earlier[2] = {L, B};
    for (int i = 0; i < 2; i++) {
        CHECK(player.Hold(0) == 0);
        for (int frame = 0; frame < 4; frame++)
            player.Hold(earlier[i]);
        player.inMenu = true;
        player.Hold(earlier[i]);
        player.Hold(0);
        player.Hold(L);
        player.inMenu = false;
        CHECK(player.Hold(L) == left && player.remap.resumed == 0);
        CHECK(player.Hold(L) == left && player.Hold(L) == (left | fire));
    }

    // Without the fire button no shot ever leaves the car before the view has turned for two frames.
    Player any(map);
    any.set = VEHICLE;
    unsigned seed = 5, before = 0, last = 0;
    int shots = 0;
    for (int i = 0; i < 20000; i++) {
        seed = seed * 1103515245u + 12345u;
        const unsigned pick = (seed >> 16) & 15;
        const unsigned buttons = (pick & 1 ? L : 0) | (pick & 2 ? R : 0) | (pick & 4 ? ZL : 0) | (pick & 8 ? ZR : 0);
        // Hold each choice for some frames, or for a single one.
        for (unsigned frame = 0; frame <= ((seed >> 20) & 3); frame++) {
            const unsigned now = any.Hold(buttons);
            const unsigned looks = now & (left | right);
            if (now & fire) {
                shots++;
                CHECK(looks != 0 && (last & (left | right)) == looks && (before & (left | right)) == looks);
            }
            before = last;
            last = now;
        }
    }
    CHECK(shots > 1000);
}

static void CheckCombinationInPlay()
{
    // X+Y fires, while X and Y alone keep jumping and entering vehicles.
    Player player;
    CHECK(Assign(&player.map, FOOT, PORT3DS_FUNCTION_FIRE, X | Y));
    const unsigned fire = Bit(PORT3DS_FUNCTION_FIRE), jump = Bit(PORT3DS_FUNCTION_JUMP);
    const unsigned enter = Bit(PORT3DS_FUNCTION_ENTER_EXIT);
    CHECK(player.Press(X) == jump && player.Press(Y) == enter);
    // B is unused now.
    CHECK(player.Press(B) == 0);

    const unsigned orders[2][2] = {{X, Y}, {Y, X}};
    for (int order = 0; order < 2; order++) {
        for (int release = 0; release < 2; release++) {
            const unsigned first = orders[order][0], second = orders[order][1];
            const unsigned alone = first == X ? jump : enter;
            const unsigned left = orders[release][0], gone = orders[release][1];
            CHECK(player.Hold(0) == 0);
            // The first button acts at once, and the second one turns it into the combination.
            CHECK(player.Hold(first) == alone && player.Hold(first) == alone);
            CHECK(player.Hold(first | second) == fire && player.Hold(first | second) == fire);
            // The button still down stays quiet until it is released.
            CHECK(player.Hold(left) == 0 && player.Hold(left) == 0);
            // Pressing the other one again completes the combination once more.
            CHECK(player.Hold(left | gone) == fire);
            CHECK(player.Hold(gone) == 0 && player.Hold(0) == 0);
            CHECK(player.Hold(gone) == (gone == X ? jump : enter));
        }
    }
    // Both on one frame run the combination alone.
    CHECK(player.Hold(0) == 0 && player.Hold(X | Y) == fire && player.Hold(0) == 0);
    // Other buttons go on meanwhile.
    CHECK(player.Hold(A) == Bit(PORT3DS_FUNCTION_SPRINT));
    CHECK(player.Hold(A | X) == (Bit(PORT3DS_FUNCTION_SPRINT) | jump));
    CHECK(player.Hold(A | X | Y) == (Bit(PORT3DS_FUNCTION_SPRINT) | fire));
    CHECK(player.Hold(A | Y) == Bit(PORT3DS_FUNCTION_SPRINT));

    // Without the combination in the map both buttons act together.
    Player plain;
    CHECK(plain.Hold(X | Y) == (jump | enter));
}

static void CheckSelectCombinations()
{
    // Select+L, Select+B and A+B, the examples that Select chords did not cover.
    Player player;
    CHECK(Assign(&player.map, FOOT, PORT3DS_FUNCTION_JUMP, SELECT | L));
    CHECK(Assign(&player.map, FOOT, PORT3DS_FUNCTION_CROUCH, SELECT | B));
    CHECK(Assign(&player.map, FOOT, PORT3DS_FUNCTION_FIRE, A | B));
    CHECK(player.Press(SELECT | L) == Bit(PORT3DS_FUNCTION_JUMP));
    CHECK(player.Press(SELECT | B) == Bit(PORT3DS_FUNCTION_CROUCH));
    CHECK(player.Press(A | B) == Bit(PORT3DS_FUNCTION_FIRE));
    CHECK(player.Press(L) == Bit(PORT3DS_FUNCTION_ALT_FIRE) && player.Press(B) == 0);

    // Select begins the combination, and its release is no tap then.
    CHECK(player.Hold(0) == 0 && player.Hold(SELECT) == 0);
    CHECK(player.Hold(SELECT | B) == Bit(PORT3DS_FUNCTION_CROUCH));
    CHECK(player.Hold(SELECT) == 0 && player.Hold(0) == 0 && player.Hold(0) == 0);
    // Released first, it leaves the other button held back.
    CHECK(player.Hold(SELECT) == 0 && player.Hold(SELECT | B) == Bit(PORT3DS_FUNCTION_CROUCH));
    CHECK(player.Hold(B) == 0 && player.Hold(0) == 0);
    // Pressed after the other button it stays a tap.
    CHECK(player.Hold(L) == Bit(PORT3DS_FUNCTION_ALT_FIRE));
    CHECK(player.Hold(L | SELECT) == Bit(PORT3DS_FUNCTION_ALT_FIRE));
    CHECK(player.Hold(L) == (Bit(PORT3DS_FUNCTION_ALT_FIRE) | Bit(PORT3DS_FUNCTION_CAMERA)));
    CHECK(player.Hold(0) == 0);

    // A button without a combination keeps its function, and Select its tap.
    CHECK(player.Hold(SELECT) == 0 && player.Hold(SELECT | Y) == Bit(PORT3DS_FUNCTION_ENTER_EXIT));
    CHECK(player.Hold(Y) == (Bit(PORT3DS_FUNCTION_ENTER_EXIT) | Bit(PORT3DS_FUNCTION_CAMERA)));

    // Several combinations of one Select press act together.
    CHECK(player.Hold(0) == 0 && player.Hold(SELECT | L) == Bit(PORT3DS_FUNCTION_JUMP));
    CHECK(player.Hold(SELECT | L | R) == (Bit(PORT3DS_FUNCTION_JUMP) | Bit(PORT3DS_FUNCTION_LOOK_BEHIND)));
    CHECK(player.Hold(SELECT | R) == Bit(PORT3DS_FUNCTION_LOOK_BEHIND) && player.Hold(0) == 0);

    // The combinations of the diagnostic pages run no function, not even one that a map gives them.
    // A build without the pages has them free for the player.
    for (int assigned = 0; assigned < 2; assigned++) {
        Player pages;
        const unsigned pairs[2] = {SELECT | LEFT, SELECT | RIGHT};
        const unsigned alone[2] = {Bit(PORT3DS_FUNCTION_NO), Bit(PORT3DS_FUNCTION_YES)};
        const unsigned action[2] = {PORT3DS_ACTION_SCREEN_LOG, PORT3DS_ACTION_SCREEN_PAGE};
        for (int i = 0; i < 2; i++) {
            if (assigned)
                pages.map.sets[FOOT].inputs[PORT3DS_FUNCTION_FIRE + i] = (unsigned short)pairs[i];
            const unsigned free = assigned ? Bit(PORT3DS_FUNCTION_FIRE + i) : alone[i];
            CHECK(pages.Press(pairs[i]) == (PORT3DS_SCREEN_COMBINATIONS ? 0 : free));
            CHECK(pages.actions == (PORT3DS_SCREEN_COMBINATIONS ? action[i] : 0));
        }
        CHECK(Port3dsControlMapValid(pages.map));
        pages.Hold(0);
        CHECK(pages.Hold(0) == 0 && pages.actions == 0);
    }
}

static void CheckOverlap()
{
    // A+B fires and A+X crouches: the one completed first wins until released.
    Player player;
    CHECK(Assign(&player.map, FOOT, PORT3DS_FUNCTION_FIRE, A | B));
    CHECK(Assign(&player.map, FOOT, PORT3DS_FUNCTION_CROUCH, A | X));
    const unsigned fire = Bit(PORT3DS_FUNCTION_FIRE), crouch = Bit(PORT3DS_FUNCTION_CROUCH);
    const unsigned jump = Bit(PORT3DS_FUNCTION_JUMP), sprint = Bit(PORT3DS_FUNCTION_SPRINT);
    CHECK(player.Hold(A) == sprint && player.Hold(A | B) == fire);
    CHECK(player.Hold(A | B | X) == (fire | jump));
    CHECK(player.Hold(A | X) == jump && player.Hold(A) == 0);
    CHECK(player.Hold(A | X) == crouch);
    CHECK(player.Hold(A | X | B) == crouch && player.Hold(A | B) == 0);
    CHECK(player.Hold(0) == 0);
    // Completed on one frame, one of them acts and the other button acts alone.
    CHECK(player.Hold(A | B | X) == (fire | jump) && player.Hold(0) == 0);

    // Select comes before a combination of the same button without it.
    CHECK(Assign(&player.map, FOOT, PORT3DS_FUNCTION_AIM, SELECT | A));
    CHECK(player.Hold(SELECT) == 0 && player.Hold(SELECT | A) == Bit(PORT3DS_FUNCTION_AIM));
    CHECK(player.Hold(SELECT | A | B) == Bit(PORT3DS_FUNCTION_AIM));
    CHECK(player.Hold(A | B) == 0 && player.Hold(0) == 0);
}

static void CheckChallenge()
{
    // A challenge reads the D-Pad itself, whatever its buttons and pairs run.
    Player player;
    CHECK(Assign(&player.map, FOOT, PORT3DS_FUNCTION_FIRE, UP | RIGHT));
    CHECK(Assign(&player.map, FOOT, PORT3DS_FUNCTION_JUMP, UP));
    CHECK(Assign(&player.map, FOOT, PORT3DS_FUNCTION_AIM, A | DOWN));
    CHECK(player.Press(UP | RIGHT) == Bit(PORT3DS_FUNCTION_FIRE) && player.dpad == 0);
    player.Hold(0);
    player.dpadTaken = true;
    CHECK(player.Hold(UP) == 0 && player.dpad == UP);
    CHECK(player.Hold(UP | RIGHT) == 0 && player.dpad == (UP | RIGHT));
    CHECK(player.Hold(A | DOWN) == Bit(PORT3DS_FUNCTION_SPRINT) && player.dpad == DOWN);
    CHECK(player.Hold(0) == 0 && player.dpad == 0);
    player.Hold(SELECT);
    CHECK(player.Hold(SELECT | UP) == Bit(PORT3DS_FUNCTION_WALK) && player.dpad == 0);
}

static void CheckHeldAcrossChange()
{
    // Same assignment in both sets: getting in and out changes nothing.
    // A function that one of them does not list stops there, and waits for a new press.
    for (int i = 0; i < PORT3DS_FUNCTION_LOOK_BACK; i++) {
        const unsigned input = Port3dsDefaultControlMap().sets[FOOT].inputs[i];
        Player player;
        if (input == SELECT) {
            CHECK(player.Hold(SELECT) == 0);
            player.set = VEHICLE;
            CHECK(player.Hold(SELECT) == 0 && player.Hold(0) == Bit(i));
            continue;
        }
        const unsigned both = Runs(FOOT, i) & Runs(VEHICLE, i);
        CHECK(player.Hold(input) == Runs(FOOT, i));
        player.set = VEHICLE;
        CHECK(player.Hold(input) == both && player.Hold(input) == both && (both || player.actions == 0));
        player.set = FOOT;
        CHECK(player.Hold(input) == both && player.Hold(0) == 0);
        CHECK(player.Hold(input) == Runs(FOOT, i) && player.Hold(0) == 0);
    }

    Player player;
    CHECK(Assign(&player.map, VEHICLE, PORT3DS_FUNCTION_SPRINT, R));
    CHECK(Assign(&player.map, VEHICLE, PORT3DS_FUNCTION_CAMERA, X | Y));
    CHECK(Assign(&player.map, VEHICLE, PORT3DS_FUNCTION_CROUCH, SELECT));
    CHECK(Assign(&player.map, FOOT, PORT3DS_FUNCTION_FIRE, L | R));

    // R aims on foot, so it neither accelerates nor aims until it is pressed anew.
    CHECK(player.Hold(R) == Bit(PORT3DS_FUNCTION_AIM));
    player.set = VEHICLE;
    CHECK(player.Hold(R) == 0 && player.Hold(R) == 0);
    CHECK(player.Hold(R | B) == Bit(PORT3DS_FUNCTION_FIRE));
    CHECK(player.Hold(0) == 0 && player.Hold(R) == Bit(PORT3DS_FUNCTION_SPRINT));
    // The same way out, and a press on the very frame of the change belongs to the new set.
    player.set = FOOT;
    CHECK(player.Hold(R | X) == Bit(PORT3DS_FUNCTION_JUMP) && player.Hold(0) == 0);

    // A combination of one set ends with the set and holds its buttons back.
    CHECK(player.Hold(L | R) == Bit(PORT3DS_FUNCTION_FIRE));
    player.set = VEHICLE;
    CHECK(player.Hold(L | R) == 0 && player.Hold(R) == 0 && player.Hold(0) == 0);
    // Two buttons held on entering do not complete a combination of the other set.
    player.set = FOOT;
    CHECK(player.Hold(X | Y) == (Bit(PORT3DS_FUNCTION_JUMP) | Bit(PORT3DS_FUNCTION_ENTER_EXIT)));
    player.set = VEHICLE;
    CHECK(player.Hold(X | Y) == (Bit(PORT3DS_FUNCTION_JUMP) | Bit(PORT3DS_FUNCTION_ENTER_EXIT)));
    CHECK(player.Hold(X) == Bit(PORT3DS_FUNCTION_JUMP));
    CHECK(player.Hold(X | Y) == Bit(PORT3DS_FUNCTION_CAMERA) && player.Hold(0) == 0);

    // Select held on entering does not tap the function it has there.
    player.set = FOOT;
    CHECK(player.Hold(0) == 0 && player.Hold(SELECT) == 0);
    player.set = VEHICLE;
    CHECK(player.Hold(SELECT) == 0 && player.Hold(0) == 0);
    player.set = FOOT;
    CHECK(player.Hold(SELECT) == 0);
    player.set = VEHICLE;
    CHECK(player.Hold(0) == 0);
    CHECK(player.Press(SELECT) == Bit(PORT3DS_FUNCTION_CROUCH));
}

static void CheckMenuSides(const Port3dsControlMap &map)
{
    for (int i = 0; i < PORT3DS_FUNCTION_LOOK_BACK; i++) {
        // Select acts on release, which the tests above cover.
        const unsigned input = map.sets[FOOT].inputs[i];
        if (input == SELECT)
            continue;
        // Held since before the menu opened: inert there, then working again in play.
        Player player(map);
        const unsigned runs = Runs(FOOT, i);
        CHECK(player.Hold(0) == 0 && player.Hold(input) == runs);
        player.inMenu = true;
        CHECK(player.Hold(input) == 0 && player.Hold(input) == 0 && player.remap.resumed == 0);
        player.inMenu = false;
        CHECK(player.Hold(input) == runs && player.remap.resumed == runs);
        CHECK(player.Hold(input) == runs && player.remap.resumed == 0);

        // Released and pressed again in the menu, a single button is a press of the menu.
        player.inMenu = true;
        CHECK(player.Hold(input) == 0 && player.Hold(0) == 0);
        const unsigned inMenu = player.Hold(input);
        CHECK(Port3dsInputCombination(input) || inMenu != 0 || !runs);
        CHECK(player.Hold(input) == inMenu);

        // In play it waits for its release, unless no menu uses the button.
        const bool passes = input == L || input == R || input == (SELECT | L) || input == (SELECT | R) ||
                            input == (SELECT | UP) || input == (SELECT | DOWN);
        const unsigned passed = passes ? runs : 0;
        player.inMenu = false;
        CHECK(player.Hold(input) == passed && player.remap.resumed == 0);
        CHECK(player.Hold(input) == passed);
        // A menu opened and closed meanwhile does not bring it back.
        player.inMenu = true;
        CHECK(player.Hold(input) == 0);
        player.inMenu = false;
        CHECK(player.Hold(input) == passed && player.Hold(0) == 0 && player.Hold(input) == runs);

        // First pressed after the menu closed, it acts at once.
        player.inMenu = true;
        CHECK(player.Hold(0) == 0);
        player.inMenu = false;
        CHECK(player.Hold(input) == runs && player.remap.resumed == 0);
    }

    // Each button keeps its own side while several are down.
    Player player(map);
    const unsigned sprint = player.Press(A), aim = player.Press(R);
    CHECK(player.Hold(A) == sprint);
    player.inMenu = true;
    CHECK(player.Hold(A) == 0);
    CHECK(player.Hold(A | B | R) == (Bit(PORT3DS_FUNCTION_FIRE) | Bit(PORT3DS_FUNCTION_AIM)));
    player.inMenu = false;
    CHECK(player.Hold(A | B | R) == (sprint | aim) && player.remap.resumed == sprint);
}

static void CheckMenuPresses()
{
    CheckMenuSides(Port3dsDefaultControlMap());
    Port3dsControlMap map = Port3dsDefaultControlMap();
    CHECK(Assign(&map, FOOT, PORT3DS_FUNCTION_SPRINT, B));
    CHECK(Assign(&map, FOOT, PORT3DS_FUNCTION_ALT_FIRE, R));
    CHECK(Assign(&map, FOOT, PORT3DS_FUNCTION_WALK, X));
    CHECK(Assign(&map, FOOT, PORT3DS_FUNCTION_CROUCH, X | Y));
    CHECK(Assign(&map, FOOT, PORT3DS_FUNCTION_LOOK_BEHIND, ZL | ZR));
    CheckMenuSides(map);

    // A menu knows the default layout only, so both buttons of a pair act there alone.
    Player player(map);
    player.inMenu = true;
    CHECK(player.Hold(0) == 0);
    CHECK(player.Hold(X | Y) == (Bit(PORT3DS_FUNCTION_JUMP) | Bit(PORT3DS_FUNCTION_ENTER_EXIT)));
    player.inMenu = false;
    CHECK(player.Hold(X | Y) == 0 && player.Hold(Y) == 0);
    CHECK(player.Hold(X | Y) == Bit(PORT3DS_FUNCTION_CROUCH));
    // One button of the pair released in the menu ends it.
    player.inMenu = true;
    CHECK(player.Hold(X | Y) == 0 && player.Hold(X) == 0);
    player.inMenu = false;
    CHECK(player.Hold(X) == 0 && player.Hold(0) == 0 && player.Hold(X) == Bit(PORT3DS_FUNCTION_WALK));

    // An input that was given another function in the menu waits for its release.
    Player changed;
    CHECK(changed.Hold(R) == Bit(PORT3DS_FUNCTION_AIM));
    changed.inMenu = true;
    CHECK(changed.Hold(R) == 0);
    changed.map = map;
    changed.inMenu = false;
    CHECK(changed.Hold(R) == 0 && changed.remap.resumed == 0 && changed.Hold(0) == 0);
    CHECK(changed.Hold(R) == Bit(PORT3DS_FUNCTION_ALT_FIRE));
}

static Port3dsStickConfig Config(int sensitivity, int deadzone, int curve)
{
    Port3dsStickConfig cfg;
    cfg.sensitivityPct = sensitivity;
    cfg.deadzonePct = deadzone;
    cfg.curveMode = curve;
    return cfg;
}

static Port3dsMappedState Route(const Port3dsControlMap &map, int cx, int cy, int sx, int sy,
                                const Port3dsStickConfig &circle, const Port3dsStickConfig &cstick,
                                int set = PORT3DS_SET_ON_FOOT)
{
    const Port3dsInputState input = {0, cx, cy, sx, sy};
    Port3dsMappedState state = {};
    Port3dsRouteSticks(input, map, set, circle, cstick, &state);
    return state;
}

static void CheckDefaultRouting()
{
    // Default routing reproduces the direct mapping exactly for all tuning values.
    const int sensitivities[] = {25, 100, 200};
    for (int s = 0; s < 3; s++) {
        for (int curve = 0; curve < PORT_3DS_STICK_CURVE_COUNT; curve++) {
            const Port3dsStickConfig circle = Config(sensitivities[s], 10, curve);
            const Port3dsStickConfig cstick = Config(sensitivities[2 - s], 5 + s * 15, curve);
            Port3dsCStickConfig cstickCfg;
            cstickCfg.sensitivityPct = PORT_3DS_CSTICK_SENS_DEFAULT;
            cstickCfg.deadzonePct = cstick.deadzonePct;
            for (int x = -160; x <= 160; x += 20) {
                for (int y = -160; y <= 160; y += 20) {
                    const Port3dsInputState input = {0, x, y, y, x};
                    Port3dsMappedState direct;
                    Port3dsMapInput(input, &direct, &cstickCfg, &circle, curve);
                    const Port3dsMappedState routed =
                        Route(Port3dsDefaultControlMap(), x, y, y, x, circle, cstick);
                    CHECK(direct.leftX == routed.leftX && direct.leftY == routed.leftY);
                    CHECK(direct.rightX == routed.rightX && direct.rightY == routed.rightY);
                }
            }
        }
    }
}

static void CheckAxisInvariants()
{
    const Port3dsStickConfig cfg = Config(100, 10, 0);
    int maps = 0;
    for (int code = 0; code < 256; code++) {
        Port3dsControlMap map = Port3dsDefaultControlMap();
        for (int axis = 0; axis < PORT3DS_AXES; axis++)
            map.axes[axis] = (unsigned char)((code >> (axis * 2)) & 3);
        if (!Port3dsControlMapValid(map))
            continue;
        maps++;
        for (int flags = 0; flags < 16; flags++) {
            for (int axis = 0; axis < PORT3DS_AXES; axis++)
                map.inverted[axis] = (flags >> axis) & 1 ? PORT3DS_ALL_SETS : 0;
            // Each source moves exactly one game axis, in opposite directions.
            for (int source = 0; source < PORT3DS_AXES; source++) {
                int raw[4] = {0, 0, 0, 0};
                raw[source] = 120;
                const Port3dsMappedState up = Route(map, raw[0], raw[1], raw[2], raw[3], cfg, cfg);
                raw[source] = -120;
                const Port3dsMappedState down = Route(map, raw[0], raw[1], raw[2], raw[3], cfg, cfg);
                const int first[4] = {up.leftX, up.leftY, up.rightX, up.rightY};
                const int second[4] = {down.leftX, down.leftY, down.rightX, down.rightY};
                for (int axis = 0; axis < PORT3DS_AXES; axis++) {
                    if (map.axes[axis] == source)
                        CHECK(first[axis] != 0 && first[axis] == -second[axis]);
                    else
                        CHECK(first[axis] == 0 && second[axis] == 0);
                }
            }
        }
    }
    CHECK(maps == 24);
}

static void CheckPresetsAndInversion()
{
    Port3dsControlMap map = Port3dsDefaultControlMap();
    map.inverted[PORT3DS_AXIS_CAMERA_Y] = PORT3DS_ALL_SETS;
    Port3dsSetStickPreset(&map, PORT3DS_STICKS_SWAPPED);
    CHECK(Port3dsControlMapValid(map) && Port3dsGetStickPreset(map) == PORT3DS_STICKS_SWAPPED);
    CHECK(map.inverted[PORT3DS_AXIS_CAMERA_Y] == PORT3DS_ALL_SETS);

    const Port3dsStickConfig cfg = Config(100, 10, 0);
    const Port3dsMappedState plain = Route(Port3dsDefaultControlMap(), 0, 0, 90, 60, cfg, cfg);
    const Port3dsMappedState state = Route(map, 90, 60, 0, 0, cfg, cfg);
    CHECK(state.leftX == 0 && state.leftY == 0);
    CHECK(state.rightX == plain.rightX && state.rightY == -plain.rightY);

    // Sensitivity shapes movement but leaves camera axes at full range.
    const Port3dsStickConfig slow = Config(25, 10, 0);
    CHECK(Route(map, 90, 0, 0, 0, slow, cfg).rightX == plain.rightX ||
          Route(map, 90, 0, 0, 0, slow, cfg).rightX == Route(map, 90, 0, 0, 0, cfg, cfg).rightX);
    CHECK(Route(map, 0, 0, 70, 0, cfg, slow).leftX < Route(map, 0, 0, 70, 0, cfg, cfg).leftX);

    CHECK(strcmp(Port3dsAxisDirectionName(map, PORT3DS_SET_ON_FOOT, PORT3DS_AXIS_CAMERA_Y, true), "Circle Pad Up") == 0);
    CHECK(strcmp(Port3dsAxisDirectionName(map, PORT3DS_SET_ON_FOOT, PORT3DS_AXIS_MOVE_X, true), "C-Stick Right") == 0);

    CHECK(Port3dsAssignAxis(&map, PORT3DS_AXIS_MOVE_X, PORT3DS_SOURCE_CIRCLE_X) == PORT3DS_AXIS_CAMERA_X);
    CHECK(Port3dsGetStickPreset(map) == PORT3DS_STICKS_CUSTOM);
}

static void CheckInversionPerSet()
{
    static const char *const kNames[] = {"OFF", "ON FOOT", "IN VEHICLE", "BOTH"};
    const Port3dsStickConfig cfg = Config(100, 10, 0);
    const Port3dsMappedState plain = Route(Port3dsDefaultControlMap(), 50, 40, 90, 60, cfg, cfg);
    for (int axis = 0; axis < PORT3DS_AXES; axis++) {
        const bool camera = axis >= PORT3DS_AXIS_CAMERA_X;
        Port3dsControlMap map = Port3dsDefaultControlMap();
        const int values = camera ? 4 : 2;
        for (int value = 0; value < values; value++) {
            const bool onFoot = camera ? (value & 1) != 0 : value != 0;
            const bool inVehicle = camera ? (value & 2) != 0 : value != 0;
            CHECK(Port3dsControlMapValid(map));
            CHECK(strcmp(Port3dsInversionName(map, axis), camera ? kNames[value] : value ? "ON" : "OFF") == 0);
            CHECK(Port3dsAxisInverted(map, PORT3DS_SET_ON_FOOT, axis) == onFoot);
            CHECK(Port3dsAxisInverted(map, PORT3DS_SET_IN_VEHICLE, axis) == inVehicle);

            // The same stick position turns only in the sets that invert the axis.
            for (int set = 0; set < PORT3DS_SETS; set++) {
                const Port3dsMappedState state = Route(map, 50, 40, 90, 60, cfg, cfg, set);
                const int now[4] = {state.leftX, state.leftY, state.rightX, state.rightY};
                const int before[4] = {plain.leftX, plain.leftY, plain.rightX, plain.rightY};
                const bool inverted = set == PORT3DS_SET_ON_FOOT ? onFoot : inVehicle;
                for (int i = 0; i < PORT3DS_AXES; i++)
                    CHECK(before[i] != 0 && now[i] == (i == axis && inverted ? -before[i] : before[i]));
            }
            CHECK((strcmp(Port3dsAxisDirectionName(map, PORT3DS_SET_ON_FOOT, axis, true),
                          Port3dsAxisDirectionName(map, PORT3DS_SET_IN_VEHICLE, axis, true)) == 0) ==
                  (onFoot == inVehicle));

            // Every value survives storage.
            char text[PORT3DS_CONTROL_MAP_TEXT];
            Port3dsControlMap read;
            CHECK(Port3dsEncodeControlMap(map, text, sizeof(text)) && Port3dsDecodeControlMap(text, &read));
            CHECK(memcmp(&map, &read, sizeof(map)) == 0);

            Port3dsControlMap back = map;
            Port3dsCycleInversion(&back, axis, 1);
            Port3dsCycleInversion(&back, axis, -1);
            CHECK(memcmp(&map, &back, sizeof(map)) == 0);
            Port3dsCycleInversion(&map, axis, 1);
        }
        CHECK(map.inverted[axis] == 0);
    }

    // A movement axis has one value for both sets.
    Port3dsControlMap map = Port3dsDefaultControlMap();
    map.inverted[PORT3DS_AXIS_MOVE_X] = 1 << PORT3DS_SET_ON_FOOT;
    CHECK(!Port3dsControlMapValid(map));
    map.inverted[PORT3DS_AXIS_MOVE_X] = 0;
    map.inverted[PORT3DS_AXIS_CAMERA_X] = PORT3DS_ALL_SETS + 1;
    CHECK(!Port3dsControlMapValid(map));
}

static void CheckAxisCycle()
{
    // Four steps visit every source once and restore the starting map.
    Port3dsControlMap map = Port3dsDefaultControlMap();
    Port3dsAxisCycle cycle = {};
    unsigned visited = 0;
    for (int i = 0; i < PORT3DS_AXES; i++) {
        Port3dsCycleAxis(&cycle, &map, PORT3DS_AXIS_MOVE_Y, 1);
        CHECK(Port3dsControlMapValid(map));
        visited |= 1u << map.axes[PORT3DS_AXIS_MOVE_Y];
    }
    CHECK(visited == 15u && Same(map, Port3dsDefaultControlMap()));
    Port3dsCycleAxis(&cycle, &map, PORT3DS_AXIS_MOVE_Y, 1);
    Port3dsCycleAxis(&cycle, &map, PORT3DS_AXIS_MOVE_Y, -1);
    CHECK(Same(map, Port3dsDefaultControlMap()));

    // A map changed elsewhere becomes the new starting point.
    Port3dsSetStickPreset(&map, PORT3DS_STICKS_SWAPPED);
    const Port3dsControlMap swapped = map;
    for (int i = 0; i < PORT3DS_AXES; i++)
        Port3dsCycleAxis(&cycle, &map, PORT3DS_AXIS_MOVE_Y, -1);
    CHECK(Same(map, swapped));
}

static void CheckImport()
{
    Port3dsControlMap map = Port3dsDefaultControlMap();
    const bool none[6] = {false, false, false, false, false, false};
    Port3dsImportStickInversions(&map, none);
    CHECK(Same(map, Port3dsDefaultControlMap()));

    // The X inversion belongs to the stick, so it follows the swap to game Y.
    const bool flags[6] = {true, false, false, true, true, false};
    Port3dsImportStickInversions(&map, flags);
    CHECK(Port3dsControlMapValid(map));
    CHECK(map.axes[PORT3DS_AXIS_MOVE_X] == PORT3DS_SOURCE_CIRCLE_Y);
    CHECK(map.axes[PORT3DS_AXIS_MOVE_Y] == PORT3DS_SOURCE_CIRCLE_X);
    CHECK(map.inverted[PORT3DS_AXIS_MOVE_X] == 0 && map.inverted[PORT3DS_AXIS_MOVE_Y] == PORT3DS_ALL_SETS);
    CHECK(map.axes[PORT3DS_AXIS_CAMERA_Y] == PORT3DS_SOURCE_CSTICK_Y);
    CHECK(map.inverted[PORT3DS_AXIS_CAMERA_X] == 0 && map.inverted[PORT3DS_AXIS_CAMERA_Y] == PORT3DS_ALL_SETS);
}

static void CheckText()
{
    char text[PORT3DS_CONTROL_MAP_TEXT];
    Port3dsControlMap read;
#define PAD_SET "B-A-K-L-O-P-J-I-C-CJCIG-E-H-F-CGCH"
#define DEFAULT_SET PAD_SET "------"
    CHECK(Port3dsEncodeControlMap(Port3dsDefaultControlMap(), text, sizeof(text)));
    CHECK(strcmp(text, "3:" DEFAULT_SET ":" DEFAULT_SET ":0123:0000") == 0);
    CHECK(strlen(text) + 1 == sizeof(text));
    CHECK(!Port3dsEncodeControlMap(Port3dsDefaultControlMap(), text, sizeof(text) - 1));

    Port3dsControlMap map = Port3dsDefaultControlMap();
    Assign(&map, FOOT, PORT3DS_FUNCTION_FIRE, X | Y);
    Assign(&map, VEHICLE, PORT3DS_FUNCTION_AIM, SELECT | UP);
    Port3dsSetStickPreset(&map, PORT3DS_STICKS_SWAPPED);
    map.inverted[PORT3DS_AXIS_MOVE_Y] = PORT3DS_ALL_SETS;
    CHECK(Port3dsEncodeControlMap(map, text, sizeof(text)));
    CHECK(strcmp(text,
                 "3:KLA-K-L-O-P-J-I-C-CJCIG-E-H-F-CGCH------:B-A-K-L-O-P-J-CGC-CJCIG-E-H-F---CH------:2301:0300") == 0);
    CHECK(Port3dsDecodeControlMap(text, &read) && Same(map, read));

    // Random maps survive the round trip.
    unsigned seed = 7;
    for (int i = 0; i < 2000; i++) {
        seed = seed * 1103515245u + 12345u;
        Assign(&map, (seed >> 24) & 1, (int)((seed >> 12) % PORT3DS_FUNCTIONS),
               singles[(seed >> 8) % 13] | singles[(seed >> 16) % 13]);
        CHECK(Port3dsEncodeControlMap(map, text, sizeof(text)));
        CHECK(Port3dsDecodeControlMap(text, &read) && Same(map, read));
    }

    // A combination of the diagnostic pages that another build assigned is read and written back.
    const char pages[] = "3:CFA-K-L-O-P-J-I-C-CJCIG-E-H-F-CGCH------:" PAD_SET "CE----:0123:0000";
    CHECK(Port3dsDecodeControlMap(pages, &read));
    CHECK(read.sets[FOOT].inputs[PORT3DS_FUNCTION_FIRE] == (SELECT | LEFT));
    CHECK(read.sets[VEHICLE].inputs[PORT3DS_FUNCTION_LOOK_BACK] == (SELECT | RIGHT));
    CHECK(Port3dsEncodeControlMap(read, text, sizeof(text)) && strcmp(text, pages) == 0);
    CHECK(Assign(&read, FOOT, PORT3DS_FUNCTION_FIRE, B) && read.sets[FOOT].inputs[PORT3DS_FUNCTION_FIRE] == B);

    const char *invalid[] = {
        "",
        "2",
        "2:",
        "4:" DEFAULT_SET ":" DEFAULT_SET ":0123:0000",
        // Each version has its own number of functions.
        "2:" DEFAULT_SET ":" DEFAULT_SET ":0123:0000",
        "3:" PAD_SET ":" PAD_SET ":0123:0000",
        "3:" DEFAULT_SET ":" DEFAULT_SET ":0123:000",
        "3:" DEFAULT_SET ":" DEFAULT_SET ":0123:00000",
        "3:" DEFAULT_SET ":" DEFAULT_SET ":0122:0000",
        // An unknown inversion, and a movement axis inverted in one set alone.
        "3:" DEFAULT_SET ":" DEFAULT_SET ":0123:0004",
        "3:" DEFAULT_SET ":" DEFAULT_SET ":0123:1000",
        "3:" DEFAULT_SET ":" DEFAULT_SET ":0123:0200",
        "3:" DEFAULT_SET "-" DEFAULT_SET ":0123:0000",
        "3:" DEFAULT_SET ":" DEFAULT_SET "-0123:0000",
        // Two functions on one button, in the old and in the new part.
        "3:A-A-K-L-O-P-J-I-C-CJCIG-E-H-F-CGCH------:" DEFAULT_SET ":0123:0000",
        "3:" DEFAULT_SET ":" PAD_SET "KLKL--:0123:0000",
        // Start, an unknown button, and characters out of order.
        "3:D-A-K-L-O-P-J-I-C-CJCIG-E-H-F-CGCH------:" DEFAULT_SET ":0123:0000",
        "3:M-A-K-L-O-P-J-I-C-CJCIG-E-H-F-CGCH------:" DEFAULT_SET ":0123:0000",
        "3:LKA-K-L-O-P-J-I-C-CJCIG-E-H-F-CGCH------:" DEFAULT_SET ":0123:0000",
        "3:-BA-K-L-O-P-J-I-C-CJCIG-E-H-F-CGCH------:" DEFAULT_SET ":0123:0000",
        "3:BBA-K-L-O-P-J-I-C-CJCIG-E-H-F-CGCH------:" DEFAULT_SET ":0123:0000",
        "3:b-A-K-L-O-P-J-I-C-CJCIG-E-H-F-CGCH------:" DEFAULT_SET ":0123:0000",
        "1",
        "1:ABCDEFGHIJKLMNOPQ:0123:000",
        "1:ABCDEFGHIJKLMNOPQ:0123:00000",
        "1:AACDEFGHIJKLMNOPQ:0123:0000",
        "1:ABCDEFGHIJKLMNOPR:0123:0000",
        "1:abcdefghijklmnopq:0123:0000",
        "1:ABCDEFGHIJKLMNOPQ:0122:0000",
        "1:ABCDEFGHIJKLMNOPQ:0124:0000",
        "1:ABCDEFGHIJKLMNOPQ:0123:0002",
        "1:ABCDEFGHIJKLMNOPQ-0123:0000",
        "1:ABCDEFGHIJKLMNOPQ:0123-0000",
    };
    for (unsigned i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
        read = map;
        CHECK(!Port3dsDecodeControlMap(invalid[i], &read));
        CHECK(Same(read, Port3dsDefaultControlMap()));
    }
    CHECK(!Port3dsDecodeControlMap(NULL, &read));

    map.axes[0] = map.axes[1];
    CHECK(!Port3dsControlMapValid(map) && !Port3dsEncodeControlMap(map, text, sizeof(text)));
}

static void CheckOldText()
{
    // Version 2 named every input but had no look back and no shooting to a side.
    Port3dsControlMap stored;
    CHECK(Port3dsDecodeControlMap("2:" PAD_SET ":" PAD_SET ":0123:0000", &stored));
    CHECK(Same(stored, Port3dsDefaultControlMap()));
    CHECK(Port3dsDecodeControlMap("2:KLA-K-L-O-P-J-I-C-CJCIG-E-H-F-CGCH:B-A-K-L-O-P-J-CGC-CJCIG-E-H-F---CH:2301:0300",
                                  &stored));
    CHECK(stored.sets[FOOT].inputs[PORT3DS_FUNCTION_FIRE] == (X | Y));
    CHECK(stored.sets[VEHICLE].inputs[PORT3DS_FUNCTION_AIM] == (SELECT | UP));
    CHECK(stored.sets[VEHICLE].inputs[PORT3DS_FUNCTION_LOOK_BACK] == 0);
    CHECK(Port3dsAxisInverted(stored, FOOT, PORT3DS_AXIS_MOVE_Y));

    // The default of version 1, then crouch and camera exchanged with swapped sticks.
    Port3dsControlMap read;
    CHECK(Port3dsDecodeControlMap("1:ABCDEFGHIJKLMNOPQ:0123:0000", &read));
    CHECK(Same(read, Port3dsDefaultControlMap()));

    CHECK(Port3dsDecodeControlMap("1:ABCDEFGHJIKLMNOPQ:2301:0100", &read));
    Port3dsControlMap expected = Port3dsDefaultControlMap();
    for (int set = 0; set < PORT3DS_SETS; set++)
        CHECK(Assign(&expected, set, PORT3DS_FUNCTION_CROUCH, SELECT));
    Port3dsSetStickPreset(&expected, PORT3DS_STICKS_SWAPPED);
    expected.inverted[PORT3DS_AXIS_MOVE_Y] = PORT3DS_ALL_SETS;
    CHECK(Same(read, expected));

    // One stored camera inversion counts for both sets, and there was no other value.
    CHECK(Port3dsDecodeControlMap("1:ABCDEFGHIJKLMNOPQ:0123:0001", &read));
    CHECK(Port3dsAxisInverted(read, FOOT, PORT3DS_AXIS_CAMERA_Y));
    CHECK(Port3dsAxisInverted(read, VEHICLE, PORT3DS_AXIS_CAMERA_Y));
    CHECK(!Port3dsAxisInverted(read, FOOT, PORT3DS_AXIS_CAMERA_X));
    CHECK(!Port3dsDecodeControlMap("1:ABCDEFGHIJKLMNOPQ:0123:0002", &read));

    // A button on a function that one set does not list is kept there unlisted.
    CHECK(Port3dsDecodeControlMap("1:PBCDEFGHIJKLMNOAQ:0123:0000", &read));
    CHECK(read.sets[VEHICLE].inputs[PORT3DS_FUNCTION_WALK] == B && Port3dsInputHolder(read, VEHICLE, B) == -1);
    CHECK(read.sets[FOOT].inputs[PORT3DS_FUNCTION_WALK] == B &&
          Port3dsInputHolder(read, FOOT, B) == PORT3DS_FUNCTION_WALK);
}

static Port3dsCaptureResult Gather(const unsigned *frames, int count, unsigned *input)
{
    Port3dsCaptureState capture = {};
    Port3dsCaptureBegin(&capture);
    // The button that opened the capture is ignored until released.
    Port3dsCaptureFeed(&capture, A);
    CHECK(Port3dsCaptureTake(&capture, input) == PORT3DS_CAPTURE_WAITING && *input == 0);
    Port3dsCaptureFeed(&capture, 0);
    for (int i = 0; i < count; i++) {
        CHECK(Port3dsCaptureTake(&capture, input) == PORT3DS_CAPTURE_WAITING);
        Port3dsCaptureFeed(&capture, frames[i]);
    }
    const Port3dsCaptureResult result = Port3dsCaptureTake(&capture, input);
    CHECK(capture.active == (result == PORT3DS_CAPTURE_WAITING || result == PORT3DS_CAPTURE_TOO_MANY ||
                             result == PORT3DS_CAPTURE_RESERVED));
    return result;
}

static void CheckCapture()
{
    unsigned input = 1;
    Port3dsCaptureState capture = {};
    CHECK(Port3dsCaptureTake(&capture, &input) == PORT3DS_CAPTURE_IDLE);

    // Every button, and every pair in each order of press and release.
    for (int i = 0; i < 13; i++) {
        const unsigned one[] = {singles[i], singles[i], 0};
        CHECK(Gather(one, 2, &input) == PORT3DS_CAPTURE_WAITING && input == singles[i]);
        CHECK(Gather(one, 3, &input) == PORT3DS_CAPTURE_INPUT && input == singles[i]);
        for (int j = 0; j < 13; j++) {
            if (i == j)
                continue;
            const unsigned both = singles[i] | singles[j];
            const Port3dsCaptureResult expected =
                Port3dsInputReserved(both) ? PORT3DS_CAPTURE_RESERVED : PORT3DS_CAPTURE_INPUT;
            const unsigned firstOut[] = {singles[i], both, singles[j], 0};
            const unsigned lastOut[] = {singles[i], both, singles[i], 0};
            const unsigned atOnce[] = {both, 0};
            CHECK(Gather(firstOut, 3, &input) == PORT3DS_CAPTURE_WAITING);
            CHECK(Gather(firstOut, 4, &input) == expected && input == both);
            CHECK(Gather(lastOut, 4, &input) == expected && input == both);
            CHECK(Gather(atOnce, 2, &input) == expected && input == both);
        }
    }

    // Three buttons are refused, also when they were never down at one time.
    const unsigned three[] = {X, X | Y, X | Y | A, 0};
    CHECK(Gather(three, 4, &input) == PORT3DS_CAPTURE_TOO_MANY && input == (X | Y | A));
    const unsigned rolled[] = {X, X | Y, Y, Y | A, A, 0};
    CHECK(Gather(rolled, 6, &input) == PORT3DS_CAPTURE_TOO_MANY);

    // A refused press leaves the capture waiting for a new one.
    Port3dsCaptureBegin(&capture);
    const unsigned retry[] = {0, SELECT | LEFT, 0};
    for (int i = 0; i < 3; i++)
        Port3dsCaptureFeed(&capture, retry[i]);
    const Port3dsCaptureResult pages = PORT3DS_SCREEN_COMBINATIONS ? PORT3DS_CAPTURE_RESERVED : PORT3DS_CAPTURE_INPUT;
    CHECK(Port3dsCaptureTake(&capture, &input) == pages && input == (SELECT | LEFT));
    if (!PORT3DS_SCREEN_COMBINATIONS)
        Port3dsCaptureBegin(&capture);
    CHECK(Port3dsCaptureTake(&capture, &input) == PORT3DS_CAPTURE_WAITING && input == 0);
    Port3dsCaptureFeed(&capture, 0);
    Port3dsCaptureFeed(&capture, Y);
    Port3dsCaptureFeed(&capture, Y | X);
    Port3dsCaptureFeed(&capture, 0);
    CHECK(Port3dsCaptureTake(&capture, &input) == PORT3DS_CAPTURE_INPUT && input == (X | Y));
    CHECK(Port3dsCaptureTake(&capture, &input) == PORT3DS_CAPTURE_IDLE);

    // Start cancels at once, alone or added to another button.
    const unsigned start[] = {START}, late[] = {A, A | START};
    CHECK(Gather(start, 1, &input) == PORT3DS_CAPTURE_CANCELLED);
    CHECK(Gather(late, 2, &input) == PORT3DS_CAPTURE_CANCELLED);
}

// Route a fully pushed touch stick with no physical stick deflected.
static Port3dsMappedState RouteTouch(const Port3dsControlMap &map, PortTouchStick stick, int dx, int dy)
{
    int raw[4] = {0, 0, 0, 0};
    int x, y;
    PortTouchStickVector(stick, PortTouchStickCenterX(stick) + dx, PORT_TOUCH_STICK_CENTER_Y + dy, &x, &y);
    const int first = stick == PORT_TOUCH_STICK_LEFT ? 0 : 2;
    PortTouchStickMerge(x, y, &raw[first], &raw[first + 1]);
    const Port3dsStickConfig config = Config(100, 10, PORT_3DS_STICK_CURVE_LINEAR);
    return Route(map, raw[0], raw[1], raw[2], raw[3], config, config);
}

static void CheckTouchStickRouting()
{
    Port3dsControlMap map = Port3dsDefaultControlMap();
    Port3dsMappedState left = RouteTouch(map, PORT_TOUCH_STICK_LEFT, PORT_TOUCH_STICK_TRAVEL, 0);
    Port3dsMappedState right = RouteTouch(map, PORT_TOUCH_STICK_RIGHT, PORT_TOUCH_STICK_TRAVEL, 0);
    CHECK(left.leftX > 0 && left.rightX == 0);
    CHECK(right.rightX > 0 && right.leftX == 0);

    // Swapped sticks give the left touch stick the camera and the right one movement.
    Port3dsSetStickPreset(&map, PORT3DS_STICKS_SWAPPED);
    left = RouteTouch(map, PORT_TOUCH_STICK_LEFT, PORT_TOUCH_STICK_TRAVEL, 0);
    right = RouteTouch(map, PORT_TOUCH_STICK_RIGHT, PORT_TOUCH_STICK_TRAVEL, 0);
    CHECK(left.rightX > 0 && left.leftX == 0);
    CHECK(right.leftX > 0 && right.rightX == 0);

    // Inversion follows the game axis, whichever stick drives it.
    const int cameraUp = RouteTouch(map, PORT_TOUCH_STICK_LEFT, 0, -PORT_TOUCH_STICK_TRAVEL).rightY;
    map.inverted[PORT3DS_AXIS_CAMERA_Y] = PORT3DS_ALL_SETS;
    CHECK(cameraUp != 0);
    CHECK(RouteTouch(map, PORT_TOUCH_STICK_LEFT, 0, -PORT_TOUCH_STICK_TRAVEL).rightY == -cameraUp);
}

int main()
{
    CheckTouchStickRouting();
    CheckDefaults();
    CheckInputs();
    CheckAssign();
    CheckRestore();
    CheckSelectTap();
    CheckLookBackAndShooting();
    CheckSideShots();
    CheckCombinationInPlay();
    CheckSelectCombinations();
    CheckOverlap();
    CheckChallenge();
    CheckHeldAcrossChange();
    CheckMenuPresses();
    CheckDefaultRouting();
    CheckAxisInvariants();
    CheckPresetsAndInversion();
    CheckInversionPerSet();
    CheckAxisCycle();
    CheckImport();
    CheckText();
    CheckOldText();
    CheckCapture();
    if (failures) {
        fprintf(stderr, "control_map_3ds_test: %d failed\n", failures);
        return 1;
    }
    printf("control_map_3ds_test: ok\n");
    return 0;
}
