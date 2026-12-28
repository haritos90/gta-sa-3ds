#include "ps2_dist_3ds.h"

#include "draw_distance_3ds.h"
#include "settings_presets_3ds.h"

#include <math.h>
#include <stddef.h>

namespace {

// Exact PS2 seabed timecycle boxes: Los Santos, Las Venturas, San Fierro, Palomino Creek,
// Montgomery, San Fierro Downtown, San Fierro Northwest, and Flint County.
const PortPs2TimeCycleBox PS2_FAR_CLIP_BOXES[PORT_PS2_FAR_CLIP_BOX_COUNT] = {
    {6.2478f, -2892.36f, -158.185f, 2997.18f, -766.354f, 141.815f, 450, 32, 350.0f},
    {532.768f, 742.559f, -39.3255f, 2932.84f, 2803.39f, 260.674f, 550, 32, 350.0f},
    {-2969.91f, -980.713f, -133.391f, -1675.44f, 1555.12f, 140.909f, 550, 32, 250.0f},
    {2103.31f, -12.2417f, 0.0f, 2583.41f, 309.758f, 100.0f, 850, 32, 250.0f},
    {1029.24f, -23.6125f, 0.0f, 1509.34f, 298.388f, 100.0f, 850, 32, 250.0f},
    {-2110.79f, -84.827f, -96.3997f, -1910.79f, 675.173f, 52.6743f, 450, 32, 150.0f},
    {-2836.4f, 860.261f, -92.9883f, -2636.4f, 1342.18f, 56.0855f, 450, 32, 150.0f},
    {-1451.74f, -1842.4f, -11.5075f, -811.741f, -760.216f, 180.992f, 1000, 28, 100.0f},
};

const float BOX_MATCH_EPSILON = 1.0f;

// Negative follows the active world-limits setting; 0 forces off and 1 forces on.
int farClipTrial = -1;
int visibilityTrial = -1;

void FindBox(float x, float y, float z, unsigned skipMask, bool lodOnly, bool farClipOnly, int excludeIndex,
             int *outIndex, float *outStrength)
{
    int bestIndex = -1;
    float bestStrength = 0.0f;
    for (int i = 0; i < PORT_PS2_FAR_CLIP_BOX_COUNT; i++) {
        if ((skipMask & (1u << i)) != 0u || i == excludeIndex)
            continue;
        const PortPs2TimeCycleBox &box = PS2_FAR_CLIP_BOXES[i];
        if (lodOnly && box.lodMult == 32)
            continue;
        if (farClipOnly && box.farClip == 0)
            continue;
        const float strength = PortPs2BoxStrength(box, x, y, z);
        if (strength >= 1.0f) {
            bestIndex = i;
            bestStrength = 1.0f;
        } else if (strength > bestStrength) {
            bestIndex = i;
            bestStrength = strength;
        }
    }
    *outIndex = bestIndex;
    *outStrength = bestStrength;
}

}  // namespace

const PortPs2TimeCycleBox *PortPs2FarClipBoxes(int *count)
{
    if (count)
        *count = PORT_PS2_FAR_CLIP_BOX_COUNT;
    return PS2_FAR_CLIP_BOXES;
}

bool PortPs2BoxMatches(const PortPs2TimeCycleBox &box, float minX, float minY, float minZ, float maxX, float maxY,
                       float maxZ, float range)
{
    return fabsf(box.minX - minX) <= BOX_MATCH_EPSILON && fabsf(box.minY - minY) <= BOX_MATCH_EPSILON &&
           fabsf(box.minZ - minZ) <= BOX_MATCH_EPSILON && fabsf(box.maxX - maxX) <= BOX_MATCH_EPSILON &&
           fabsf(box.maxY - maxY) <= BOX_MATCH_EPSILON && fabsf(box.maxZ - maxZ) <= BOX_MATCH_EPSILON &&
           fabsf(box.range - range) <= BOX_MATCH_EPSILON;
}

float PortPs2BoxStrength(const PortPs2TimeCycleBox &box, float x, float y, float z)
{
    const float range = box.range;
    if (range <= 0.0f)
        return 0.0f;
    if (box.minX - range > x || box.minY - range > y || box.minZ - range / 3.0f > z || box.maxX + range < x ||
        box.maxY + range < y || box.maxZ + range / 3.0f < z)
        return 0.0f;

    float distX = 0.0f;
    if (x > box.maxX)
        distX = x - box.maxX;
    else if (x < box.minX)
        distX = box.minX - x;

    float distY = 0.0f;
    if (y > box.maxY)
        distY = y - box.maxY;
    else if (y < box.minY)
        distY = box.minY - y;

    float distZ = 0.0f;
    if (z > box.maxZ)
        distZ = z - box.maxZ;
    else if (z < box.minZ)
        distZ = box.minZ - z;
    distZ *= 3.0f;

    const float distance = sqrtf(distX * distX + distY * distY + distZ * distZ);
    if (distance <= 0.0f)
        return 1.0f;
    const float strength = 1.0f - distance / range;
    return strength > 0.0f ? strength : 0.0f;
}

void PortPs2ApplyFarClipBoxes(float x, float y, float z, unsigned skipMask, float *farClip, float *lodMult)
{
    if (lodMult) {
        int lodIndex = -1;
        float lodStrength = 0.0f;
        FindBox(x, y, z, skipMask, true, false, -1, &lodIndex, &lodStrength);
        if (lodIndex >= 0) {
            const float boxLod = PS2_FAR_CLIP_BOXES[lodIndex].lodMult / 32.0f;
            *lodMult = boxLod * lodStrength + (*lodMult) * (1.0f - lodStrength);
        }
    }

    if (!farClip)
        return;

    int boxIndex[2] = {-1, -1};
    float boxStrength[2] = {0.0f, 0.0f};
    FindBox(x, y, z, skipMask, false, true, -1, &boxIndex[0], &boxStrength[0]);
    if (boxIndex[0] >= 0) {
        FindBox(x, y, z, skipMask, false, true, boxIndex[0], &boxIndex[1], &boxStrength[1]);
        if (boxIndex[1] >= 0) {
            const PortPs2TimeCycleBox &first = PS2_FAR_CLIP_BOXES[boxIndex[0]];
            const PortPs2TimeCycleBox &second = PS2_FAR_CLIP_BOXES[boxIndex[1]];
            // Evaluate the wider box before a nested narrower city box.
            if (first.maxX - first.minX < second.maxX - second.minX) {
                const int tempIndex = boxIndex[0];
                boxIndex[0] = boxIndex[1];
                boxIndex[1] = tempIndex;
                const float tempStrength = boxStrength[0];
                boxStrength[0] = boxStrength[1];
                boxStrength[1] = tempStrength;
            }
        }
    }

    for (int i = 0; i < 2; i++) {
        if (boxIndex[i] < 0)
            continue;
        const float limit = (float)PS2_FAR_CLIP_BOXES[boxIndex[i]].farClip;
        const float target = *farClip > limit ? limit : *farClip;
        *farClip = (*farClip) * (1.0f - boxStrength[i]) + target * boxStrength[i];
    }
}

bool PortPs2FarClipActive()
{
    if (farClipTrial >= 0)
        return farClipTrial != 0;
    return PortSettingsActiveWorldLimits().ps2FarClip;
}

void PortPs2FarClipSetTrial(bool enabled)
{
    farClipTrial = enabled ? 1 : 0;
}

bool PortPs2VisibilityActive()
{
    if (visibilityTrial >= 0)
        return visibilityTrial != 0;
    return PortSettingsActiveWorldLimits().ps2VisDist;
}

void PortPs2VisibilitySetTrial(bool enabled)
{
    visibilityTrial = enabled ? 1 : 0;
}

void PortPs2ApplyVisibilityScale(float *vehMultiPass, float *vehLod0, float *vehLod1, float *bigVehLod0, float *pedLod,
                                 float *pedFade)
{
    *vehMultiPass *= 0.5f;
    *vehLod0 *= 0.5f;
    *vehLod1 *= 0.5f;
    *bigVehLod0 *= 0.5f;
    *pedLod *= 0.5f;
    *pedFade *= 0.5f;
}

bool PortPs2SectorScanClampActive()
{
    return PortPs2FarClipActive() || PortSettingsGetLiveDrawDistanceWorldScale() < 1.0f ||
           PortDrawDistanceScale() < 1.0f;
}

float PortPs2ClampSectorScanDist(float scanDist, float farClipPlane, float drawDistScale)
{
    float clamped = scanDist;
    if (drawDistScale > 0.0f && drawDistScale < 1.0f)
        clamped *= drawDistScale;
    if (farClipPlane < clamped)
        clamped = farClipPlane;
    if (clamped < PORT_PS2_SECTOR_SCAN_MIN)
        clamped = PORT_PS2_SECTOR_SCAN_MIN;
    if (clamped > scanDist)
        clamped = scanDist;
    return clamped;
}

void PortPs2DistResetTrials()
{
    farClipTrial = -1;
    visibilityTrial = -1;
}
