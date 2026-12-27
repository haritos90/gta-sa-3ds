#ifndef GTASA_3DS_AUDIO_CURSOR_H
#define GTASA_3DS_AUDIO_CURSOR_H

#include <stddef.h>
#include <stdint.h>

struct PortAudioCursorSnapshot {
    uint32_t cursorBytes;
    uint32_t mixedBlock;
    bool playing;
    bool looping;
};

// Lock-free seqlock snapshot for audio playback cursor and buffer status queries.
// Writers must be serialized by the buffer lock; readers retry briefly and fall back on preemption.
struct PortAudioCursorSeq {
    volatile uint32_t seq;
    volatile uint32_t cursorBytes;
    volatile uint32_t mixedBlock;
    volatile uint8_t playing;
    volatile uint8_t looping;

    void Init()
    {
        seq = 0u;
        cursorBytes = 0u;
        mixedBlock = 0u;
        playing = 0u;
        looping = 0u;
    }

    void Publish(uint32_t cursor, uint32_t block, bool isPlaying, bool isLooping)
    {
        uint32_t current = seq;
        seq = current + 1u;
        __sync_synchronize();
        cursorBytes = cursor;
        mixedBlock = block;
        playing = isPlaying ? 1u : 0u;
        looping = isLooping ? 1u : 0u;
        __sync_synchronize();
        seq = current + 2u;
    }

    // Read a coherent snapshot without locking; returns false if a write stayed active.
    bool TryRead(PortAudioCursorSnapshot *out, uint32_t *seqOut = NULL, unsigned maxAttempts = 8u) const
    {
        for (unsigned attempt = 0; attempt < maxAttempts; attempt++) {
            uint32_t s1 = seq;
            if (s1 & 1u)
                continue;
            __sync_synchronize();
            uint32_t cursor = cursorBytes;
            uint32_t block = mixedBlock;
            bool isPlaying = playing != 0u;
            bool isLooping = looping != 0u;
            __sync_synchronize();
            uint32_t s2 = seq;
            if (s1 == s2) {
                out->cursorBytes = cursor;
                out->mixedBlock = block;
                out->playing = isPlaying;
                out->looping = isLooping;
                if (seqOut)
                    *seqOut = s1;
                return true;
            }
        }
        return false;
    }

    uint32_t Sequence() const
    {
        __sync_synchronize();
        return seq;
    }
};

#endif
