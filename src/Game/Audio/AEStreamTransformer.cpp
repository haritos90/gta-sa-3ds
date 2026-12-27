#include "AEStreamTransformer.h"
#include <stdint.h>
#include <string.h>

void CAEStreamTransformer::Initialise()
{
    unsigned char temp[AE_STREAM_KEY_SIZE] = {0xea, 0x3b, 0xc6, 0xa2, 0x9e, 0xad, 0x12, 0xf4,
                              0x40, 0xb9, 0xdd, 0x28, 0x91, 0xe5, 0xf1, 0xfe};

    for (int i = 0; i < AE_STREAM_KEY_SIZE; i++)
    {
        key[i] = temp[i] ^ i;
    }
}

void CAEStreamTransformer::TransformBuffer(void *buffer, unsigned long bufferSize, unsigned long virtualOffset)
{
    unsigned char *bytes = (unsigned char *)buffer;
    unsigned long i = 0;
    unsigned long offset = virtualOffset;

    while (i < bufferSize && (((uintptr_t)(bytes + i)) & 3u) != 0u)
    {
        bytes[i] ^= key[offset & (AE_STREAM_KEY_SIZE - 1)];
        i++;
        offset++;
    }

    if (bufferSize - i >= 4)
    {
        unsigned char rotated[AE_STREAM_KEY_SIZE];
        unsigned long phase = offset & (AE_STREAM_KEY_SIZE - 1);
        for (unsigned long k = 0; k < AE_STREAM_KEY_SIZE; k++)
            rotated[k] = key[(phase + k) & (AE_STREAM_KEY_SIZE - 1)];
        uint32_t wkey[4];
        memcpy(wkey, rotated, sizeof(wkey));
        uint32_t *words = (uint32_t *)(bytes + i);
        unsigned long wordCount = (bufferSize - i) >> 2;
        unsigned long w = 0;
        for (; w + 4 <= wordCount; w += 4)
        {
            words[w] ^= wkey[0];
            words[w + 1] ^= wkey[1];
            words[w + 2] ^= wkey[2];
            words[w + 3] ^= wkey[3];
        }
        for (; w < wordCount; w++)
            words[w] ^= wkey[w & 3u];
        unsigned long doneBytes = wordCount << 2;
        i += doneBytes;
        offset += doneBytes;
    }

    while (i < bufferSize)
    {
        bytes[i] ^= key[offset & (AE_STREAM_KEY_SIZE - 1)];
        i++;
        offset++;
    }
}
