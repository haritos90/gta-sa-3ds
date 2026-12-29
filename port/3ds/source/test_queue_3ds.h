#ifndef GTASA_3DS_TEST_QUEUE_H
#define GTASA_3DS_TEST_QUEUE_H

#include <stddef.h>
#include <stdint.h>

enum PortTestQueueAction {
    PORT_TEST_QUEUE_NONE = 0,
    PORT_TEST_QUEUE_RUN = 1,
    PORT_TEST_QUEUE_EXIT_NOW = 2
};

#ifdef GTASA_3DS_TEST_HARNESS

enum PortTestQueueMedia {
    PORT_TEST_QUEUE_MEDIA_NAND = 0,
    PORT_TEST_QUEUE_MEDIA_SD = 1
};

#ifdef __cplusplus
extern "C" {
#endif

// Short-enum system bridge for chainloading and caller discovery.
int PortTestQueueArmSelfRestart(char *reason, size_t reasonSize);
int PortTestQueueArmReturn(uint64_t targetTid, uint8_t media, char *reason, size_t reasonSize);
int PortTestQueueReceiveCallerTid(uint64_t *outTid);

#ifdef __cplusplus
}
#endif

#ifdef __cplusplus

// Injectable paths and system callbacks for host testing.
struct PortTestQueueHooks {
    const char *userRoot;
    int (*armSelfRestart)(char *reason, size_t reasonSize);
    int (*armReturn)(uint64_t targetTid, uint8_t media, char *reason, size_t reasonSize);
    int (*receiveCallerTid)(uint64_t *outTid);
    bool (*oldModelWasPutBack)();
    void (*resetUserFileCache)();
    void (*diagCloseLogs)();
    void (*watchdogStop)();
    void (*diagEvent)(const char *event, const char *detail);
    uint64_t (*nowMs)();
};

// Override root path and system callbacks; NULL restores 3DS defaults.
void PortTestQueueSetHooks(const PortTestQueueHooks *hooks);

// Advance or recover the on-card test queue before starting the game.
PortTestQueueAction PortTestQueueInit();
// Log the active queue entry after diagnostics start up.
void PortTestQueueReport();
// Archive the finished entry and stage the next start or return.
void PortTestQueueFinish(const char *exitReason);

// Validate return target title identifier and media type.
bool PortTestQueueValidReturnTarget(uint64_t targetTid, uint64_t ownTid, uint8_t media);

#endif

#else

#ifdef __cplusplus
static inline PortTestQueueAction PortTestQueueInit()
{
    return PORT_TEST_QUEUE_NONE;
}
static inline void PortTestQueueReport() {}
static inline void PortTestQueueFinish(const char *) {}
#endif

#endif

#endif
