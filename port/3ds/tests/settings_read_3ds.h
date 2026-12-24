#ifndef GTASA_3DS_TESTS_SETTINGS_READ_H
#define GTASA_3DS_TESTS_SETTINGS_READ_H

// Included ahead of the settings loader, so that the test can cut its file reads short:
// - the system headers come first, because <cstdio> removes a macro of this name
#include <cstdio>
#include <stdio.h>

extern "C" size_t SettingsTestRead(void *data, size_t size, size_t count, FILE *file);
#define fread SettingsTestRead

#endif
