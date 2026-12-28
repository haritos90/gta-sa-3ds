// The ports' log (#5733, portlog.h): lines formatted by the caller, queued in
// fmtlog's per-thread queues, written on stderr and to the log file by a thread
// of its own. C++17, fmtlog's need, in this unit only: the callers include
// portlog.h, plain C.
//
// fmtlog is used as its own parts allow, nothing of it changed
// (thirdparty/fmtlog-2.3.0/VENDOR.md):
// - its queues and their drop when full (FMTLOG_BLOCK 0, its default; the
// queue-full callback counts the drop);
// - its poll, which merges the threads' queues by each line's stamp: here a
// counter taken as the line is logged, not
//   the TSC, so the lines come out in the order they were logged on every CPU
//   (fmtlog's TSC is rdtsc on x86, and on arm64 the system clock, which can
//   step back and hold lines stamped "later" in their queue);
// - its callback, which gets each line's text: the header is "" (no time, level
// or thread), and its own file output
//   is closed, as it adds a newline the game's text doesn't always have (a line
//   written in pieces). This unit writes the text as it is, each poll's lines
//   in one write.
// The log's own thread (not fmtlog's startPollingThread, which can't be woken
// or waited for) polls every 10 ms, and at once when PortLogFlush asks; one
// poll at a time, under pollLock.

#define FMT_HEADER_ONLY
// the lines are bytes put through "{}" with no width: no Unicode handling (MSVC
// would want /utf-8 for it)
#define FMT_UNICODE 0
#define FMTLOG_HEADER_ONLY
// 256 KB a thread that logs (fmtlog's default is 1 MB): a few hundred lines of
// a burst before any is dropped
#define FMTLOG_QUEUE_SIZE (1 << 18)
#define FMTLOG_BLOCK 0
// fmtlog's own size_t to int and uint32_t narrowings (64-bit MSVC's C4267, an
// error in the projects' list): third-party code, left as it is
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4267)
#endif
#include "fmtlog.h"
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include "portlog.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <thread>

#if defined(_WIN32)
#include <windows.h>
#else
#include <errno.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#endif

namespace {

enum { NOT_STARTED, STARTING, RUNNING, STOPPED };

// the lines' text before the log file is named: the start's, written to it
// first
const size_t kEarlyLimit = 64 * 1024;
// the file's limit: a trace left on for hours stops there, and stderr has the
// rest
const size_t kFileLimit = 16 * 1024 * 1024;
const char kLocation[] = "portlog";
// the lines waiting at which a burst wakes the thread early
const unsigned long kWakeLines = 256;

std::atomic<int> state(NOT_STARTED);
std::atomic<int> minimumLevel(PORT_LOG_DEBUG);
// each line's place: fmtlog's "timestamp" (above)
std::atomic<int64_t> order(0);
// the lines queued and written, for PortLogCrashDrain; and dropped
std::atomic<unsigned long> queued(0), written(0), dropped(0);
unsigned long droppedReported;

// one poll at a time (fmtlog's poll is one thread's); held while the poll's
// text is written, so the order stays
std::timed_mutex pollLock;
// the log thread's wake-up; never destroyed, as a line logged by a static
// destructor may still come
std::mutex *wakeLock;
std::condition_variable *wake;
bool stopAsked;
std::thread *logThread;
std::atomic<bool> threadDone(false);

// filled by the callback during a poll (pollLock held), written after it
std::string *pending;
unsigned long pendingLines;
std::string *early;
FILE *file;
size_t fileBytes;
bool fileFull;

uint32_t logIds[4];

thread_local bool queueFull;

void QueueFull(void *) { queueFull = true; }

void TakeLine(int64_t, fmtlog::LogLevel, fmt::string_view, size_t,
              fmt::string_view, fmt::string_view msg, size_t, size_t) {
  pending->append(msg.data(), msg.size());
  pendingLines++;
}

// POSIX: write() on fd 2, not stdio's stderr, whose lock a write stuck on a
// full pipe would hold, and exit()'s flush of every stream would wait on it.
// Windows: the CRT's stderr, which render_sets.cpp's $GTASA_PORT_LOG reopens
void WriteStderr(const char *text, size_t length) {
#if defined(_WIN32)
  if (length) {
    fwrite(text, 1, length, stderr);
    fflush(stderr);
  }
#else
  while (length) {
    ssize_t done = write(2, text, length);
    if (done < 0 && errno == EINTR)
      continue;
    if (done <= 0)
      return;
    text += done;
    length -= (size_t)done;
  }
#endif
}

void WriteFile(const char *text, size_t length) {
  if (!file || fileFull || !length)
    return;
  if (fileBytes + length > kFileLimit) {
    static const char note[] =
        "log: the file is full (16 MB); the rest is on stderr only\n";
    fwrite(note, 1, sizeof(note) - 1, file);
    fileFull = true;
  } else {
    fwrite(text, 1, length, file);
    fileBytes += length;
  }
  fflush(file);
}

// what's been taken: on stderr, to the file (or kept for it), and counted
// written. pollLock held
void WritePending() {
  unsigned long lost = dropped.load(std::memory_order_relaxed);
  if (lost != droppedReported) {
    char note[96];
    int length = snprintf(note, sizeof(note),
                          "log: %lu lines dropped (the log's queue was full)\n",
                          lost - droppedReported);
    droppedReported = lost;
    pending->append(note, length > 0 ? (size_t)length : 0);
  }
  if (pending->empty())
    return;
  // the file first: a stderr nobody reads stops this thread in its write, and
  // the file has the lines up to there
  if (file)
    WriteFile(pending->data(), pending->size());
  else if (early && early->size() < kEarlyLimit)
    early->append(*pending, 0, kEarlyLimit - early->size());
  WriteStderr(pending->data(), pending->size());
  pending->clear();
  written.fetch_add(pendingLines, std::memory_order_release);
  pendingLines = 0;
}

void PollLocked() {
  fmtlog::poll(true);
  WritePending();
}

void LogThreadMain() {
#if defined(__APPLE__)
  pthread_setname_np("PortLog");
#elif defined(__linux__)
  pthread_setname_np(pthread_self(), "PortLog");
#endif
  for (;;) {
    bool stop;
    {
      std::unique_lock<std::mutex> lock(*wakeLock);
      if (!stopAsked)
        wake->wait_for(lock, std::chrono::milliseconds(10));
      stop = stopAsked;
    }
    {
      std::lock_guard<std::timed_mutex> lock(pollLock);
      PollLocked();
    }
    if (stop) {
      threadDone.store(true, std::memory_order_release);
      return;
    }
  }
}

// at exit: the thread stops after a last poll, and later lines are written at
// once
void Stop() {
  int running = RUNNING;
  if (!state.compare_exchange_strong(running, STOPPED))
    return;
  {
    std::lock_guard<std::mutex> lock(*wakeLock);
    stopAsked = true;
  }
  wake->notify_one();
  // a thread stuck in its write (a stderr nobody reads) isn't waited for: the
  // quit goes on without it, as it would have stopped on that write itself
  // before
  for (int waited = 0;
       waited < 2000 && !threadDone.load(std::memory_order_acquire); waited++)
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  if (threadDone.load(std::memory_order_acquire))
    logThread->join();
  else
    logThread->detach();
  bool locked = pollLock.try_lock_for(std::chrono::milliseconds(100));
  if (locked)
    PollLocked();
  // fmtlog's own static destructor polls once more: with no callback, nothing
  // of it is taken or written
  fmtlog::setLogCB(nullptr, fmtlog::DBG);
  if (!locked)
    return;
  if (file) {
    fclose(file);
    file = nullptr;
  }
  pollLock.unlock();
}

int LevelFromEnvironment() {
  const char *text = getenv("GTASA_PORT_LOG_LEVEL");
  if (!text || !*text)
    return PORT_LOG_DEBUG;
  static const char *const names[] = {"debug", "info", "warn", "error", "off"};
  for (int i = 0; i < 5; i++)
    if (strcmp(text, names[i]) == 0)
      return i;
  return PORT_LOG_DEBUG;
}

// the first line starts the thread; a line logged while another thread starts
// it waits for it
bool Running() {
  int now = state.load(std::memory_order_acquire);
  if (now == RUNNING)
    return true;
  if (now == STOPPED)
    return false;
  int expected = NOT_STARTED;
  if (state.compare_exchange_strong(expected, STARTING)) {
    minimumLevel = LevelFromEnvironment();
    pending = new std::string();
    early = new std::string();
    wakeLock = new std::mutex();
    wake = new std::condition_variable();
    fmtlog::setHeaderPattern("");
    fmtlog::closeLogFile(); // its stdout: this unit writes the lines
    fmtlog::setLogLevel(fmtlog::DBG);
    fmtlog::setLogCB(TakeLine, fmtlog::DBG);
    fmtlog::setLogQFullCB(QueueFull, nullptr);
    for (int level = 0; level < 4; level++)
      fmtlog::registerLogInfo(logIds[level], fmtlog::formatTo<fmt::string_view>,
                              kLocation, (fmtlog::LogLevel)level, "{}");
    logThread = new std::thread(LogThreadMain);
    atexit(Stop);
    state.store(RUNNING, std::memory_order_release);
    return true;
  }
  while ((now = state.load(std::memory_order_acquire)) == STARTING)
    std::this_thread::yield();
  return now == RUNNING;
}

void Queue(int level, const char *text, size_t length) {
  if (!Running()) {
    WriteStderr(text, length);
    return;
  }
  queueFull = false;
  fmtlogWrapper<>::impl.log(
      logIds[level], order.fetch_add(1, std::memory_order_relaxed), kLocation,
      (fmtlog::LogLevel)level, "{}", fmt::string_view(text, length));
  if (queueFull) {
    dropped.fetch_add(1, std::memory_order_relaxed);
    return;
  }
  unsigned long waiting = queued.fetch_add(1, std::memory_order_release) + 1 -
                          written.load(std::memory_order_relaxed);
  // a burst: the thread is woken before its round, once every kWakeLines lines
  // waiting (a futex wake, no I/O)
  if (waiting % kWakeLines == 0)
    wake->notify_one();
}

void Sleep1ms() {
#if defined(_WIN32)
  Sleep(1);
#else
  struct timespec wait = {0, 1000000};
  nanosleep(&wait, nullptr);
#endif
}

} // namespace

extern "C" void PortLogV(int level, const char *format, va_list args) {
  if (level < PORT_LOG_DEBUG)
    level = PORT_LOG_DEBUG;
  if (level > PORT_LOG_ERROR)
    level = PORT_LOG_ERROR;
  if (level < minimumLevel.load(std::memory_order_relaxed))
    return;
  // the text as fprintf would write it: vsnprintf's, on the caller's thread
  char buffer[1024];
  va_list again;
  va_copy(again, args);
  int length = vsnprintf(buffer, sizeof(buffer), format, args);
  if (length < 0) {
    va_end(again);
    return;
  }
  if ((size_t)length < sizeof(buffer)) {
    Queue(level, buffer, (size_t)length);
  } else {
    char *text = (char *)malloc((size_t)length + 1);
    if (text) {
      vsnprintf(text, (size_t)length + 1, format, again);
      Queue(level, text, (size_t)length);
      free(text);
    }
  }
  va_end(again);
}

extern "C" void PortLog(int level, const char *format, ...) {
  va_list args;
  va_start(args, format);
  PortLogV(level, format, args);
  va_end(args);
}

#define PORT_LOG_LEVEL_FUNCTION(name, level)                                   \
  extern "C" void name(const char *format, ...) {                              \
    va_list args;                                                              \
    va_start(args, format);                                                    \
    PortLogV(level, format, args);                                             \
    va_end(args);                                                              \
  }
PORT_LOG_LEVEL_FUNCTION(PortLogDebug, PORT_LOG_DEBUG)
PORT_LOG_LEVEL_FUNCTION(PortLogInfo, PORT_LOG_INFO)
PORT_LOG_LEVEL_FUNCTION(PortLogWarn, PORT_LOG_WARN)
PORT_LOG_LEVEL_FUNCTION(PortLogError, PORT_LOG_ERROR)

extern "C" void PortLogFlush(void) {
  if (state.load(std::memory_order_acquire) != RUNNING)
    return;
  // a log thread stuck in its write (a stderr nobody reads) or one that crashed
  // holding it: not waited for long
  if (!pollLock.try_lock_for(std::chrono::seconds(2)))
    return;
  PollLocked();
  pollLock.unlock();
}

extern "C" int PortLogCrashDrain(unsigned timeoutMs) {
  if (state.load(std::memory_order_acquire) != RUNNING)
    return 1;
  unsigned long target = queued.load(std::memory_order_acquire);
  // no wake-up (a condition variable isn't for a signal's handler): the
  // thread's 10 ms round comes
  for (unsigned waited = 0; written.load(std::memory_order_acquire) < target;
       waited++) {
    if (waited >= timeoutMs)
      return 0;
    Sleep1ms();
  }
  return 1;
}

extern "C" void PortLogSetFile(const char *path) {
  if (!Running())
    return;
  std::lock_guard<std::timed_mutex> lock(pollLock);
  if (file) {
    fclose(file);
    file = nullptr;
  }
  if (path && *path) {
    file = fopen(path, "w");
    fileBytes = 0;
    fileFull = false;
    // the lines written before, then the rest as they come
    if (file && early)
      WriteFile(early->data(), early->size());
  }
  delete early;
  early = nullptr;
}

extern "C" unsigned long PortLogDropped(void) {
  return dropped.load(std::memory_order_relaxed);
}
