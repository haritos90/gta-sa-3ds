#ifndef GTASA_3DS_STREAM_SHORTAGE_H
#define GTASA_3DS_STREAM_SHORTAGE_H

#include <string.h>

// The game's file ids, rounded up to whole bytes.
#define PORT_STREAM_SHORTAGE_FILES 26320
// Half a second at 30 FPS, so a lasting shortage costs few reads.
#define PORT_STREAM_SHORTAGE_FRAMES 15u

// Files whose conversion found no memory; reads skip them until one shared frame:
// - the first file held sets the frame, and the others wait for what is left
struct PortStreamShortage {
    unsigned char bits[PORT_STREAM_SHORTAGE_FILES / 8];
    unsigned int held;
    unsigned int untilFrame;
};

inline void PortStreamShortageReset(PortStreamShortage *state)
{
    memset(state, 0, sizeof(*state));
}

// Returns true while the file has to wait, and lets every file go once the wait is over.
inline bool PortStreamShortageHeld(PortStreamShortage *state, int index, unsigned int frame)
{
    if (!state->held || index < 0 || index >= PORT_STREAM_SHORTAGE_FILES)
        return false;
    // Unsigned, so a frame counter that started again ends the wait too.
    if (state->untilFrame - frame - 1u >= PORT_STREAM_SHORTAGE_FRAMES) {
        PortStreamShortageReset(state);
        return false;
    }
    return (state->bits[index >> 3] & (1u << (index & 7))) != 0;
}

inline void PortStreamShortageHold(PortStreamShortage *state, int index, unsigned int frame)
{
    if (PortStreamShortageHeld(state, index, frame) || index < 0 || index >= PORT_STREAM_SHORTAGE_FILES)
        return;
    if (!state->held++)
        state->untilFrame = frame + PORT_STREAM_SHORTAGE_FRAMES;
    state->bits[index >> 3] |= (unsigned char)(1u << (index & 7));
}

// Returns true while a file may be requested again after a failed conversion:
// - a shortage of memory says nothing about the file, so it is not counted
inline bool PortStreamMayRetry(unsigned char *failures, unsigned char limit, unsigned char givenUp, bool memoryShort)
{
    if (*failures == givenUp)
        return false;
    return memoryShort || ++*failures < limit;
}

// Lets a new or loaded game try every file again:
// - dropStandIn removes what was loaded in place of a file that was given up
inline void PortStreamForgetFailures(unsigned char *failures, int files, unsigned char givenUp,
                                     void (*dropStandIn)(int index))
{
    for (int index = 0; index < files; index++) {
        if (failures[index] == givenUp)
            dropStandIn(index);
        failures[index] = 0;
    }
}

#endif
