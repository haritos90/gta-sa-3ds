// Not PC's (#5865, docs/fonts.md): the game's text is UTF-8 in memory. PC's is
// a byte a character, its codes above 0x7f the font's own (CFont's
// foreign_table maps Latin-1 to them); CText converts PC's text tables to UTF-8
// as it loads them (a table written as UTF-8, tools/gxt.py's --utf8, is taken
// as it is), and CFont draws any character a font has.
#pragma once

#include "../Core/dma.h"

// one character of a UTF-8 string, and the string on past it. A byte that
// doesn't start a UTF-8 sequence is taken as one of PC's font codes (text
// written the old way), its Latin-1 character (or a space)
uint32 Utf8Next(const char *&pString);
// a character as UTF-8: its bytes (1 to 4) written, without a terminator
int32 Utf8Encode(uint32 Codepoint, char *pOut);
// PC's font code (a GXT byte above 0x7f) as its Unicode character, 0 for none
uint32 GxtCodeToUnicode(uint8 Code);
// PC's 8-bit text (a GXT text, 0-terminated) as UTF-8: the bytes written (and
// the terminator), at most Size with the terminator
int32 GxtTextToUtf8(const char *pIn, char *pOut, int32 Size);
// a character in upper case (Latin, Greek, Cyrillic), as the menus'
// capitals-only fonts draw it
uint32 UnicodeUpperCase(uint32 Codepoint);
