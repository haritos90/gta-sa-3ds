#ifndef GTASA_3DS_TEXTURE_RETRY_H
#define GTASA_3DS_TEXTURE_RETRY_H

#include <stddef.h>
#include <stdint.h>

// Frames between a failed attempt and the next one, and the most that a caller may set
#define GTASA_3DS_TEXTURE_RETRY_FRAMES 30u
#define GTASA_3DS_TEXTURE_RETRY_MOST_FRAMES 300u

// Paces new attempts at textures that found no memory:
// - one attempt a frame while they succeed
// - none while the texture pool lacks the room
struct PortTextureRetry {
    uint32_t nextFrame;
};

inline bool PortTextureRetryDue(const PortTextureRetry &retry, uint32_t frame, size_t bytes, size_t freeBytes)
{
    // A frame counter that a new game set back does not hold the retry.
    uint32_t wait = retry.nextFrame - frame;
    return freeBytes >= bytes && (wait == 0 || wait > GTASA_3DS_TEXTURE_RETRY_MOST_FRAMES);
}

inline void PortTextureRetryHold(PortTextureRetry &retry, uint32_t frame, uint32_t frames)
{
    retry.nextFrame = frame + frames;
}

inline void PortTextureRetryDone(PortTextureRetry &retry, uint32_t frame, bool made)
{
    PortTextureRetryHold(retry, frame, made ? 1u : GTASA_3DS_TEXTURE_RETRY_FRAMES);
}

#endif
