#ifndef GTASA_3DS_WIN32_FILES_H
#define GTASA_3DS_WIN32_FILES_H

#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

// List a folder like FindFirstFileA, but leave the sizes of the files out.
// Each size costs one request to the card; names and types come with the folder.
HANDLE PortFindFirstFileNames(LPCSTR pattern, LPWIN32_FIND_DATAA data);

#ifdef __cplusplus
}
#endif

#endif
