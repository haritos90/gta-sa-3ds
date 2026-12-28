#include <rwcore.h>

#include "babinary.h"
#include "baerr.h"

#include <stdio.h>
#include <string.h>

/* The file's RCS id, which the exe holds with these bytes */
static const char rcsid[] =
    "@@(#)$Id: //RenderWare/RW36Active/rwsdk/src/plcore/rwstring.c#1 $";

/* the string readers' buffers: a streamed string is read and converted this
 * many characters at a time */
#define rwSTRINGSTREAMBUFFERLENGTH 64 /* real name unknown */

/* The SDK's rwstring.obj (rwcore.lib, stamped 48 build 9044) has the same bytes
   as the game. Android's rwstring.cpp has the string vector and its helpers;
   the string chunk functions come from the asm */

typedef union RwPtrChar RwPtrChar;

union RwPtrChar {
  RwChar *ptrChar;
  const RwChar *constptrChar;
};

static const RwChar nullString[] = "";

static int StrICmp(const RwChar *s1, const RwChar *s2) {
  if (s1 && s2) {
    RwChar c1, c2;

    do {
      c1 = *s1;
      c2 = *s2;

      if (c1 >= 'A' && c1 <= 'Z') {
        c1 = (RwChar)(c1 + ('a' - 'A'));
      }

      if (c2 >= 'A' && c2 <= 'Z') {
        c2 = (RwChar)(c2 + ('a' - 'A'));
      }

      if (c1 != c2) {
        return c1 - c2;
      }

      s1++;
      s2++;
    } while (c1 && c2);
  }

  return 0;
}

static RwChar *StrUpr(RwChar *s) {
  if (s) {
    RwChar *p;

    for (p = s; *p; p++) {
      RwChar c = *p;

      if (c >= 'a' && c <= 'z') {
        *p = (RwChar)(c - ('a' - 'A'));
      }
    }
  }

  return s;
}

static RwChar *StrLwr(RwChar *s) {
  if (s) {
    RwChar *p;

    for (p = s; *p; p++) {
      RwChar c = *p;

      if (c >= 'A' && c <= 'Z') {
        *p = (RwChar)(c + ('a' - 'A'));
      }
    }
  }

  return s;
}

static RwChar *StrChr(const RwChar *s, int c) {
  RwPtrChar result;
  const RwChar match = (RwChar)c;
  RwChar ch;

  result.ptrChar = NULL;

  do {
    ch = *s;

    if (ch == match) {
      result.constptrChar = s;
      break;
    }

    s++;
  } while (ch);

  return result.ptrChar;
}

static RwChar *StrRChr(const RwChar *s, int c) {
  RwPtrChar result;
  const RwChar match = (RwChar)c;
  RwChar ch;

  result.ptrChar = NULL;

  do {
    ch = *s;

    if (ch == match) {
      result.constptrChar = s;
    }

    s++;
  } while (ch);

  return result.ptrChar;
}

RwBool _rwStringOpen(void) {
  RWSRCGLOBAL(stringFuncs).vecSprintf = (vecSprintfFunc)sprintf;
  RWSRCGLOBAL(stringFuncs).vecVsprintf = (vecVsprintfFunc)vsprintf;
  RWSRCGLOBAL(stringFuncs).vecStrcpy = (vecStrcpyFunc)strcpy;
  RWSRCGLOBAL(stringFuncs).vecStrncpy = (vecStrncpyFunc)strncpy;
  RWSRCGLOBAL(stringFuncs).vecStrcat = (vecStrcatFunc)strcat;
  RWSRCGLOBAL(stringFuncs).vecStrncat = (vecStrncatFunc)strncat;
  RWSRCGLOBAL(stringFuncs).vecStrrchr = (vecStrrchrFunc)StrRChr;
  RWSRCGLOBAL(stringFuncs).vecStrchr = (vecStrchrFunc)StrChr;
  RWSRCGLOBAL(stringFuncs).vecStrstr = (vecStrstrFunc)strstr;
  RWSRCGLOBAL(stringFuncs).vecStrcmp = (vecStrcmpFunc)strcmp;
  RWSRCGLOBAL(stringFuncs).vecStrncmp = (vecStrncmpFunc)strncmp;
  RWSRCGLOBAL(stringFuncs).vecStricmp = (vecStricmpFunc)StrICmp;
  RWSRCGLOBAL(stringFuncs).vecStrlen = (vecStrlenFunc)strlen;
  RWSRCGLOBAL(stringFuncs).vecStrupr = (vecStruprFunc)StrUpr;
  RWSRCGLOBAL(stringFuncs).vecStrlwr = (vecStrlwrFunc)StrLwr;
  RWSRCGLOBAL(stringFuncs).vecStrtok = (vecStrtokFunc)strtok;
  RWSRCGLOBAL(stringFuncs).vecSscanf = (vecSscanfFunc)sscanf;

  return TRUE;
}

void _rwStringClose(void) {}

RwBool _rwStringDestroy(RwChar *string) {
  RwFree(string);

  return TRUE;
}

RwUInt32 _rwStringStreamGetSize(const RwChar *string) {
  if (!string) {
    string = nullString;
  }

  /* the length with its terminator, padded to a multiple of four */
  return (RwUInt32)((rwstrlen(string) + 4) &
                    ~3); /* with its terminator, rounded up to 4 bytes */
}

const RwChar *_rwStringStreamWrite(const RwChar *string, RwStream *stream) {
  RwUInt32 size;

  if (!string) {
    string = nullString;
  }

  size = _rwStringStreamGetSize(string);

  if (!RwStreamWriteChunkHeader(stream, rwID_STRING, size)) {
    return NULL;
  }

  if (!RwStreamWrite(stream, string, size)) {
    return NULL;
  }

  return string;
}

/* Both readers are inlined into _rwStringStreamFindAndRead, their only caller,
 * as in the original. libGTASA's DWARF and line table (the same SDK code) give
 * their shape: baseString is the pointer that walks the string (`baseString +=
 * bytesToRead` at its column) and nativeString, the start, is what they return
 * and what UnicodeStringStreamRead frees. Walking nativeString and returning
 * baseString, as Android's text does, gives the same code on armv7 but under
 * VC6 keeps the start in a register and the walker in memory, the other way
 * round from the original (rwline2). */
static RwChar *StringStreamRead(RwChar *nativeString, RwStream *stream,
                                RwUInt32 length) {
  char multiByteString[rwSTRINGSTREAMBUFFERLENGTH];
  RwChar *baseString;

  if (!nativeString) {
    nativeString = (RwChar *)RwMalloc(length, rwMEMHINTDUR_EVENT | rwID_STRING);
    if (!nativeString) {
      RWERRORCORE((E_RW_NOMEM, length));
      return NULL;
    }
  }

  baseString = nativeString;

  while (length > 0) {
    RwUInt32 bytesToRead;
    RwUInt32 i;

    bytesToRead = (length > (RwUInt32)sizeof(multiByteString))
                      ? (RwUInt32)sizeof(multiByteString)
                      : length;

    if (RwStreamRead(stream, multiByteString, bytesToRead) != bytesToRead) {
      return NULL;
    }

    length -= bytesToRead;

    for (i = 0; i < bytesToRead; i++) {
      baseString[i] = multiByteString[i];
    }

    baseString += bytesToRead;
  }

  return nativeString;
}

static RwChar *UnicodeStringStreamRead(RwChar *nativeString, RwStream *stream,
                                       RwUInt32 length) {
  RwUInt16 uniCodeString[rwSTRINGSTREAMBUFFERLENGTH];
  RwBool mallocced = FALSE;
  RwChar *baseString;

  if (!nativeString) {
    nativeString = (RwChar *)RwMalloc(length, rwMEMHINTDUR_EVENT | rwID_STRING);
    if (!nativeString) {
      RWERRORCORE((E_RW_NOMEM, length));
      return NULL;
    }
    mallocced = TRUE;
  }

  baseString = nativeString;

  while (length > 0) {
    RwUInt32 bytesToRead;
    RwUInt32 i;
    RwUInt32 CharCount;

    bytesToRead = (length > (RwUInt32)sizeof(uniCodeString))
                      ? (RwUInt32)sizeof(uniCodeString)
                      : length;

    if (RwStreamRead(stream, uniCodeString, bytesToRead) != bytesToRead) {
      if (mallocced) {
        RwFree(nativeString);
      }
      return NULL;
    }

    length -= bytesToRead;

    CharCount = bytesToRead >> 1;
    for (i = 0; i < CharCount; i++) {
      baseString[i] = (RwChar)uniCodeString[i];
    }

    baseString += CharCount;
  }

  return nativeString;
}

/* The version test goes through a `valid` local, which libGTASA's DWARF lists
   (line 346, `const RwBool`, in the loop's block): with the test written
   inline, VC6 placed the bad-version block after the readers and shared one
   RwError slot between it and the readers' errors (rwline2) */
RwChar *_rwStringStreamFindAndRead(RwChar *string, RwStream *stream) {
  RwUInt32 type, length, version;

  while (_rwStreamReadChunkHeader(stream, &type, &length, &version, NULL)) {
    const RwBool valid = (version >= rwLIBRARYBASEVERSION) &&
                         (version <= rwLIBRARYCURRENTVERSION);

    if (!valid) {
      RWERRORCORE((E_RW_BADVERSION));
      return NULL;
    }

    if (type == rwID_STRING) {
      return StringStreamRead(string, stream, length);
    }

    if (type == rwID_UNICODESTRING) {
      return UnicodeStringStreamRead(string, stream, length);
    }

    if (!RwStreamSkip(stream, length)) {
      return NULL;
    }
  }

  return NULL;
}
