#ifndef GTASA_3DS_PS2_DIST_H
#define GTASA_3DS_PS2_DIST_H

// City far-clip modifier boxes carried by the PS2 seabed map data.
const int PORT_PS2_FAR_CLIP_BOX_COUNT = 8;
// Minimum near-sector scan reach in metres so nearby rooms and buildings stay visible.
const float PORT_PS2_SECTOR_SCAN_MIN = 120.0f;

struct PortPs2TimeCycleBox {
    float minX, minY, minZ;
    float maxX, maxY, maxZ;
    short farClip;
    // LOD multiplier scaled by 32 to match CTimeCycleBox storage.
    unsigned char lodMult;
    float range;
};

const PortPs2TimeCycleBox *PortPs2FarClipBoxes(int *count);
bool PortPs2BoxMatches(const PortPs2TimeCycleBox &box, float minX, float minY, float minZ, float maxX, float maxY,
                       float maxZ, float range);
float PortPs2BoxStrength(const PortPs2TimeCycleBox &box, float x, float y, float z);
// Apply the PS2 city far-clip and LOD boxes, skipping boxes already present in skipMask.
void PortPs2ApplyFarClipBoxes(float x, float y, float z, unsigned skipMask, float *farClip, float *lodMult);

// True when the active world-limits preset or runtime override enables city far-clip boxes.
bool PortPs2FarClipActive();
void PortPs2FarClipSetTrial(bool enabled);

// True when the active world-limits preset or runtime override enables PS2 visibility thresholds.
bool PortPs2VisibilityActive();
void PortPs2VisibilitySetTrial(bool enabled);
// Remove PC squared-distance doubling from the six vehicle and ped visibility thresholds.
void PortPs2ApplyVisibilityScale(float *vehMultiPass, float *vehLod0, float *vehLod1, float *bigVehLod0, float *pedLod,
                                 float *pedFade);

// True when PS2 far-clip boxes or a reduced draw-distance scale allow shrinking near sector scans.
bool PortPs2SectorScanClampActive();
float PortPs2ClampSectorScanDist(float scanDist, float farClipPlane, float drawDistScale);

// Restore runtime overrides back to following the active world-limits setting.
void PortPs2DistResetTrials();

#endif
