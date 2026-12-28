// F12's screenshots (#5829): Screenshot.h says what they are. Nothing here is
// the game's
#include "Screenshot.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../../../port/linux/platform/portlog.h" // PortLog: the ports' log (#5733)
#if defined(__APPLE__)
#include "../../../port/macos/zlib-byte.h" // zconf.h's Byte, which it leaves out on a Mac
#endif
#include "../../../thirdparty/zlib-1.1.3/zlib.h" // the game's own zlib (libpng's), which every build links

#include <rwcore.h>

#include "../FrontEnd/Frontend.h"
#include "../FrontEnd/hud.h"
#include "../Renderer/font.h"
#include "../Text/text.h"

#ifdef _WIN32
#include <direct.h>
#include <process.h>
#include <windows.h>
#else
#include <pthread.h>
#include <sys/stat.h>
#endif

// the Linux and macOS ports' compat header names its own fopen (a game path's
// case-insensitive lookup): the screenshots are written at real paths, as
// UserSettings.cpp's files are
#ifdef fopen
#undef fopen
#endif

#ifdef _WIN32
char *InitUserDirectories(); // osw.cpp's: the user folder
#else
const char *
PortUserDirectory(); // port/linux/platform/paths.cpp's: the user folder, its
                     // real path (the game's InitUserDirectories may give a
                     // long one as /proc/self/fd/<n>)
#endif
extern "C" float
PortRenderScale(void); // Frontend_PC.cpp's: Display > Graphics' Render Scale

namespace {

// F12 since the last frame's start (HandleKeyDown's, on the main thread)
bool requested;
// this frame is the screenshot's (from ScreenshotBeginFrame to the swap's
// PortScreenshotTake), with its scene held
bool frameShot, frameHoldsScene;
// it's taken in play (not in a menu), so the help box may say it's saved: the
// frame's (ScreenshotBeginFrame), and the one read last's
// (PortScreenshotTake's, which the renderer's PortScreenshotSave reads, maybe
// after the next frame's start)
bool frameInPlay, takenInPlay;

// what the writer's thread hands back to the main thread: a file written, for
// the help box. Set by that thread, taken by ScreenshotShowSaved under the lock
#ifdef _WIN32
CRITICAL_SECTION savedLock;
bool savedLockMade;
void LockSaved() {
  if (!savedLockMade) {
    InitializeCriticalSection(&savedLock);
    savedLockMade = true;
  }
  EnterCriticalSection(&savedLock);
}
void UnlockSaved() { LeaveCriticalSection(&savedLock); }
#else
pthread_mutex_t savedLock = PTHREAD_MUTEX_INITIALIZER;
void LockSaved() { pthread_mutex_lock(&savedLock); }
void UnlockSaved() { pthread_mutex_unlock(&savedLock); }
#endif
char savedName[64];
bool savedShow;
// the shot whose file the help box may announce (the last one taken in play),
// or 0
unsigned showSerial, shotSerial;

// one screenshot, from the renderer's read to its file
struct Shot {
  unsigned char *pixels;
  int width, height, flags;
  unsigned char ramp[256 * 3];
  bool hasRamp;
  FILE *file;
  char path[1024];
  char name[64];
  unsigned serial;
};

const char *Separator() {
#ifdef _WIN32
  return "\\";
#else
  return "/";
#endif
}

void MakeFolder(const char *path) {
#ifdef _WIN32
  _mkdir(path);
#else
  mkdir(path, 0755);
#endif
}

// the file for a new screenshot, made now so that two in the same second, or a
// file already there, get the next suffix; NULL if the folder can't be written
FILE *OpenNewFile(Shot *shot) {
  char folder[900];
#ifdef _WIN32
  const char *user = InitUserDirectories();
#else
  const char *user = PortUserDirectory();
#endif
  snprintf(folder, sizeof(folder), "%s%sScreenshots", user, Separator());
  MakeFolder(folder);

  time_t now = time(nullptr);
  struct tm local;
#ifdef _WIN32
  localtime_s(&local, &now);
#else
  localtime_r(&now, &local);
#endif
  char stamp[32];
  strftime(stamp, sizeof(stamp), "%Y-%m-%d_%H-%M-%S", &local);
  for (int suffix = 1; suffix < 100; suffix++) {
    if (suffix == 1)
      snprintf(shot->name, sizeof(shot->name), "gta-sa_%s.png", stamp);
    else
      snprintf(shot->name, sizeof(shot->name), "gta-sa_%s_%d.png", stamp,
               suffix);
    snprintf(shot->path, sizeof(shot->path), "%s%s%s", folder, Separator(),
             shot->name);
    // "x": made here, or failed if it's there (C11's, which MSVC's runtime has
    // too)
    FILE *file = fopen(shot->path, "wbx");
    if (file)
      return file;
    if (errno != EEXIST) {
      PortLogWarn("screenshot: %s can't be written (%s)\n", shot->path,
                  strerror(errno));
      return nullptr;
    }
  }
  PortLogWarn("screenshot: %s already has 99 screenshots of this second\n",
              folder);
  return nullptr;
}

// ---- the PNG: zlib's deflate of the rows, each with the Paeth or no filter,
// in chunks with their CRCs ----

void PutUint32(unsigned char *at, unsigned long value) {
  at[0] = (unsigned char)(value >> 24);
  at[1] = (unsigned char)(value >> 16);
  at[2] = (unsigned char)(value >> 8);
  at[3] = (unsigned char)value;
}

bool WriteChunk(FILE *file, const char *type, const unsigned char *data,
                unsigned long length) {
  unsigned char header[8];
  PutUint32(header, length);
  memcpy(header + 4, type, 4);
  unsigned long crc = crc32(0L, Z_NULL, 0);
  crc = crc32(crc, header + 4, 4);
  if (length)
    crc = crc32(crc, data, (uInt)length);
  unsigned char tail[4];
  PutUint32(tail, crc);
  return fwrite(header, 1, 8, file) == 8 &&
         (!length || fwrite(data, 1, length, file) == length) &&
         fwrite(tail, 1, 4, file) == 4;
}

int Paeth(int a, int b, int c) {
  int p = a + b - c;
  int pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
  if (pa <= pb && pa <= pc)
    return a;
  return pb <= pc ? b : c;
}

// the shot's row (its first row the image's top) as RGB, through the ramp
void ConvertRow(const Shot *shot, int y, unsigned char *rgb) {
  int source =
      (shot->flags & PORT_SCREENSHOT_BOTTOM_UP) ? shot->height - 1 - y : y;
  const unsigned char *from = shot->pixels + (size_t)source * shot->width * 4;
  const bool bgra = (shot->flags & PORT_SCREENSHOT_BGRA) != 0;
  for (int x = 0; x < shot->width; x++, from += 4, rgb += 3) {
    unsigned char r = from[bgra ? 2 : 0], g = from[1], b = from[bgra ? 0 : 2];
    if (shot->hasRamp) {
      r = shot->ramp[r * 3 + 0];
      g = shot->ramp[g * 3 + 1];
      b = shot->ramp[b * 3 + 2];
    }
    rgb[0] = r;
    rgb[1] = g;
    rgb[2] = b;
  }
}

bool WritePng(Shot *shot) {
  static const unsigned char signature[8] = {0x89, 'P',  'N',  'G',
                                             '\r', '\n', 0x1a, '\n'};
  if (fwrite(signature, 1, 8, shot->file) != 8)
    return false;
  unsigned char header[13];
  PutUint32(header, shot->width);
  PutUint32(header + 4, shot->height);
  header[8] = 8;  // 8 bits a channel
  header[9] = 2;  // RGB
  header[10] = 0; // deflate
  header[11] = 0; // the adaptive filters
  header[12] = 0; // not interlaced
  if (!WriteChunk(shot->file, "IHDR", header, sizeof(header)))
    return false;

  const size_t rowBytes = (size_t)shot->width * 3;
  unsigned char *rows[2];
  rows[0] = (unsigned char *)calloc(rowBytes,
                                    1); // the row above, black above the first
  rows[1] = (unsigned char *)calloc(rowBytes, 1); // zeroed: ConvertRow fills it
  unsigned char *filtered = (unsigned char *)malloc(rowBytes + 1);
  const unsigned long outSize = 1 << 20;
  unsigned char *out = (unsigned char *)malloc(outSize);
  z_stream stream;
  memset(&stream, 0, sizeof(stream));
  bool ok =
      rows[0] && rows[1] && filtered && out && deflateInit(&stream, 6) == Z_OK;
  bool started = ok;
  for (int y = 0; ok && y <= shot->height; y++) {
    int flush = Z_FINISH;
    if (y < shot->height) {
      // Paeth's filter for every row: a frame's photographic areas pack best
      // with it, and it costs no search
      unsigned char *row = rows[1], *above = rows[0];
      ConvertRow(shot, y, row);
      filtered[0] = 4;
      for (size_t i = 0; i < rowBytes; i++) {
        int left = i >= 3 ? row[i - 3] : 0, up = above[i],
            upLeft = i >= 3 ? above[i - 3] : 0;
        filtered[1 + i] = (unsigned char)(row[i] - Paeth(left, up, upLeft));
      }
      rows[0] = row;
      rows[1] = above;
      stream.next_in = filtered;
      stream.avail_in = (uInt)(rowBytes + 1);
      flush = Z_NO_FLUSH;
    }
    int result;
    do {
      stream.next_out = out;
      stream.avail_out = (uInt)outSize;
      result = deflate(&stream, flush);
      unsigned long produced = outSize - stream.avail_out;
      if (result == Z_STREAM_ERROR ||
          (produced && !WriteChunk(shot->file, "IDAT", out, produced)))
        ok = false;
    } while (ok && (stream.avail_out == 0 ||
                    (flush == Z_FINISH && result != Z_STREAM_END)));
  }
  if (started)
    deflateEnd(&stream);
  free(rows[0]);
  free(rows[1]);
  free(filtered);
  free(out);
  return ok && WriteChunk(shot->file, "IEND", nullptr, 0);
}

#ifdef _WIN32
unsigned __stdcall WriterThread(void *data)
#else
void *WriterThread(void *data)
#endif
{
  Shot *shot = (Shot *)data;
  bool ok = WritePng(shot);
  ok = fclose(shot->file) == 0 && ok;
  free(shot->pixels);
  if (ok) {
    PortLogInfo("screenshot: %dx%d saved to %s\n", shot->width, shot->height,
                shot->path);
    LockSaved();
    if (shot->serial == showSerial) {
      snprintf(savedName, sizeof(savedName), "%s", shot->name);
      savedShow = true;
    }
    UnlockSaved();
  } else {
    PortLogWarn("screenshot: %s couldn't be written\n", shot->path);
    remove(shot->path);
  }
  delete shot;
  // a DWORD on Windows, a void * elsewhere
  return 0; // NOLINT(modernize-use-nullptr)
}

} // namespace

extern "C" void PortScreenshotRequest(void) { requested = true; }

void ScreenshotBeginFrame() {
  // one asked for since the last frame, or this frame's still (a frame that
  // ended before its swap)
  frameShot = frameShot || requested;
  requested = false;
  frameHoldsScene = frameShot && PortRenderScale() > 1.0f;
  frameInPlay = frameShot && !FrontEndMenuManager.m_bMenuActive;
}

bool ScreenshotHoldsScene() { return frameHoldsScene; }

extern "C" int PortScreenshotTake(void) {
  // a frame with no ScreenshotBeginFrame (the loading screens' own) takes F12
  // at its swap, at the screen's size
  bool shot = frameShot || requested;
  if (shot)
    takenInPlay = frameShot && frameInPlay;
  frameShot = frameHoldsScene = requested = frameInPlay = false;
  return shot ? 1 : 0;
}

extern "C" void PortScreenshotSave(unsigned char *pixels, int width, int height,
                                   int flags, const unsigned char *ramp) {
  if (pixels == nullptr || width <= 0 || height <= 0) {
    free(pixels);
    PortLogWarn("screenshot: the renderer couldn't read the frame\n");
    return;
  }
  Shot *shot = new Shot;
  shot->pixels = pixels;
  shot->width = width;
  shot->height = height;
  shot->flags = flags;
  shot->hasRamp = ramp != nullptr;
  if (ramp)
    memcpy(shot->ramp, ramp, sizeof(shot->ramp));
  shot->file = OpenNewFile(shot);
  if (shot->file == nullptr) {
    free(pixels);
    delete shot;
    return;
  }
  // the help box announces the last one taken in play (the renderer's thread
  // calls this, between the main thread's PortScreenshotTake and its next
  // frame)
  LockSaved();
  shot->serial = ++shotSerial;
  showSerial = takenInPlay ? shot->serial : 0;
  UnlockSaved();
#ifdef _WIN32
  HANDLE thread = (HANDLE)_beginthreadex(NULL, 0, WriterThread, shot, 0, NULL);
  if (thread) {
    CloseHandle(thread);
    return;
  }
#else
  pthread_t thread;
  pthread_attr_t attributes;
  pthread_attr_init(&attributes);
  pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
  bool started = pthread_create(&thread, &attributes, WriterThread, shot) == 0;
  pthread_attr_destroy(&attributes);
  if (started)
    return;
#endif
  // no thread: written here
  WriterThread(shot);
}

void ScreenshotShowSaved() {
  char name[64];
  LockSaved();
  bool show = savedShow;
  savedShow = false;
  snprintf(name, sizeof(name), "%s", savedName);
  UnlockSaved();
  // not over a mission's help, and not in a menu (the box would say it after
  // the menu)
  if (!show || FrontEndMenuManager.m_bMenuActive || CHud::HelpMessageShown())
    return;
  // the font has no '_' (it draws as a space), but CFont only wraps at a real
  // space, so the whole name was one word, wider than the help box, and ran
  // past its right edge (#5995). The shown copy has spaces, which look the
  // same and wrap; the file keeps its name
  for (char *p = name; *p != '\0'; p++)
    if (*p == '_')
      *p = ' ';
  char text[256], gxtName[64];
  AsciiToGxtChar(name, gxtName);
  snprintf(text, sizeof(text), "%s %s", TheText.Get("FEC_SSV"), gxtName);
  CHud::SetHelpMessage(text, true, false, false);
}
