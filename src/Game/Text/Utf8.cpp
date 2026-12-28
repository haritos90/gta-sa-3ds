// Not PC's (#5865): the game's text as UTF-8 (Utf8.h)
#include "Utf8.h"

extern "C" UInt16 foreign_table[128];

uint32 GxtCodeToUnicode(uint8 Code) {
  if (Code < 0x80)
    return Code;
  // foreign_table's inverse: the Latin-1 character whose code it is
  for (int32 i = 0; i < 128; i++) {
    if (foreign_table[i] == Code)
      return 0x80 + i;
  }
  return 0;
}

uint32 Utf8Next(const char *&pString) {
  const uint8 *p = (const uint8 *)pString;
  uint32 c = p[0];
  int32 length = 0;
  uint32 cp = 0;
  if (c < 0x80) {
    pString++;
    return c;
  }
  if ((c & 0xE0) == 0xC0) {
    length = 2;
    cp = c & 0x1F;
  } else if ((c & 0xF0) == 0xE0) {
    length = 3;
    cp = c & 0x0F;
  } else if ((c & 0xF8) == 0xF0) {
    length = 4;
    cp = c & 0x07;
  }
  bool8 valid = length != 0;
  for (int32 i = 1; valid && i < length; i++) {
    if ((p[i] & 0xC0) != 0x80)
      valid = false;
    else
      cp = (cp << 6) | (p[i] & 0x3F);
  }
  // overlong forms and the surrogates aren't UTF-8
  if (valid && ((length == 2 && cp < 0x80) || (length == 3 && cp < 0x800) ||
                (length == 4 && (cp < 0x10000 || cp > 0x10FFFF)) ||
                (cp >= 0xD800 && cp <= 0xDFFF)))
    valid = false;
  if (!valid) {
    // one of PC's font codes
    pString++;
    uint32 u = GxtCodeToUnicode((uint8)c);
    return u ? u : ' ';
  }
  pString += length;
  return cp;
}

int32 Utf8Encode(uint32 Codepoint, char *pOut) {
  uint8 *p = (uint8 *)pOut;
  if (Codepoint < 0x80) {
    p[0] = (uint8)Codepoint;
    return 1;
  }
  if (Codepoint < 0x800) {
    p[0] = (uint8)(0xC0 | (Codepoint >> 6));
    p[1] = (uint8)(0x80 | (Codepoint & 0x3F));
    return 2;
  }
  if (Codepoint < 0x10000) {
    p[0] = (uint8)(0xE0 | (Codepoint >> 12));
    p[1] = (uint8)(0x80 | ((Codepoint >> 6) & 0x3F));
    p[2] = (uint8)(0x80 | (Codepoint & 0x3F));
    return 3;
  }
  p[0] = (uint8)(0xF0 | (Codepoint >> 18));
  p[1] = (uint8)(0x80 | ((Codepoint >> 12) & 0x3F));
  p[2] = (uint8)(0x80 | ((Codepoint >> 6) & 0x3F));
  p[3] = (uint8)(0x80 | (Codepoint & 0x3F));
  return 4;
}

int32 GxtTextToUtf8(const char *pIn, char *pOut, int32 Size) {
  int32 n = 0;
  for (const uint8 *p = (const uint8 *)pIn; *p; p++) {
    char bytes[4];
    // a code PC's font has no character for is a space, as PC drew it
    uint32 u = GxtCodeToUnicode(*p);
    int32 length = Utf8Encode(u ? u : ' ', bytes);
    if (n + length >= Size)
      break;
    for (int32 i = 0; i < length; i++)
      pOut[n++] = bytes[i];
  }
  pOut[n++] = 0;
  return n;
}

uint32 UnicodeUpperCase(uint32 c) {
  if (c >= 'a' && c <= 'z')
    return c - 0x20;
  if (c < 0x80)
    return c;
  // Latin-1: à-þ (not ÷), and ÿ
  if (c >= 0xE0 && c <= 0xFE && c != 0xF7)
    return c - 0x20;
  if (c == 0xFF)
    return 0x178;
  // Latin Extended-A: pairs, upper case even (0x100-0x137, 0x14A-0x177) or odd
  // (0x139-0x148, 0x179-0x17E); ı is I's
  if (c == 0x131)
    return 'I';
  if ((c >= 0x100 && c <= 0x137) || (c >= 0x14A && c <= 0x177))
    return c & ~1u;
  if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E))
    return (c & 1) ? c : c - 1;
  // Greek: α-ω (final ς as Σ), and the accented ones
  if (c >= 0x3B1 && c <= 0x3C9 && c != 0x3C2)
    return c - 0x20;
  if (c == 0x3C2)
    return 0x3A3;
  if (c == 0x3AC)
    return 0x386;
  if (c >= 0x3AD && c <= 0x3AF)
    return c - 0x25;
  if (c == 0x3CC)
    return 0x38C;
  if (c == 0x3CD || c == 0x3CE)
    return c - 0x3F;
  // Cyrillic: а-я, ѐ-џ, and the pairs from Ѡ on (upper case even)
  if (c >= 0x430 && c <= 0x44F)
    return c - 0x20;
  if (c >= 0x450 && c <= 0x45F)
    return c - 0x50;
  if ((c >= 0x460 && c <= 0x481) || (c >= 0x48A && c <= 0x4BF) ||
      (c >= 0x4D0 && c <= 0x52F))
    return c & ~1u;
  return c;
}
