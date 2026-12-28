#pragma once

#include <rwcore.h>

/* RwError, RwErrorSet and _rwerror come from rwcore.h. RenderWare's own debug
   header (rwdbgerr.h) isn't in the SDK, so these are Android's (baerr.h) */

/* the plugin ID is the core's */
#define RWERROR(ecode)                                                         \
  do {                                                                         \
    RwError _rwErrorCode;                                                      \
    _rwErrorCode.pluginID = 0;                                                 \
    _rwErrorCode.errorCode = _rwerror ecode;                                   \
    RwErrorSet(&_rwErrorCode);                                                 \
  } while (0)

/* As RWERROR, for the error sites that set the core plugin's ID
 * (rwID_COREPLUGIN) instead (not RenderWare's name) */
#define RWERRORCORE(ecode)                                                     \
  do {                                                                         \
    RwError _rwErrorCode;                                                      \
    _rwErrorCode.pluginID = rwID_COREPLUGIN;                                   \
    _rwErrorCode.errorCode = _rwerror ecode;                                   \
    RwErrorSet(&_rwErrorCode);                                                 \
  } while (0)

typedef struct rwErrorGlobals rwErrorGlobals;

struct rwErrorGlobals {
  RwError errorCode;
};

/* functions (defined in baerr.c) */
void *_rwErrorOpen(void *instance, RwInt32 offset, RwInt32 size);

void *_rwErrorClose(void *instance, RwInt32 offset, RwInt32 size);
