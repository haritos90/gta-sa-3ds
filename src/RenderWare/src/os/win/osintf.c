#include <rwcore.h>
#include <time.h>

/* The file's RCS id, which the exe holds with these bytes */
static const char rcsid[] =
    "@@(#)$Id: //RenderWare/RW36Active/rwsdk/os/win/osintf.c#1 $";

/* The OS interface (the SDK's os/win/osintf.c, rwcore.lib's osintf.obj, which
   has the game's bytes). Android's os/mbr/osintf.cpp has both functions */

/* A Windows path is absolute when it starts with a backslash or a drive letter
 * and colon */
RwBool _rwpathisabsolute(const RwChar *path) {
  return (path[0] == '\\') || (((path[0] >= 'A' && path[0] <= 'Z') ||
                                (path[0] >= 'a' && path[0] <= 'z')) &&
                               path[1] == ':');
}

/* ctime's text, if it fits in the buffer (with room to spare); NULL otherwise
 */
RwChar *_rwgetcurrenttime(RwChar *buffer, RwInt32 bufSiz) {
  time_t t;
  RwChar *timeString;

  time(&t);
  timeString = ctime(&t);

  if (timeString && rwstrlen(timeString) < (RwUInt32)(bufSiz - 1)) {
    rwstrcpy(buffer, timeString);
    return buffer;
  }

  return NULL;
}
