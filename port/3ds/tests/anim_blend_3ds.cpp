// Host unit test verifying precomputed partial-association masks produce bit-exact blend sums.
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace {

const int MAX_ASSOC = 12;
const int NUM_BONES = 32;

int failures;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            printf("FAIL line %d: %s\n", __LINE__, #condition);                                                        \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

struct MockAssoc {
    bool isPartial;
    bool isUser3;
    float blendAmount;
    bool hasSeq[NUM_BONES];
};

bool FloatsBitEqual(float a, float b)
{
    uint32_t ba = 0, bb = 0;
    memcpy(&ba, &a, sizeof(ba));
    memcpy(&bb, &b, sizeof(bb));
    return ba == bb;
}

void VerifyCase(const MockAssoc *assocs, int count, bool includePartial)
{
    int partialIndices[MAX_ASSOC];
    float partialAmounts[MAX_ASSOC];
    uint32_t partialUser3Mask = 0u;
    int partialCount = 0;
    for (int i = 0; i < count; i++) {
        if (assocs[i].isPartial) {
            partialIndices[partialCount] = i;
            partialAmounts[partialCount] = assocs[i].blendAmount;
            if (assocs[i].isUser3)
                partialUser3Mask |= (1u << i);
            partialCount++;
        }
    }

    for (int b = 0; b < NUM_BONES; b++) {
        float stock = 0.0f;
        float stockVel = 0.0f;
        if (includePartial) {
            for (int i = 0; i < count; i++) {
                if (assocs[i].hasSeq[b] && assocs[i].isPartial) {
                    stock += assocs[i].blendAmount;
                    if (!assocs[i].isUser3)
                        stockVel += assocs[i].blendAmount;
                }
            }
        }
        float fast = 0.0f;
        float fastVel = 0.0f;
        if (includePartial) {
            for (int p = 0; p < partialCount; p++) {
                const int slot = partialIndices[p];
                if (assocs[slot].hasSeq[b]) {
                    fast += partialAmounts[p];
                    if (!(partialUser3Mask & (1u << slot)))
                        fastVel += partialAmounts[p];
                }
            }
        }
        CHECK(FloatsBitEqual(stock, fast));
        CHECK(FloatsBitEqual(stockVel, fastVel));
    }
}

}  // namespace

int main()
{
    MockAssoc assocs[5];
    memset(assocs, 0, sizeof(assocs));
    for (int b = 0; b < NUM_BONES; b++) {
        assocs[0].hasSeq[b] = true;
        assocs[1].hasSeq[b] = (b % 2) == 0;
        assocs[2].hasSeq[b] = (b % 3) == 0;
        assocs[3].hasSeq[b] = b > 10;
        assocs[4].hasSeq[b] = (b & 4) != 0;
    }
    assocs[0].isPartial = false;
    assocs[0].blendAmount = 1.0f;
    assocs[1].isPartial = true;
    assocs[1].blendAmount = 0.35f;
    assocs[2].isPartial = true;
    assocs[2].isUser3 = true;
    assocs[2].blendAmount = 0.2f;
    assocs[3].isPartial = false;
    assocs[3].blendAmount = 0.7f;
    assocs[4].isPartial = true;
    assocs[4].blendAmount = 0.125f;

    VerifyCase(assocs, 5, true);
    VerifyCase(assocs, 5, false);

    // Verify all non-partial case yields zero partial work and identical sums.
    assocs[1].isPartial = false;
    assocs[2].isPartial = false;
    assocs[4].isPartial = false;
    VerifyCase(assocs, 5, true);

    if (failures) {
        printf("%d checks failed\n", failures);
        return 1;
    }
    printf("anim blend: all checks passed\n");
    return 0;
}
