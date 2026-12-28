#include "local_lights_3ds.h"
#include "local_light_cleanup_3ds.h"
#include "far_records_3ds.h"

#include <stdio.h>

namespace {
RpWorld *cleanupWorld;
int cleanupStep;
char cleanupOrder[4];
}

extern "C" RpWorld *RpLightGetWorld(const RpLight *)
{
    return cleanupWorld;
}
extern "C" RpWorld *RpWorldRemoveLight(RpWorld *world, RpLight *)
{
    cleanupOrder[cleanupStep++] = 'W';
    cleanupWorld = NULL;
    return world;
}
extern "C" RwBool RpLightDestroy(RpLight *)
{
    cleanupOrder[cleanupStep++] = 'L';
    return TRUE;
}
extern "C" RwBool RwFrameDestroy(RwFrame *)
{
    cleanupOrder[cleanupStep++] = 'F';
    return TRUE;
}

namespace {

int failures;
#define CHECK(condition) do { if (!(condition)) { printf("FAIL line %d: %s\n", __LINE__, #condition); failures++; } } while (0)

bool Near(float a, float b, float epsilon = 0.0001f)
{
    return fabsf(a - b) <= epsilon;
}

PortLocalLight Light(float distance, float radius)
{
    PortLocalLight light = {};
    light.position[2] = -distance;
    light.position[3] = 1.0f / radius;
    light.color[3] = 1.0f;
    return light;
}

void CheckIndependentFactors()
{
    float vertex[3] = {0.0f, 0.0f, 0.0f};
    float normal[3] = {0.0f, 0.0f, -1.0f};
    CHECK(Near(PortLocalLightFactor(Light(2.5f, 10.0f), vertex, normal), 0.75f));
    CHECK(Near(PortLocalLightFactor(Light(5.0f, 10.0f), vertex, normal), 0.5f));
    CHECK(Near(PortLocalLightFactor(Light(10.0f, 10.0f), vertex, normal), 0.0f));
    CHECK(Near(PortLocalLightFactor(Light(12.0f, 10.0f), vertex, normal), 0.0f));
    normal[2] = 1.0f;
    CHECK(Near(PortLocalLightFactor(Light(5.0f, 10.0f), vertex, normal), 0.0f));
    CHECK(Near(PortLocalLightFactor(Light(0.0f, 10.0f), vertex, normal), 0.0f));
}

void CheckCones()
{
    float scale, offset;
    PortLocalCone(true, 3.14159265358979f / 3.0f, &scale, &offset);
    CHECK(Near(scale * 1.0f + offset, 500.0f, 0.01f));
    CHECK(Near(scale * 0.6f + offset, 100.0f, 0.01f));
    CHECK(Near(scale * 0.5f + offset, 0.0f, 0.01f));
    PortLocalCone(false, 3.14159265358979f / 3.0f, &scale, &offset);
    CHECK(Near(scale * 1.0f + offset, 1.0f));
    CHECK(Near(scale * 0.75f + offset, 0.5f));
    CHECK(Near(scale * 0.5f + offset, 0.0f));
    PortLocalCone(false, 0.0001f, &scale, &offset);
    CHECK(Near(scale, 1000.0f));
}

void CheckNormals()
{
    float view[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    float model[3][3] = {{2, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    float normal[3][3];
    PortCameraNormalMatrix(view, model, normal);
    float input[3] = {1, 1, 0};
    float transformed[3];
    PortCameraVector(normal, input, transformed);
    float length = sqrtf(PortLocalDot(transformed, transformed));
    CHECK(Near(transformed[0] / length, 0.4472136f));
    CHECK(Near(transformed[1] / length, 0.8944272f));
    // Each rigid part or wheel uses its own inverse-transpose rows
    float wheel[3][3] = {{1, 0, 0}, {0, 3, 0}, {0, 0, 2}};
    PortCameraNormalMatrix(view, wheel, normal);
    CHECK(Near(normal[0][0], 1.0f));
    CHECK(Near(normal[1][1], 1.0f / 3.0f));
    CHECK(Near(normal[2][2], 0.5f));
    float singular[3][3] = {};
    PortCameraNormalMatrix(view, singular, normal);
    CHECK(Near(normal[0][0], 1.0f) && Near(normal[1][1], 1.0f) && Near(normal[2][2], 1.0f));
}

void CheckBoundsAndRecords()
{
    PortLocalLight lights[PORT_MAX_LOCALS] = {};
    int count = 0, dropped = 0;
    for (int i = 0; i < 6; i++) {
        PortLocalLight light = Light((float)i + 1.0f, 10.0f);
        light.color[0] = (float)i;
        PortAppendLocal(lights, count, dropped, light);
    }
    CHECK(count == 3 && dropped == 3);
    CHECK(lights[0].color[0] == 0.0f && lights[2].color[0] == 2.0f);
    unsigned char storage[512];
    PortFarRecords records = {storage, sizeof(storage), 0};
    CHECK(PortFarRecordsAppend(records, 42, lights, sizeof(lights)));
    size_t cursor = 0;
    uint32_t tag, bytes;
    const void *data;
    CHECK(PortFarRecordsRead(records, &cursor, &tag, &data, &bytes));
    CHECK(tag == 42 && bytes == sizeof(lights) && memcmp(data, lights, sizeof(lights)) == 0);
    CHECK(cursor == records.used && !PortFarRecordsRead(records, &cursor, &tag, &data, &bytes));
}

void CheckCleanup()
{
    RpLight light;
    RwFrame frame;
    for (int cycle = 0; cycle < 3; cycle++) {
        cleanupWorld = (RpWorld *)&light;
        cleanupStep = 0;
        memset(cleanupOrder, 0, sizeof(cleanupOrder));
        PortDestroyLocalLight(&light, &frame);
        CHECK(cleanupStep == 3 && strcmp(cleanupOrder, "WLF") == 0 && cleanupWorld == NULL);
    }
    cleanupStep = 0;
    memset(cleanupOrder, 0, sizeof(cleanupOrder));
    PortDestroyLocalLight(&light, &frame);
    CHECK(cleanupStep == 2 && strcmp(cleanupOrder, "LF") == 0);
}

void CheckCameraTransformAndCache()
{
    const float view[3][3] = {{0.0f, 1.0f, 0.0f}, {-1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
    const float origin[3] = {10.0f, 20.0f, 30.0f};
    PortLocalLight src = {};
    src.position[0] = 13.0f;
    src.position[1] = 24.0f;
    src.position[2] = 25.0f;
    src.position[3] = 0.1f;
    src.direction[0] = 3.0f;
    src.direction[1] = 4.0f;
    src.direction[2] = 0.0f;
    src.direction[3] = 2.0f;
    src.color[0] = 0.5f;
    src.color[1] = 0.6f;
    src.color[2] = 0.7f;
    src.color[3] = -0.5f;
    PortLocalLight dst = {};
    PortLocalLightTransformCamera(view, origin, src, &dst);
    CHECK(Near(dst.position[0], 4.0f) && Near(dst.position[1], -3.0f) && Near(dst.position[2], -5.0f));
    CHECK(Near(dst.position[3], 0.1f));
    CHECK(Near(dst.direction[0], 0.8f) && Near(dst.direction[1], -0.6f) && Near(dst.direction[2], 0.0f));
    CHECK(Near(dst.direction[3], 2.0f));
    CHECK(Near(dst.color[0], 0.5f) && Near(dst.color[1], 0.6f) && Near(dst.color[2], 0.7f) &&
          Near(dst.color[3], -0.5f));

    // Zero direction stays zero for point lights without producing NaN.
    PortLocalLight point = src;
    point.direction[0] = point.direction[1] = point.direction[2] = 0.0f;
    PortLocalLightTransformCamera(view, origin, point, &dst);
    CHECK(dst.direction[0] == 0.0f && dst.direction[1] == 0.0f && dst.direction[2] == 0.0f);

    // 32-entry 2-way cache keys on (light, viewSerial, generation) and prefers stale eviction.
    PortLocalLightCacheEntry cache[PORT_LOCAL_CACHE_SIZE];
    memset(cache, 0, sizeof(cache));
    const uintptr_t baseAddr = 0x10000u;
    const void *l0 = (const void *)baseAddr;
    // Flipping bits 4 and 9 preserves ((key >> 4) ^ (key >> 9)) & 15, forcing set collision.
    const void *l1 = (const void *)(baseAddr ^ 0x210u);
    const void *l2 = (const void *)(baseAddr ^ 0x420u);
    CHECK(PortLocalLightCacheBase(l0) == PortLocalLightCacheBase(l1));
    CHECK(PortLocalLightCacheBase(l0) == PortLocalLightCacheBase(l2));
    CHECK(PortLocalLightCacheFind(cache, l0, 1u, 10u) == NULL);

    const float pos0[3] = {1.0f, 2.0f, 3.0f};
    const float pos1[3] = {4.0f, 5.0f, 6.0f};
    const float pos2[3] = {7.0f, 8.0f, 9.0f};
    PortLocalLightCacheStore(cache, l0, 1u, 10u, pos0, 5.0f, dst);
    const PortLocalLightCacheEntry *hit = PortLocalLightCacheFind(cache, l0, 1u, 10u);
    CHECK(hit != NULL && Near(hit->worldPos[0], 1.0f) && Near(hit->radius, 5.0f) && Near(hit->radiusSq, 25.0f));
    CHECK(PortLocalLightCacheFind(cache, l0, 2u, 10u) == NULL);
    CHECK(PortLocalLightCacheFind(cache, l0, 1u, 11u) == NULL);

    // Updating the same light overwrites its existing way instead of using both ways.
    const float pos0b[3] = {2.0f, 3.0f, 4.0f};
    PortLocalLightCacheStore(cache, l0, 1u, 11u, pos0b, 6.0f, dst);
    const unsigned base = PortLocalLightCacheBase(l0);
    CHECK(cache[base].valid && !cache[base + 1u].valid);
    hit = PortLocalLightCacheFind(cache, l0, 1u, 11u);
    CHECK(hit != NULL && Near(hit->radiusSq, 36.0f));

    // Two colliding keys in the same view occupy both ways simultaneously.
    PortLocalLightCacheStore(cache, l1, 1u, 11u, pos1, 7.0f, dst);
    CHECK(PortLocalLightCacheFind(cache, l0, 1u, 11u) != NULL);
    CHECK(PortLocalLightCacheFind(cache, l1, 1u, 11u) != NULL);

    // Third colliding key evicts one way and stays resident.
    PortLocalLightCacheStore(cache, l2, 1u, 11u, pos2, 8.0f, dst);
    CHECK(PortLocalLightCacheFind(cache, l2, 1u, 11u) != NULL);
    CHECK(PortLocalLightCacheFind(cache, l1, 1u, 11u) != NULL);

    // In a new view, storing l0 evicts the stale way belonging to the old view.
    PortLocalLightCacheStore(cache, l1, 2u, 11u, pos1, 7.0f, dst);
    PortLocalLightCacheStore(cache, l0, 2u, 11u, pos0, 5.0f, dst);
    CHECK(PortLocalLightCacheFind(cache, l1, 2u, 11u) != NULL);
    CHECK(PortLocalLightCacheFind(cache, l0, 2u, 11u) != NULL);
}

} // namespace

int main()
{
    CheckIndependentFactors();
    CheckCones();
    CheckNormals();
    CheckBoundsAndRecords();
    CheckCleanup();
    CheckCameraTransformAndCache();
    if (failures)
        fprintf(stderr, "%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
