#include "rhythm_hint_3ds.h"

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

// Return whether a hint reads as wanted in the language with this number.
static bool Reads(const char *key, const char *text, int language, const char *want)
{
    char source[400];
    strcpy(source, text);
    const char *hint = PortRhythmHint(key, source, language);
    const bool same = strcmp(hint, want) == 0;
    if (!same)
        fprintf(stderr, "%s: %s\n", key, hint);
    // The text itself is the game's and stays as loaded
    return same && strcmp(source, text) == 0;
}

static void TestTheDanceNamesTheDpadFirst()
{
    const char *const quit = "~k~~VEHICLE_ENTER_EXIT~ Hold to quit.";
    CHECK(Reads("DNC_H1", quit, 0, "D-Pad to dance.~N~~k~~VEHICLE_ENTER_EXIT~ Hold to quit."));
    CHECK(Reads("DNC_H1", quit, 1, "D-Pad pour danser.~N~~k~~VEHICLE_ENTER_EXIT~ Hold to quit."));
    CHECK(Reads("DNC_H1", quit, 2, "D-Pad zum Tanzen.~N~~k~~VEHICLE_ENTER_EXIT~ Hold to quit."));
    CHECK(Reads("DNC_H1", quit, 3, "D-Pad per ballare.~N~~k~~VEHICLE_ENTER_EXIT~ Hold to quit."));
    CHECK(Reads("DNC_H1", quit, 4, "D-Pad para bailar.~N~~k~~VEHICLE_ENTER_EXIT~ Hold to quit."));
    // A language of an extended text file falls back to English
    CHECK(Reads("DNC_H1", quit, 5, "D-Pad to dance.~N~~k~~VEHICLE_ENTER_EXIT~ Hold to quit."));
    CHECK(Reads("DNC_H1", quit, -1, "D-Pad to dance.~N~~k~~VEHICLE_ENTER_EXIT~ Hold to quit."));
}

static void TestTheLowriderNamesTheDpad()
{
    CHECK(Reads("LOW_26", "Push the suspension controls in the direction shown.", 0,
                "Push the D-Pad in the direction shown."));
    CHECK(Reads("S6_39", "Use the suspension controls to bounce in time with the music.", 0,
                "Use the D-Pad to bounce in time with the music."));
    CHECK(Reads("LOW_26", "Utilise les contr\xa7les de suspension dans la direction indiqu\x9e" "e.", 1,
                "Utilise le D-Pad dans la direction indiqu\x9e" "e."));
    CHECK(Reads("S6_39", "Benutze die Spezialkontrolle, um im Rhythmus der Musik zu h\xacpfen.", 2,
                "Benutze das D-Pad, um im Rhythmus der Musik zu h\xacpfen."));
    CHECK(Reads("LOW_26", "Usa i comandi speciali nella direzione indicata.", 3,
                "Usa il D-Pad nella direzione indicata."));
    CHECK(Reads("S6_39", "Usa i comandi delle sospensioni per saltare a tempo con la musica.", 3,
                "Usa il D-Pad per saltare a tempo con la musica."));
    CHECK(Reads("LOW_26", "Empuja los controles de suspensi\xa6n en la direcci\xa6n indicada.", 4,
                "Empuja el D-Pad en la direcci\xa6n indicada."));
}

static void TestOtherTextsStay()
{
    // Outside the challenge the D-Pad keeps its own functions, so this hint keeps its words
    char hop[] = "Move the suspension controls to control the hydraulic suspension.";
    CHECK(PortRhythmHint("S6_36", hop, 0) == hop);
    CHECK(PortRhythmHint("DNC_H2", hop, 0) == hop);
    CHECK(PortRhythmHint("", hop, 0) == hop);
    // Words of an edited text file that name no known control
    char other[] = "Follow the arrows.";
    CHECK(PortRhythmHint("LOW_26", other, 0) == other);
    // A text too long for the buffer
    char large[400];
    memset(large, 'x', sizeof(large));
    large[sizeof(large) - 1] = '\0';
    CHECK(PortRhythmHint("DNC_H1", large, 0) == large);
    large[PORT_RHYTHM_HINT_LENGTH - 18] = '\0';
    CHECK(PortRhythmHint("DNC_H1", large, 0) == large);
    large[PORT_RHYTHM_HINT_LENGTH - 19] = '\0';
    CHECK(strlen(PortRhythmHint("DNC_H1", large, 0)) == PORT_RHYTHM_HINT_LENGTH - 1);
}

static void TestEachHintKeepsItsBuffer()
{
    char quit[] = "Quit.";
    char push[] = "Push the suspension controls.";
    char bounce[] = "Use the suspension controls.";
    const char *dance = PortRhythmHint("DNC_H1", quit, 0);
    const char *shown = PortRhythmHint("LOW_26", push, 0);
    const char *music = PortRhythmHint("S6_39", bounce, 0);
    CHECK(strcmp(dance, "D-Pad to dance.~N~Quit.") == 0);
    CHECK(strcmp(shown, "Push the D-Pad.") == 0);
    CHECK(strcmp(music, "Use the D-Pad.") == 0);
    CHECK(PortRhythmHint("DNC_H1", quit, 0) == dance);
}

int main()
{
    TestTheDanceNamesTheDpadFirst();
    TestTheLowriderNamesTheDpad();
    TestOtherTextsStay();
    TestEachHintKeepsItsBuffer();
    return failures ? 1 : 0;
}
