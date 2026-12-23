#ifndef GTASA_3DS_RHYTHM_HINT_H
#define GTASA_3DS_RHYTHM_HINT_H

#include <string.h>

// Longest hint with its terminator, well above the longest shipped text.
enum { PORT_RHYTHM_HINT_LENGTH = 192 };

// Return the text of a rhythm challenge's hint with the D-Pad named as its control.
// - the club dance only tells how to quit, so a line about the D-Pad comes first
// - the lowrider challenge speaks of suspension controls, which the D-Pad's name replaces
// - language counts as the game's language setting does, from English to Spanish
// - every other text, and a hint worded in an unknown way, is returned as it is
// - each hint keeps a buffer of its own, since the briefs hold on to the pointer
inline char *PortRhythmHint(const char *key, char *text, int language)
{
    static const char *const danceLines[] = {
        "D-Pad to dance.~N~",    "D-Pad pour danser.~N~", "D-Pad zum Tanzen.~N~",
        "D-Pad per ballare.~N~", "D-Pad para bailar.~N~",
    };
    // Accented letters are written in the character set of the game's texts.
    static const char *const controls[][2] = {
        {"the suspension controls", "the D-Pad"},
        {"les contr\xa7les de suspension", "le D-Pad"},
        {"die Spezialkontrolle", "das D-Pad"},
        {"i comandi delle sospensioni", "il D-Pad"},
        {"i comandi speciali", "il D-Pad"},
        {"los controles de suspensi\xa6n", "el D-Pad"},
    };
    static char hints[3][PORT_RHYTHM_HINT_LENGTH];

    const bool dance = strcmp(key, "DNC_H1") == 0;
    const bool contest = strcmp(key, "LOW_26") == 0;
    if (!dance && !contest && strcmp(key, "S6_39") != 0)
        return text;

    const char *from = text;
    const char *name = NULL;
    size_t replaced = 0;
    if (dance) {
        const int count = (int)(sizeof(danceLines) / sizeof(danceLines[0]));
        name = danceLines[language >= 0 && language < count ? language : 0];
    }
    for (size_t i = 0; !name && i < sizeof(controls) / sizeof(controls[0]); i++) {
        const char *found = strstr(text, controls[i][0]);
        if (found) {
            from = found;
            name = controls[i][1];
            replaced = strlen(controls[i][0]);
        }
    }
    if (!name || strlen(text) - replaced + strlen(name) >= PORT_RHYTHM_HINT_LENGTH)
        return text;

    char *hint = hints[dance ? 0 : contest ? 1 : 2];
    const size_t head = (size_t)(from - text);
    memcpy(hint, text, head);
    strcpy(hint + head, name);
    strcat(hint, from + replaced);
    return hint;
}

#endif
