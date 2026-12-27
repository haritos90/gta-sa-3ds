// Host unit tests for lock-free audio cursor seqlock snapshot coherence.
#include "audio_cursor_3ds.h"

#include <pthread.h>
#include <stdint.h>
#include <stdio.h>

namespace {

int failures;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            printf("FAIL line %d: %s\n", __LINE__, #condition);                                                        \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

struct StressContext {
    PortAudioCursorSeq seq;
    volatile int stop;
    unsigned int iterations;
};

void *WriterThread(void *raw)
{
    StressContext *ctx = (StressContext *)raw;
    for (unsigned int i = 1; i <= ctx->iterations; i++) {
        uint32_t cursor = i * 4u;
        uint32_t block = i;
        bool playing = (i & 1u) != 0u;
        bool looping = (i & 2u) != 0u;
        ctx->seq.Publish(cursor, block, playing, looping);
    }
    __atomic_store_n(&ctx->stop, 1, __ATOMIC_RELEASE);
    return NULL;
}

void TestBasicAndFallback()
{
    PortAudioCursorSeq seq;
    seq.Init();
    PortAudioCursorSnapshot snap;
    uint32_t ver = 99u;
    CHECK(seq.TryRead(&snap, &ver));
    CHECK(ver == 0u && snap.cursorBytes == 0u && snap.mixedBlock == 0u && !snap.playing && !snap.looping);

    seq.Publish(2048u, 7u, true, true);
    CHECK(seq.TryRead(&snap, &ver));
    CHECK(ver == 2u && snap.cursorBytes == 2048u && snap.mixedBlock == 7u && snap.playing && snap.looping);
    CHECK(seq.Sequence() == 2u);

    seq.Publish(0u, 8u, false, false);
    CHECK(seq.TryRead(&snap, &ver));
    CHECK(ver == 4u && snap.cursorBytes == 0u && snap.mixedBlock == 8u && !snap.playing && !snap.looping);

    // An odd sequence number simulates a preempted writer; TryRead must bail out cleanly.
    seq.seq = 5u;
    CHECK(!seq.TryRead(&snap, &ver, 4u));
}

void TestConcurrentCoherence()
{
    StressContext ctx;
    ctx.seq.Init();
    ctx.stop = 0;
    ctx.iterations = 200000u;

    pthread_t writer;
    CHECK(pthread_create(&writer, NULL, WriterThread, &ctx) == 0);

    unsigned int reads = 0u;
    unsigned int torn = 0u;
    uint32_t lastBlock = 0u;
    while (!__atomic_load_n(&ctx.stop, __ATOMIC_ACQUIRE) || reads < 1000u) {
        PortAudioCursorSnapshot snap;
        uint32_t ver = 0u;
        if (!ctx.seq.TryRead(&snap, &ver, 16u))
            continue;
        reads++;
        uint32_t expectedCursor = snap.mixedBlock * 4u;
        bool expectedPlaying = (snap.mixedBlock & 1u) != 0u;
        bool expectedLooping = (snap.mixedBlock & 2u) != 0u;
        if (snap.cursorBytes != expectedCursor || snap.playing != expectedPlaying ||
            snap.looping != expectedLooping || snap.mixedBlock < lastBlock || (ver & 1u) != 0u) {
            torn++;
            break;
        }
        lastBlock = snap.mixedBlock;
    }

    pthread_join(writer, NULL);
    CHECK(reads >= 1000u);
    CHECK(torn == 0u);

    PortAudioCursorSnapshot finalSnap;
    CHECK(ctx.seq.TryRead(&finalSnap));
    CHECK(finalSnap.mixedBlock == ctx.iterations);
    CHECK(finalSnap.cursorBytes == ctx.iterations * 4u);
}

}  // namespace

int main()
{
    TestBasicAndFallback();
    TestConcurrentCoherence();
    if (failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("audio_cursor_3ds: all checks passed\n");
    return 0;
}
