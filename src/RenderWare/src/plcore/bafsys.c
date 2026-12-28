#include "bafsys.h"

#include <stdio.h>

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

/* ftell as RenderWare's rwFnFtell, which returns an int */
static int rwftellInt(void *fp) { return (int)ftell((FILE *)fp); }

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
  RWSRCGLOBAL(fileFuncs).rwftell = rwftellInt;

  return TRUE;
}

void _rwFileSystemClose(void) {}
