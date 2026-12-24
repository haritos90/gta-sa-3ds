#ifndef GTASA_3DS_STREAM_SHORTAGE_H
#define GTASA_3DS_STREAM_SHORTAGE_H

#include <string.h>

#define PORT_STREAM_SHORTAGE_FILES 16u
// Half a second at 30 FPS, so a lasting shortage costs few reads.
#define PORT_STREAM_SHORTAGE_FRAMES 15u

// Files whose conversion found no memory; the per-frame reader skips each for a few frames.
struct PortStreamShortage {
    int index[PORT_STREAM_SHORTAGE_FILES];
    unsigned int untilFrame[PORT_STREAM_SHORTAGE_FILES];
    unsigned int held;
};

inline void PortStreamShortageReset(PortStreamShortage *state)
{
    memset(state, 0, sizeof(*state));
}

// Returns true while the file has to wait, and drops the entries whose wait is over.
inline bool PortStreamShortageHeld(PortStreamShortage *state, int index, unsigned int frame)
{
    for (unsigned int i = 0; i < state->held;) {
        // Unsigned, so a frame counter that started again ends the wait too.
        if (state->untilFrame[i] - frame - 1u >= PORT_STREAM_SHORTAGE_FRAMES) {
            state->held--;
            state->index[i] = state->index[state->held];
            state->untilFrame[i] = state->untilFrame[state->held];
            continue;
        }
        if (state->index[i] == index)
            return true;
        i++;
    }
    return false;
}

// Starts the file's wait; with a full table, the oldest entry gives way.
inline void PortStreamShortageHold(PortStreamShortage *state, int index, unsigned int frame)
{
    unsigned int slot = 0;
    if (PortStreamShortageHeld(state, index, frame)) {
        while (state->index[slot] != index)
            slot++;
    } else if (state->held < PORT_STREAM_SHORTAGE_FILES) {
        slot = state->held++;
    } else {
        for (unsigned int i = 1; i < PORT_STREAM_SHORTAGE_FILES; i++)
            if (state->untilFrame[i] - frame < state->untilFrame[slot] - frame)
                slot = i;
    }
    state->index[slot] = index;
    state->untilFrame[slot] = frame + PORT_STREAM_SHORTAGE_FRAMES;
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
