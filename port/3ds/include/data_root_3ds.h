#ifndef GTASA_3DS_DATA_ROOT_H
#define GTASA_3DS_DATA_ROOT_H

// Card folder of the game data, caches, logs and user files.
// - a build that names its own folder installs beside the standard one
#ifdef GTASA_3DS_ROOT
#define GTASA_3DS_SEPARATE_ROOT 1
#else
#define GTASA_3DS_ROOT "/3ds/gtasa"
#endif

#define GTASA_3DS_ROOT_PATH "sdmc:" GTASA_3DS_ROOT
#define GTASA_3DS_USER_PATH GTASA_3DS_ROOT_PATH "/user"

#endif
