#include "control_map_3ds.h"
#include "input_3ds.h"
#include "loc_3ds.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "card_struct.inc"

namespace {

Port3dsControlMap gControlMap;

#include "button_state.inc"

}  // namespace

const Port3dsControlMap &PortControlMap()
{
    return gControlMap;
}

int PortControlSet()
{
    return PORT3DS_SET_ON_FOOT;
}

#include "button_card.inc"

namespace {

int failures;
int noted;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);                                       \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

const char *const PAIR_NOTE = "While held, the pair stops ";

// The card of a function's row, with its text whole.
const char *Warning(int set, int function)
{
    static PortControlMapCard card;
    gButtonMapSet = set;
    PortFrontendDescribeControlMap(ButtonRowPosition(set, function), &card);
    CHECK(strlen(card.body) < sizeof(card.body) - 1);
    CHECK(strlen(card.warning) < sizeof(card.warning) - 1);
    return card.warning;
}

// Whether the text names every function that the pair stops, and no other text about pairs when it stops none.
// - moving is the function that leaves its button for the pair
bool TellsWhatStops(const char *text, int set, unsigned pair, int moving)
{
    char note[128];
    size_t length = 0;
    note[0] = '\0';
    for (int bit = 0; bit < PORT3DS_BUTTON_BITS && !(pair & PORT3DS_BUTTON_SELECT); bit++) {
        const int holder = pair & (1u << bit) ? Port3dsInputHolder(gControlMap, set, 1u << bit) : -1;
        if (holder >= 0 && holder != moving)
            length += snprintf(note + length, sizeof(note) - length, "%s%s", length ? " and " : PAIR_NOTE,
                               Port3dsFunctionLabel(set, holder));
    }
    noted += length > 0;
    if (length == 0)
        return strstr(text, PAIR_NOTE) == NULL;
    snprintf(note + length, sizeof(note) - length, ". ");
    return strstr(text, note) != NULL;
}

// Every pair that takes the function of a button says so, while it is chosen, when it is taken, and later.
void TestPairs()
{
    const Port3dsControlMap &standard = Port3dsDefaultControlMap();
    for (int set = 0; set < PORT3DS_SETS; set++) {
        for (int function = 0; function < PORT3DS_FUNCTIONS; function++) {
            if (!Port3dsFunctionListed(set, function))
                continue;
            for (int first = 0; first < PORT3DS_BUTTON_BITS; first++) {
                for (int second = first + 1; second < PORT3DS_BUTTON_BITS; second++) {
                    const unsigned pair = 1u << first | 1u << second;
                    if (!Port3dsInputAssignable(pair) || standard.sets[set].inputs[function] == pair)
                        continue;
                    gControlMap = standard;
                    gButtonNews = BUTTON_NEWS_NONE;
                    gButtonCapture.active = true;
                    gButtonCapture.gathered = pair;
                    CHECK(TellsWhatStops(Warning(set, function), set, pair, function));

                    gButtonCapture.active = false;
                    CHECK(Port3dsAssignInput(&gControlMap, set, function, pair, &gButtonAssigned));
                    gButtonNews = BUTTON_NEWS_ASSIGNED;
                    CHECK(TellsWhatStops(Warning(set, function), set, pair, -1));
                    gButtonNews = BUTTON_NEWS_NONE;
                    CHECK(TellsWhatStops(Warning(set, function), set, pair, -1));
                }
            }
        }
    }
    CHECK(noted > 0);
}

// Single buttons, the fixed Select combinations of the default layout, and the prompt say nothing of pairs.
void TestOthers()
{
    gControlMap = Port3dsDefaultControlMap();
    gButtonNews = BUTTON_NEWS_NONE;
    for (int set = 0; set < PORT3DS_SETS; set++) {
        for (int function = 0; function < PORT3DS_FUNCTIONS; function++) {
            if (!Port3dsFunctionListed(set, function))
                continue;
            CHECK(strstr(Warning(set, function), PAIR_NOTE) == NULL);
            gButtonCapture.active = true;
            gButtonCapture.gathered = 0;
            CHECK(strstr(Warning(set, function), PAIR_NOTE) == NULL);
            gButtonCapture.active = false;
        }
    }
}

}  // namespace

int main()
{
    TestPairs();
    TestOthers();
    if (failures == 0)
        printf("button card: all checks passed\n");
    return failures == 0 ? 0 : 1;
}
