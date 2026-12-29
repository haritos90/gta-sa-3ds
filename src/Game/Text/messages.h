// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"
#include <stddef.h>
#include <string.h>

// PC's strings are char * (the label's Pc), where Android's are GxtChar *, and
// messages have no labels, whatever the labels of the functions here say
class CQueuedMessage {
public:
  char *pMessage;
  UInt16 Colour;
  UInt32 Duration;
  UInt32 WhenStarted;
  Int32 NumberToInsert;
  Int32 NumberToInsert2;
  Int32 NumberToInsert3;
  Int32 NumberToInsert4;
  Int32 NumberToInsert5;
  Int32 NumberToInsert6;
  char *pShortMessage;
  Bool8 bAddToPreviousBriefs;
};

class CPreviousMessage {
public:
  char *pMessage;
  Int32 NumberToInsert;
  Int32 NumberToInsert2;
  Int32 NumberToInsert3;
  Int32 NumberToInsert4;
  Int32 NumberToInsert5;
  Int32 NumberToInsert6;
  char *pShortMessage;
};

// the rows CHud draws big messages in (CMessages's Row), the first seven of
// Android's (libGTASA's DWARF, messages.h:67): PC has seven rows where Android
// has eight (hud.cpp says why BIG_MESSAGE_8 isn't here). NUM_BIG_MESSAGE_ROWS
// is the DWARF's enumerator after them (8 there, after BIG_MESSAGE_8; 7 here):
// libGTASA's row for Display's loop puts its `++` exactly as far right of ours
// as NUM_BIG_MESSAGE_ROWS is longer than `7`, with the `<` where ours is
enum {
  BIG_MESSAGE_COMPLETE,
  BIG_MESSAGE_TITLE,
  BIG_MESSAGE_WASTED,
  BIG_MESSAGE_4,
  BIG_MESSAGE_5,
  BIG_MESSAGE_6,
  BIG_MESSAGE_7,
  NUM_BIG_MESSAGE_ROWS,
};

// the previous briefs kept for the brief screen (CMessages's PreviousBriefs)
#define MAX_NUM_PREVIOUS_BRIEFS 20 // real name unknown

// the longest message CMessages builds (InsertNumberInString's and
// InsertStringInString's results, Display's string); the Add functions test the
// text in a string twice as long
#define MAX_MESSAGE_LENGTH 400 // real name unknown

// the most lines CutString cuts a string into
#define MAX_CUT_STRINGS 8 // real name unknown

static inline size_t PortMsgUtf8SeqLen(unsigned char lead) {
  if (lead < 0x80u)
    return 1;
  if (lead >= 0xC2u && lead <= 0xDFu)
    return 2;
  if (lead >= 0xE0u && lead <= 0xEFu)
    return 3;
  if (lead >= 0xF0u && lead <= 0xF4u)
    return 4;
  return 0;
}

static inline size_t PortMsgClampUtf8(const char *buf, size_t len) {
  if (len == 0)
    return 0;
  // Only strip trailing continuation bytes when an incomplete multi-byte UTF-8
  // lead precedes them.
  size_t trail = 0;
  while (trail < len && trail < 4 &&
         ((unsigned char)buf[len - 1 - trail] & 0xC0u) == 0x80u)
    trail++;
  if (trail == 0) {
    const unsigned char last = (unsigned char)buf[len - 1];
    return PortMsgUtf8SeqLen(last) >= 2 ? len - 1 : len;
  }
  if (trail == len || trail >= 4)
    return len;
  const size_t leadPos = len - 1 - trail;
  const unsigned char lead = (unsigned char)buf[leadPos];
  const size_t seqLen = PortMsgUtf8SeqLen(lead);
  if (seqLen >= 2 && leadPos + seqLen > len)
    return leadPos;
  return len;
}

static inline size_t PortMsgClampOpenTilde(const char *buf, size_t len,
                                           bool hasClosingTilde,
                                           int nextByte = -1) {
  if (!hasClosingTilde)
    return len;
  size_t lastTilde = len;
  bool inToken = false;
  for (size_t i = 0; i < len; i++) {
    if (buf[i] == '~') {
      if (!inToken) {
        lastTilde = i;
        inToken = true;
      } else {
        inToken = false;
      }
    }
  }
  const size_t cut = inToken ? lastTilde : len;
  // Drop a trailing ~k~ prefix so splitting ~k~~ACTION~ leaves no L1 glyph.
  const bool tailStartsWithTilde = inToken || nextByte == '~';
  if (tailStartsWithTilde && cut >= 3 && buf[cut - 3] == '~' &&
      (buf[cut - 2] == 'k' || buf[cut - 2] == 'K') && buf[cut - 1] == '~')
    return cut - 3;
  return cut;
}

class CMessages {
public:
  enum { MAX_NUM_BRIEF_MESSAGES = 8 };
  enum { MAX_NUM_BIG_MESSAGES = 4 };
  static CQueuedMessage BIGMessages[NUM_BIG_MESSAGE_ROWS][MAX_NUM_BIG_MESSAGES];
  static CQueuedMessage BriefMessages[MAX_NUM_BRIEF_MESSAGES];
  static CPreviousMessage PreviousBriefs[MAX_NUM_PREVIOUS_BRIEFS];

  static void Init();
  static UInt16 GetGxtStringLength(char *pGxtString);
  static void GxtStringCopy(char *pDest, char *pSource, UInt16 MaxLength);
  static Bool8 GxtStringCompare(char *pGxtString1, char *pGxtString2,
                                UInt16 NumOfCharsToCompare);
  static void Process();
  static void Display(Bool8 bBeforeFade);
  static Int16 CutString(Int16 CharNum, char *pInString, char **ppCutStrings);
  static void AddMessage(char *pText, UInt32 Duration, UInt16 Colour,
                         bool bAddToPrevBriefs);
  // FAKEMATCH (#4831): no definition and no caller (phones.cpp's strings are
  // char * since #4819): kept as Camera.cpp's count payment, as
  // CCam::Process_DW_HeliChaseCam (51a740) has no room downward
  static void AddMessage(GxtChar *pText, UInt32 Duration, UInt16 Colour,
                         bool bAddToPrevBriefs);
  static void AddMessageJumpQ(char *pText, UInt32 Duration, UInt16 Colour,
                              bool bAddToPrevBriefs);
  static void ClearMessages(bool8 bIgnoreMissionTitle);
  static void ClearSmallMessagesOnly();
  static void AddBigMessage(char *pText, UInt32 Duration, UInt16 Row);
  static void AddBigMessageQ(char *pText, UInt32 Duration, UInt16 Row);
  static void AddToPreviousBriefArray(char *pText, Int32 NumToInsert,
                                      Int32 NumToInsert2, Int32 NumToInsert3,
                                      Int32 NumToInsert4, Int32 NumToInsert5,
                                      Int32 NumToInsert6, char *pShortText);
  static void ClearPreviousBriefArray();
  static void InsertNumberInString(char *pOriginalString, Int32 NumberToInsert,
                                   Int32 NumberToInsert2, Int32 NumberToInsert3,
                                   Int32 NumberToInsert4, Int32 NumberToInsert5,
                                   Int32 NumberToInsert6, char *pNewString);
  static inline void InsertNumberInString(
      char *pOriginalString, Int32 NumberToInsert, Int32 NumberToInsert2,
      Int32 NumberToInsert3, Int32 NumberToInsert4, Int32 NumberToInsert5,
      Int32 NumberToInsert6, char *pNewString, size_t outSize) {
    if (pNewString == NULL || outSize == 0)
      return;
    if (pOriginalString == NULL) {
      pNewString[0] = 0;
      return;
    }
    char buf[MAX_MESSAGE_LENGTH];
    InsertNumberInString(pOriginalString, NumberToInsert, NumberToInsert2,
                         NumberToInsert3, NumberToInsert4, NumberToInsert5,
                         NumberToInsert6, buf);
    size_t len = strlen(buf);
    if (len >= outSize) {
      size_t cut = PortMsgClampUtf8(buf, outSize - 1);
      cut = PortMsgClampOpenTilde(buf, cut, strchr(buf + cut, '~') != NULL,
                                  (unsigned char)buf[cut]);
      len = cut;
    }
    memcpy(pNewString, buf, len);
    pNewString[len] = 0;
  }
  static void InsertStringInString(char *pBigString, char *pSmallString);
  static void InsertPlayerControlKeysInString(char *pString);
  static void AddMessageWithNumber(char *pText, UInt32 Duration, UInt16 Colour,
                                   Int32 NumToInsert, Int32 NumToInsert2,
                                   Int32 NumToInsert3, Int32 NumToInsert4,
                                   Int32 NumToInsert5, Int32 NumToInsert6,
                                   bool bAddToPrevBriefs);
  static void AddMessageJumpQWithNumber(char *pText, UInt32 Duration,
                                        UInt16 Colour, Int32 NumToInsert,
                                        Int32 NumToInsert2, Int32 NumToInsert3,
                                        Int32 NumToInsert4, Int32 NumToInsert5,
                                        Int32 NumToInsert6,
                                        bool bAddToPrevBriefs);
  static void AddBigMessageWithNumber(char *pText, UInt32 Duration, UInt16 Row,
                                      Int32 NumToInsert, Int32 NumToInsert2,
                                      Int32 NumToInsert3, Int32 NumToInsert4,
                                      Int32 NumToInsert5, Int32 NumToInsert6);
  static void AddBigMessageWithNumberQ(char *pText, UInt32 Duration, UInt16 Row,
                                       Int32 NumToInsert, Int32 NumToInsert2,
                                       Int32 NumToInsert3, Int32 NumToInsert4,
                                       Int32 NumToInsert5, Int32 NumToInsert6);
  static void AddMessageWithString(char *pText, UInt32 Duration, UInt16 Colour,
                                   char *pShortText, bool bAddToPrevBriefs);
  static void AddMessageJumpQWithString(char *pText, UInt32 Duration,
                                        UInt16 Colour, char *pShortText,
                                        bool bAddToPrevBriefs);
  static void ClearThisPrint(char *pText);
  static void ClearThisBigPrint(char *pText);
  static void ClearThisBigPrintNow(UInt32 Row);
  static void ClearAllMessagesDisplayedByGame(bool8 bIgnoreMissionTitle);
};
