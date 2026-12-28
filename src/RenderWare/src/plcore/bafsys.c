#include "bafsys.h"

#include <stdio.h>

/* The file's RCS id, which the exe holds with these bytes */
static const char rcsid[] =
    "@@(#)$Id: //RenderWare/RW36Active/rwsdk/src/plcore/bafsys.c#1 $";

RwFileFunctions *RwOsGetFileInterface(void) { return &RWSRCGLOBAL(fileFuncs); }

static RwBool rwfexist(const RwChar *name) {
  void *handle;
  RwBool fileExists;

  handle = RWSRCGLOBAL(fileFuncs).rwfopen(name, "rb");
  fileExists = (handle != NULL);
  if (handle) {
    RWSRCGLOBAL(fileFuncs).rwfclose(handle);
  }

  return fileExists;
}

RwBool _rwFileSystemOpen(void) {
  RWSRCGLOBAL(fileFuncs).rwfexist = rwfexist;
  RWSRCGLOBAL(fileFuncs).rwfopen = (rwFnFopen)fopen;
  RWSRCGLOBAL(fileFuncs).rwfclose = (rwFnFclose)fclose;
  RWSRCGLOBAL(fileFuncs).rwfread = (rwFnFread)fread;
  RWSRCGLOBAL(fileFuncs).rwfwrite = (rwFnFwrite)fwrite;
  RWSRCGLOBAL(fileFuncs).rwfgets = (rwFnFgets)fgets;
  RWSRCGLOBAL(fileFuncs).rwfputs = (rwFnFputs)fputs;
  RWSRCGLOBAL(fileFuncs).rwfeof = (rwFnFeof)feof;
  RWSRCGLOBAL(fileFuncs).rwfseek = (rwFnFseek)fseek;
  RWSRCGLOBAL(fileFuncs).rwfflush = (rwFnFflush)fflush;
  RWSRCGLOBAL(fileFuncs).rwftell = (rwFnFtell)ftell;

  return TRUE;
}

void _rwFileSystemClose(void) {}
