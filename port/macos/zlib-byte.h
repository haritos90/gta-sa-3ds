/* Force-included into zlib 1.1.3 and libpng on macOS
   (port/linux/CMakeLists.txt): zconf.h leaves out its "typedef unsigned char
   Byte;" when TARGET_OS_MAC is defined, for the classic Mac OS's MacTypes.h,
   which has it. On macOS TargetConditionals.h defines TARGET_OS_MAC (the compat
   header's system headers include it) and nothing gives Byte, so it is given
   here, as zconf.h would. */
#ifndef GTASA_ZLIB_BYTE_H
#define GTASA_ZLIB_BYTE_H
typedef unsigned char Byte;
#endif
