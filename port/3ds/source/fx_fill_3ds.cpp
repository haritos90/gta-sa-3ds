// Particle screen-fill totals
#include "fx_fill_3ds.h"

#if defined(GTASA_3DS_COUNTERS) || defined(GTASA_3DS_TEST_HARNESS)
#include "render_stage_3ds.h"
#endif

#include <math.h>
#include <string.h>

namespace {

#ifdef GTASA_3DS_COUNTERS
// Windows: 0 periodic report, 1 snap
PortFxFillTotals fxTotals[2];
#endif
float fxFrameDrawn;
float fxHeatHazeDrawn;
// Skip individual particles covering more than 25 percent of screen.
int fxCap = 25;
// Cap total per-frame effect fill to 2.8 screenfuls by default.
int fxBudget = 28;
bool fxStereoActive = false;
// Split large normal quads from small crisp particles at 0.08 screens.
const float FX_NORMAL_SMALL_THRESHOLD = 0.08f;
// Part of the normal particles' room that large quads may use.
const float FX_LARGE_NORMAL_SHARE = 0.64f;

// Share of the frame budget kept free for flames while flames want it.
const float FX_FLAME_SHARE_OUTDOORS = 0.50f;
const float FX_FLAME_SHARE_INDOORS = 0.75f;
const float FX_FLAME_CEILING = 0.88f;
// Test override: one share everywhere without distance weights, negative when off.
float fxFlameFixedShare = -1.0f;
bool fxIndoors = false;
// Flames are near within 6 metres of the player and far beyond 10.
const float FX_FLAME_NEAR = 6.0f;
const float FX_FLAME_FAR = 10.0f;
// Part of the flame room that each group keeps, together the whole room.
// Flames on the player also keep the budget above the ceiling of the others.
const float FX_FLAME_LEAST[PORT_FX_FLAME_GROUPS] = {0.10f, 0.25f, 0.20f, 0.25f, 0.20f};
float fxPlayerX, fxPlayerY, fxPlayerZ;
// Flames are fitted to part of the share, since smoke overshoots by a quad.
const float FX_FLAME_FIT_SHARE = 0.90f;
// Smallest linear size of flame quads when their demand exceeds the share.
const float FX_FLAME_MIN_FIT = 0.50f;
// Thinning aims above the room, since slots of drawn flames are not spread evenly.
const float FX_FLAME_THIN_MARGIN = 1.20f;
float fxNormalDrawn;
// Part of the budget that smoke may draw however many flames came before it.
const float FX_SMOKE_LEAST = FX_FLAME_CEILING - FX_FLAME_SHARE_INDOORS;
// Room that flames leave for smoke, as much as it used in the frame before.
float fxSmokeReserve;
bool fxSmokeRefused;

struct FxFlames {
    float wanted;   // demand in screens, predicted from the frames before
    float average;  // demand in screens, averaged over the frames before
    float room;     // screens below the ceiling that no other group can take this frame
    float fit;      // linear size that fits the demand into the room
    float keep;     // part of the particles drawn when the smallest size is too large
    float drawn;    // screens drawn below the ceiling this frame
    float screens;  // screens asked for this frame, at full size
    float seen;     // particles examined and left out this frame
    float skipped;
};
FxFlames fxFlames[PORT_FX_FLAME_GROUPS];
// Screens that flames on the player drew from their own part above the ceiling.
float fxPlayerDrawn;

// Part of the frame budget kept for the player's spray while it is used.
const float FX_SPRAY_SHARE = 0.10f;
// Room that normal particles leave for the spray share, and its fill this frame.
float fxSprayReserve;
float fxSprayDrawn;

// Normalized [0, 1] screen bounding box of visible heat-haze mask quads.
unsigned fxHeatHazeCount = 0;
float fxHeatHazeMinX = 1.0f;
float fxHeatHazeMinY = 1.0f;
float fxHeatHazeMaxX = 0.0f;
float fxHeatHazeMaxY = 0.0f;

float EffectiveCapFraction()
{
    if (fxCap <= 0)
        return 0.0f;
    int cap = fxStereoActive ? (fxCap * 18 + 12) / 25 : fxCap;
    if (cap < 1)
        cap = 1;
    return cap / 100.0f;
}

float EffectiveBudgetScreens()
{
    if (fxBudget <= 0)
        return 0.0f;
    float budget = (float)fxBudget / 10.0f;
    return fxStereoActive ? budget * 0.60f : budget;
}

float EffectiveHeatHazeBudget()
{
    if (fxBudget <= 0)
        return 0.0f;
    return fxStereoActive ? 0.30f : 0.45f;
}

float FlameShareScreens()
{
    float share = fxIndoors ? FX_FLAME_SHARE_INDOORS : FX_FLAME_SHARE_OUTDOORS;
    return EffectiveBudgetScreens() * (fxFlameFixedShare < 0.0f ? share : fxFlameFixedShare);
}

float PlayerPartScreens()
{
    return EffectiveBudgetScreens() * (1.0f - FX_FLAME_CEILING);
}

// Demand of a flame group that its own part above the ceiling does not cover.
float SharedDemand(int group)
{
    float wanted = fxFlames[group].wanted;
    if (group == PORT_FX_FLAMES_PLAYER)
        wanted -= PlayerPartScreens();
    return wanted > 0.0f ? wanted : 0.0f;
}

// Screens that smoke keeps free for flames this frame, zero while none are in view.
// The share is for the fires, and other groups add up to their least parts.
float FlameReserve()
{
    const float share = FlameShareScreens();
    float reserve = share, wanted = 0.0f;
    for (int i = 0; i < PORT_FX_FLAME_GROUPS; i++) {
        const float shared = SharedDemand(i);
        const float least = share * FX_FLAME_LEAST[i];
        wanted += shared;
        if (i != PORT_FX_FLAMES_FAR && i != PORT_FX_FLAMES_NEAR)
            reserve += shared < least ? shared : least;
    }
    return wanted < reserve ? wanted : reserve;
}

// True when the whole budget is drawn, which no reserve can pass.
bool BudgetSpent()
{
    return fxFrameDrawn + fxPlayerDrawn >= EffectiveBudgetScreens();
}

float SprayShareScreens()
{
    return EffectiveBudgetScreens() * FX_SPRAY_SHARE;
}

// Part of the spray reserve that the share has not drawn yet this frame.
float SprayReserveLeft()
{
    return fxSprayReserve > fxSprayDrawn ? fxSprayReserve - fxSprayDrawn : 0.0f;
}

// Screens that smoke may draw in any case; the spray takes its share from them.
float SmokeLeast()
{
    float least = EffectiveBudgetScreens() * FX_SMOKE_LEAST - fxSprayReserve;
    return least > 0.0f ? least : 0.0f;
}

// True when smoke and other normal particles used their room.
// Large quads stop earlier, so that small particles retain dedicated frame budget.
bool NormalSpent(bool large)
{
    float budget = EffectiveBudgetScreens();
    if (budget <= 0.0f)
        return false;
    float share = large ? FX_LARGE_NORMAL_SHARE : 1.0f;
    float limit = budget * FX_FLAME_CEILING - FlameReserve();
    bool spent;
    if (fxNormalDrawn < SmokeLeast() * share)
        spent = BudgetSpent();
    else
        spent = fxNormalDrawn + fxSprayDrawn + SprayReserveLeft() >= limit * share ||
                fxFrameDrawn + SprayReserveLeft() >= budget * (large ? 0.50f : 0.78f);
    if (spent)
        fxSmokeRefused = true;
    return spent;
}

// Screens that smoke used one frame before, or its least part when some was refused.
float SmokeClaim()
{
    const float least = SmokeLeast();
    return fxSmokeRefused && fxNormalDrawn < least ? least : fxNormalDrawn;
}

// Linear size that fits a flame demand into its room.
float FlameFitFor(float wanted, float room)
{
    float fit = wanted > room ? sqrtf(room / wanted) : 1.0f;
    return fit < FX_FLAME_MIN_FIT ? FX_FLAME_MIN_FIT : fit;
}

void ForgetDemand()
{
    memset(fxFlames, 0, sizeof(fxFlames));
    for (int i = 0; i < PORT_FX_FLAME_GROUPS; i++)
        fxFlames[i].fit = fxFlames[i].keep = 1.0f;
    // The smoke of the last frame says nothing about another budget either.
    fxNormalDrawn = 0.0f;
    fxSmokeRefused = false;
    fxSmokeReserve = 0.0f;
    fxSprayReserve = 0.0f;
}

// Predict the next frame's flame demand from the frame just drawn.
// - skipped particles count at the average of the examined ones
// - demand rises at once and falls slowly to keep flame sizes steady
// - it ends at once with the last flame of its group
void PredictFlameDemand()
{
    for (int i = 0; i < PORT_FX_FLAME_GROUPS; i++) {
        FxFlames &group = fxFlames[i];
        float wanted = group.screens;
        if (group.seen > 0.0f)
            wanted *= 1.0f + group.skipped / group.seen;
        if (wanted <= 0.0f && group.skipped > 0.0f)
            wanted = FlameShareScreens() * 0.5f;
        // The average starts at the first frame that examined any flame of the group.
        if (wanted <= 0.0f)
            group.average = 0.0f;
        else if (group.seen > 0.0f)
            group.average += (wanted - group.average) * (group.average > 0.0f ? 0.125f : 1.0f);
        if (wanted < group.wanted && (wanted > 0.0f || group.seen > 0.0f))
            wanted = group.wanted + (wanted - group.wanted) * 0.125f;
        group.wanted = wanted > 0.001f ? wanted : 0.0f;
        group.drawn = group.screens = group.seen = group.skipped = 0.0f;
    }
}

// Screens that flames may draw this frame.
// The share is for the fires; other flames add to it what smoke left over in the frame before.
// Smoke that gave way claims its least part, else flames would keep it down.
float FlameRoom()
{
    const float share = FlameShareScreens() * FX_FLAME_FIT_SHARE;
    const float idle = EffectiveBudgetScreens() * FX_FLAME_CEILING - share - SmokeClaim() - fxSprayDrawn;
    float more = SharedDemand(PORT_FX_FLAMES_THROWER) + SharedDemand(PORT_FX_FLAMES_FLASH) +
                 SharedDemand(PORT_FX_FLAMES_PLAYER);
    if (more > idle)
        more = idle;
    return more > 0.0f ? share + more : share;
}

// Share out the room among the flame groups, and fit each into its part.
// - each group gets its least part first, or its demand when that is smaller
// - what is left goes to the groups by their unmet demand, to far flames last
void ShareFlameRoom()
{
    const float room = FlameRoom();
    float left = room, unmet = 0.0f;
    for (int i = 0; i < PORT_FX_FLAME_GROUPS; i++) {
        FxFlames &group = fxFlames[i];
        const float shared = SharedDemand(i);
        group.room = room * FX_FLAME_LEAST[i];
        if (group.room > shared)
            group.room = shared;
        left -= group.room;
        if (i != PORT_FX_FLAMES_FAR)
            unmet += shared - group.room;
        group.fit = group.keep = 1.0f;
    }
    if (room <= 0.0f)
        return;
    const float part = unmet > left ? left / unmet : 1.0f;
    for (int i = PORT_FX_FLAME_GROUPS - 1; i >= 0; i--) {
        FxFlames &group = fxFlames[i];
        float more = SharedDemand(i) - group.room;
        if (i != PORT_FX_FLAMES_FAR)
            more *= part;
        else if (more > left)
            more = left > 0.0f ? left : 0.0f;
        group.room += more;
        left -= more;
        const float all = group.room + group.wanted - SharedDemand(i);
        group.fit = FlameFitFor(group.wanted, all);
        // Thinning follows the average demand, since a peak would leave out flames for many frames.
        const float fitted = group.average * group.fit * group.fit;
        if (fitted > all * FX_FLAME_THIN_MARGIN)
            group.keep = all * FX_FLAME_THIN_MARGIN / fitted;
    }
}

bool IsFlame(int priority)
{
    return priority == PORT_FX_FILL_FLAME || priority == PORT_FX_FILL_PLAYER_FLAME ||
           priority == PORT_FX_FILL_FLASH || priority == PORT_FX_FILL_THROWER;
}

int FlameGroup(int priority, float nearness)
{
    if (priority == PORT_FX_FILL_PLAYER_FLAME)
        return PORT_FX_FLAMES_PLAYER;
    if (priority == PORT_FX_FILL_THROWER)
        return PORT_FX_FLAMES_THROWER;
    if (priority == PORT_FX_FILL_FLASH)
        return PORT_FX_FLAMES_FLASH;
    return nearness < 0.5f ? PORT_FX_FLAMES_FAR : PORT_FX_FLAMES_NEAR;
}

// Read a value of a flame's group; fires between near and far mix both groups.
float FlameValue(float FxFlames::*value, int priority, float nearness)
{
    if (priority != PORT_FX_FILL_FLAME)
        return fxFlames[FlameGroup(priority, nearness)].*value;
    const float farValue = fxFlames[PORT_FX_FLAMES_FAR].*value;
    return farValue + (fxFlames[PORT_FX_FLAMES_NEAR].*value - farValue) * nearness;
}

void AddFlame(float FxFlames::*value, int priority, float nearness, float amount)
{
    if (priority != PORT_FX_FILL_FLAME) {
        fxFlames[FlameGroup(priority, nearness)].*value += amount;
        return;
    }
    fxFlames[PORT_FX_FLAMES_NEAR].*value += amount * nearness;
    fxFlames[PORT_FX_FLAMES_FAR].*value += amount * (1.0f - nearness);
}

// True when a flame group used its room and nothing free is left.
// Free is what other groups, smoke and spray have not reserved.
bool FlameSpent(int priority, float nearness)
{
    if (EffectiveBudgetScreens() <= 0.0f)
        return false;
    const int own = FlameGroup(priority, nearness);
    // Stop at the nearest quad, else the overshoot of all groups falls on the last.
    const float half = fxFlames[own].seen > 0.0f ? fxFlames[own].drawn / fxFlames[own].seen * 0.5f : 0.0f;
    float room = fxFlames[own].room;
    // An explosion outgrows the demand of one frame before, so its least part stays open.
    const float least = FlameShareScreens() * FX_FLAME_LEAST[own];
    if (own == PORT_FX_FLAMES_FLASH && room < least)
        room = least;
    if (fxFlames[own].drawn + half < room ||
        (own == PORT_FX_FLAMES_PLAYER && fxPlayerDrawn < PlayerPartScreens()))
        return BudgetSpent();
    float reserved = SprayReserveLeft();
    if (fxSmokeReserve > fxNormalDrawn)
        reserved += fxSmokeReserve - fxNormalDrawn;
    for (int i = 0; i < PORT_FX_FLAME_GROUPS; i++)
        if (i != own && fxFlames[i].room > fxFlames[i].drawn)
            reserved += fxFlames[i].room - fxFlames[i].drawn;
    return fxFrameDrawn + reserved + half >= EffectiveBudgetScreens() * FX_FLAME_CEILING;
}

// True when the tier has no room left for a particle of any size.
bool TierSpent(int priority, float nearness)
{
    if (IsFlame(priority))
        return FlameSpent(priority, nearness);
    if (priority == PORT_FX_FILL_NORMAL)
        return NormalSpent(false);
    const bool haze = priority == PORT_FX_FILL_HEATHAZE;
    const float ceiling = haze ? EffectiveHeatHazeBudget() : EffectiveBudgetScreens() * FX_FLAME_CEILING;
    return ceiling > 0.0f && (haze ? fxHeatHazeDrawn : fxFrameDrawn) >= ceiling;
}

// True when the normal tier leaves out a quad of this size.
bool NormalRefuses(float screens)
{
    float cap = EffectiveCapFraction();
    return (cap > 0.0f && screens > cap) || NormalSpent(screens >= FX_NORMAL_SMALL_THRESHOLD);
}

#if defined(GTASA_3DS_COUNTERS) || defined(GTASA_3DS_TEST_HARNESS)
// Immediate-mode draw class accounting windows, stack, and toggle mask.
PortFxClassTotals fxClassTotals[2];
PortFxClass fxClassStack[4];
int fxClassDepth;
unsigned fxClassEnabled = (1u << PORT_FX_CLASSES) - 1;
bool fxMeter;
#endif

struct FxClipVertex {
    float p[4];
};

struct FxScreenVertex {
    float x;
    float y;
};

int ClipNear(const FxClipVertex *input, int count, FxClipVertex *output)
{
    const float epsilon = 0.0001f;
    int written = 0;
    for (int i = 0; i < count; i++) {
        const FxClipVertex &a = input[i];
        const FxClipVertex &b = input[(i + 1) % count];
        bool aInside = a.p[3] > epsilon;
        bool bInside = b.p[3] > epsilon;
        if (aInside)
            output[written++] = a;
        if (aInside != bInside) {
            float t = (epsilon - a.p[3]) / (b.p[3] - a.p[3]);
            for (int k = 0; k < 4; k++)
                output[written].p[k] = a.p[k] + t * (b.p[k] - a.p[k]);
            written++;
        }
    }
    return written;
}

int ClipScreen(const FxScreenVertex *input, int count, int axis, float edge, bool greater, FxScreenVertex *output)
{
    int written = 0;
    for (int i = 0; i < count; i++) {
        const FxScreenVertex &a = input[i];
        const FxScreenVertex &b = input[(i + 1) % count];
        float av = axis ? a.y : a.x;
        float bv = axis ? b.y : b.x;
        bool aInside = greater ? av >= edge : av <= edge;
        bool bInside = greater ? bv >= edge : bv <= edge;
        if (aInside)
            output[written++] = a;
        if (aInside != bInside) {
            float t = (edge - av) / (bv - av);
            FxScreenVertex &vertex = output[written++];
            vertex.x = a.x + t * (b.x - a.x);
            vertex.y = a.y + t * (b.y - a.y);
            if (axis)
                vertex.y = edge;
            else
                vertex.x = edge;
        }
    }
    return written;
}

#if defined(GTASA_3DS_COUNTERS) || defined(GTASA_3DS_TEST_HARNESS)
// Map each render stage enum value to its effect class.
const PortFxClass fxStageClasses[PORT_RENDER_STAGES] = {
    PORT_FX_UNCLASSED, // other
    PORT_FX_CLOUD,     // sky
    PORT_FX_WORLD,     // lists
    PORT_FX_WORLD,     // detail
    PORT_FX_WORLD,     // far
    PORT_FX_WORLD,     // vehicles
    PORT_FX_WORLD,     // characters
    PORT_FX_WORLD,     // skin
    PORT_FX_WORLD,     // alpha
    PORT_FX_WATER,     // water
    PORT_FX_GROUND,    // shadows
    PORT_FX_WORLD,     // grass
    PORT_FX_LIGHT,     // coronas
    PORT_FX_PARTICLE,  // particles
    PORT_FX_OTHER,     // effects
    PORT_FX_POST,      // post
    PORT_FX_HUD,       // hud
    PORT_FX_HUD,       // radar
    PORT_FX_HUD,       // text
    PORT_FX_UNCLASSED, // end
    PORT_FX_UNCLASSED, // im2d
    PORT_FX_HUD,       // cross
    PORT_FX_HUD,       // info
    PORT_FX_HUD,       // clock
    PORT_FX_HUD,       // bars
    PORT_FX_HUD,       // money
    PORT_FX_HUD,       // weapon
    PORT_FX_HUD,       // wanted
    PORT_FX_HUD,       // vehicle
    PORT_FX_HUD,       // timers
    PORT_FX_HUD,       // script
    PORT_FX_HUD,       // help
    PORT_FX_HUD,       // big
    PORT_FX_HUD,       // messages
    PORT_FX_HUD,       // after fade
    PORT_FX_UNCLASSED, // frame begin
    PORT_FX_UNCLASSED, // VRAM textures
    PORT_FX_UNCLASSED, // real-time shadows
    PORT_FX_UNCLASSED, // setup
    PORT_FX_UNCLASSED, // skin queue
    PORT_FX_UNCLASSED, // part tail
    PORT_FX_UNCLASSED, // bottom
    PORT_FX_UNCLASSED, // bottom begin
    PORT_FX_UNCLASSED, // bottom map
    PORT_FX_UNCLASSED, // bottom bezel
    PORT_FX_UNCLASSED, // bottom blips
    PORT_FX_UNCLASSED, // bottom chrome
    PORT_FX_UNCLASSED, // bottom text
    PORT_FX_UNCLASSED, // bottom end
};
#endif

}  // namespace

#if defined(GTASA_3DS_COUNTERS) || defined(GTASA_3DS_TEST_HARNESS)
const char *const PORT_FX_CLASS_NAMES[PORT_FX_CLASSES] = {"particle", "light", "cloud", "weather", "water", "ground",
                                                           "beam", "post", "other", "hud", "world", "unclassed"};
#endif

// Compute clipped triangle coverage as a fraction of the screen.
float PortFxTriangleScreens(const float a[4], const float b[4], const float c[4])
{
    FxClipVertex triangle[3];
    FxClipVertex near[4];
    memcpy(triangle[0].p, a, sizeof(triangle[0].p));
    memcpy(triangle[1].p, b, sizeof(triangle[1].p));
    memcpy(triangle[2].p, c, sizeof(triangle[2].p));
    int count = ClipNear(triangle, 3, near);
    if (count < 3)
        return 0.0f;

    FxScreenVertex polygon[12];
    FxScreenVertex clipped[12];
    for (int i = 0; i < count; i++) {
        polygon[i].x = near[i].p[0] / near[i].p[3];
        polygon[i].y = near[i].p[1] / near[i].p[3];
    }
    const float edges[4][2] = {{-1.0f, 1.0f}, {1.0f, 0.0f}, {-1.0f, 1.0f}, {1.0f, 0.0f}};
    for (int edge = 0; edge < 4; edge++) {
        int axis = edge / 2;
        count = ClipScreen(polygon, count, axis, edges[edge][0], edges[edge][1] != 0.0f, clipped);
        memcpy(polygon, clipped, (size_t)count * sizeof(polygon[0]));
        if (count < 3)
            return 0.0f;
    }

    float twiceArea = 0.0f;
    for (int i = 0; i < count; i++) {
        const FxScreenVertex &v = polygon[i];
        const FxScreenVertex &next = polygon[(i + 1) % count];
        twiceArea += v.x * next.y - next.x * v.y;
    }
    float area = twiceArea < 0.0f ? -twiceArea : twiceArea;
    float screens = area / 8.0f;
    if (!(screens > 0.0f))
        return 0.0f;
    return screens < 1.0f ? screens : 1.0f;
}

#if defined(GTASA_3DS_COUNTERS) || defined(GTASA_3DS_TEST_HARNESS)
PortFxClass PortFxClassForStage(int stage)
{
    return stage >= 0 && stage < PORT_RENDER_STAGES ? fxStageClasses[stage] : PORT_FX_UNCLASSED;
}

PortFxClass PortFxClassCurrent(int stage)
{
    return fxClassDepth ? fxClassStack[fxClassDepth - 1] : PortFxClassForStage(stage);
}

bool PortFxClassPush(PortFxClass cls)
{
    if (cls < 0 || cls >= PORT_FX_CLASSES || fxClassDepth == 4)
        return false;
    fxClassStack[fxClassDepth++] = cls;
    return true;
}

void PortFxClassPop()
{
    if (fxClassDepth)
        fxClassDepth--;
}

void PortFxClassSet(PortFxClass cls, bool on)
{
    if (cls < 0 || cls >= PORT_FX_CLASSES)
        return;
    if (on)
        fxClassEnabled |= 1u << cls;
    else
        fxClassEnabled &= ~(1u << cls);
}

bool PortFxClassOn(PortFxClass cls)
{
    return cls >= 0 && cls < PORT_FX_CLASSES && (fxClassEnabled & (1u << cls)) != 0;
}

void PortFxMeterSet(bool on)
{
    fxMeter = on;
}

bool PortFxMeterOn()
{
    return fxMeter;
}

bool PortFxClassDraw(PortFxClass cls, unsigned triangles)
{
    if (cls < 0 || cls >= PORT_FX_CLASSES)
        cls = PORT_FX_UNCLASSED;
    if (!PortFxClassOn(cls)) {
        for (int i = 0; i < 2; i++)
            fxClassTotals[i].classes[cls].dropped++;
        return false;
    }
    for (int i = 0; i < 2; i++) {
        fxClassTotals[i].classes[cls].draws++;
        fxClassTotals[i].classes[cls].triangles += triangles;
    }
    return true;
}

void PortFxClassFill(PortFxClass cls, float screens)
{
    if (!fxMeter || cls < 0 || cls >= PORT_FX_CLASSES)
        return;
    for (int i = 0; i < 2; i++)
        fxClassTotals[i].classes[cls].screens += screens;
}

void PortFxClassWindow(PortFxClassTotals *totals, bool snap)
{
    PortFxClassTotals &window = fxClassTotals[snap ? 1 : 0];
    if (totals)
        *totals = window;
    memset(&window, 0, sizeof(window));
}
#endif

float PortFxQuadScreens(float halfWidth, float halfHeight, float depth, float viewWindowX, float viewWindowY)
{
    if (halfWidth <= 0.0f || halfHeight <= 0.0f || viewWindowX <= 0.0f || viewWindowY <= 0.0f)
        return 0.0f;
    if (depth <= 0.05f) {
        float radius = halfWidth > halfHeight ? halfWidth : halfHeight;
        if (depth + radius <= 0.05f)
            return 0.0f;
        depth = 0.05f;
    }

    float horizontal = halfWidth / (viewWindowX * depth);
    float vertical = halfHeight / (viewWindowY * depth);
    if (horizontal > 1.0f)
        horizontal = 1.0f;
    if (vertical > 1.0f)
        vertical = 1.0f;
    return horizontal * vertical;
}

float PortFxQuadDepth(float depth, float radius, float nearPlane, bool upright)
{
    if (upright && depth < nearPlane)
        return 0.0f;
    return !(depth > 0.05f) && depth + radius > 0.05f ? 0.25f : depth;
}

// Project a camera-space billboard and clip its bounds against the viewport.
float PortFxClippedQuadScreens(float offsetRight, float offsetUp, float halfW, float halfH, float depth, float vwX,
                               float vwY)
{
    if (!(halfW > 0.0f) || !(halfH > 0.0f) || !(vwX > 0.0f) || !(vwY > 0.0f))
        return 0.0f;
    if (!(depth > 0.05f)) {
        float radius = halfW > halfH ? halfW : halfH;
        if (!(depth + radius > 0.05f))
            return 0.0f;
        depth = 0.25f;
    }

    float invScaleX = 1.0f / (depth * vwX);
    float invScaleY = 1.0f / (depth * vwY);
    float cx = offsetRight * invScaleX;
    float cy = offsetUp * invScaleY;
    float hx = halfW * invScaleX;
    float hy = halfH * invScaleY;
    float x0 = cx - hx;
    float x1 = cx + hx;
    float y0 = cy - hy;
    float y1 = cy + hy;
    // Pad horizontal NDC bounds in stereo so eye-shifted edge particles remain visible.
    const float stereoMarginX = fxStereoActive ? 0.16f : 0.0f;
    const float minNdcX = -1.0f - stereoMarginX;
    const float maxNdcX = 1.0f + stereoMarginX;
    if (x1 <= minNdcX || x0 >= maxNdcX || y1 <= -1.0f || y0 >= 1.0f)
        return 0.0f;

    if (x0 < minNdcX)
        x0 = minNdcX;
    if (x1 > maxNdcX)
        x1 = maxNdcX;
    if (y0 < -1.0f)
        y0 = -1.0f;
    if (y1 > 1.0f)
        y1 = 1.0f;

    float screens = (x1 - x0) * (y1 - y0) * 0.25f;
    if (!(screens > 0.0f))
        return 0.0f;
    return screens < 1.0f ? screens : 1.0f;
}

// Shrink oversized close flame quads smoothly instead of dropping them entirely.
float PortFxFlameScaleForCap(float unclampedScreens, float depth, bool *clamped)
{
    if (clamped)
        *clamped = false;
    if (!(depth > 0.05f))
        return 0.0f;

    float cap = EffectiveCapFraction();
    if (cap <= 0.0f)
        return 1.0f;

    float limit = fxStereoActive ? 0.12f : 0.18f;
    float flameCap = cap < limit ? cap : limit;
    if (!(unclampedScreens > flameCap))
        return 1.0f;

    if (clamped)
        *clamped = true;
    return sqrtf(flameCap / unclampedScreens);
}

// Compute clipped screen fraction of a rotated 2D billboard quad.
float PortFxScreenQuadScreens(float screenX, float screenY, float halfWidth, float halfHeight, float screenWidth,
                              float screenHeight)
{
    if (halfWidth <= 0.0f || halfHeight <= 0.0f || screenWidth <= 0.0f || screenHeight <= 0.0f)
        return 0.0f;

    const float boundX = halfWidth * 1.41421356f;
    const float boundY = halfHeight * 1.41421356f;
    float minX = screenX - boundX;
    float maxX = screenX + boundX;
    float minY = screenY - boundY;
    float maxY = screenY + boundY;
    if (maxX <= 0.0f || minX >= screenWidth || maxY <= 0.0f || minY >= screenHeight)
        return 0.0f;

    if (minX < 0.0f)
        minX = 0.0f;
    if (maxX > screenWidth)
        maxX = screenWidth;
    if (minY < 0.0f)
        minY = 0.0f;
    if (maxY > screenHeight)
        maxY = screenHeight;

    float clippedArea = (maxX - minX) * (maxY - minY);
    float quadArea = 4.0f * halfWidth * halfHeight;
    float area = clippedArea < quadArea ? clippedArea : quadArea;
    float screens = area / (screenWidth * screenHeight);
    if (!(screens > 0.0f))
        return 0.0f;
    return screens < 1.0f ? screens : 1.0f;
}

void PortFxFillSetCap(int percent)
{
    fxCap = percent < 0 ? 0 : percent > 100 ? 100 : percent;
}

void PortFxFillSetBudget(int tenths)
{
    fxBudget = tenths < 0 ? 0 : tenths;
    ForgetDemand();
}

void PortFxFillSetFlameShare(int percent)
{
    fxFlameFixedShare = percent < 0 ? -1.0f : percent * 0.01f;
    ForgetDemand();
}

void PortFxFillSetStereoActive(bool active)
{
    if (fxStereoActive != active)
        ForgetDemand();
    fxStereoActive = active;
}

void PortFxFillBeginFrame()
{
#ifdef GTASA_3DS_COUNTERS
    for (int i = 0; i < 2; i++)
        fxTotals[i].frames++;
#endif
#if defined(GTASA_3DS_COUNTERS) || defined(GTASA_3DS_TEST_HARNESS)
    // Advance frame counters across both effect-class reporting windows.
    for (int i = 0; i < 2; i++)
        fxClassTotals[i].frames++;
#endif
    PredictFlameDemand();
    ShareFlameRoom();
    // The smoke leaves the whole share free while the spray draws from it.
    fxSprayReserve = fxSprayDrawn > 0.0f ? SprayShareScreens() : 0.0f;
    fxSmokeReserve = SmokeClaim();
    fxFrameDrawn = 0.0f;
    fxPlayerDrawn = 0.0f;
    fxNormalDrawn = 0.0f;
    fxSmokeRefused = false;
    fxSprayDrawn = 0.0f;
    fxHeatHazeDrawn = 0.0f;
}

void PortFxFlameSetContext(bool indoors, float playerX, float playerY, float playerZ)
{
    if (fxIndoors != indoors)
        ForgetDemand();
    fxIndoors = indoors;
    fxPlayerX = playerX;
    fxPlayerY = playerY;
    fxPlayerZ = playerZ;
}

float PortFxFlameNearness(float x, float y, float z)
{
    if (fxFlameFixedShare >= 0.0f)
        return 1.0f;
    float dx = x - fxPlayerX, dy = y - fxPlayerY, dz = z - fxPlayerZ;
    float squared = dx * dx + dy * dy + dz * dz;
    if (squared <= FX_FLAME_NEAR * FX_FLAME_NEAR)
        return 1.0f;
    if (squared >= FX_FLAME_FAR * FX_FLAME_FAR)
        return 0.0f;
    return (FX_FLAME_FAR - sqrtf(squared)) / (FX_FLAME_FAR - FX_FLAME_NEAR);
}

float PortFxFlameFit(float nearness, int priority)
{
    return FlameValue(&FxFlames::fit, priority, nearness);
}

bool PortFxFlameSkip(int priority, float nearness, unsigned slot)
{
    // Multiples of the golden ratio spread neighbouring slots evenly over the range.
    const float place = (float)((slot * 40503u) & 0xffffu) / 65536.0f;
    // Flashes are too brief and too few to pick by slot.
    const bool thinned = priority != PORT_FX_FILL_FLASH && place >= FlameValue(&FxFlames::keep, priority, nearness);
    const bool skip = thinned || FlameSpent(priority, nearness);
    AddFlame(skip ? &FxFlames::skipped : &FxFlames::seen, priority, nearness, 1.0f);
    if (skip)
        PortFxFlameLost(PORT_FX_FLAME_BUDGET);
    return skip;
}

int PortFxSprayTier(float screens)
{
    return SprayShareScreens() > 0.0f && NormalRefuses(screens) ? PORT_FX_FILL_SPRAY : PORT_FX_FILL_NORMAL;
}

bool PortFxFillExhausted(int priority)
{
    return TierSpent(priority, 1.0f);
}

bool PortFxFillTake(float screens, bool applyCap, int priority, bool flameClamped, float flameNearness)
{
    float capFraction = EffectiveCapFraction();
    bool exhausted = priority == PORT_FX_FILL_NORMAL ? NormalSpent(screens >= FX_NORMAL_SMALL_THRESHOLD)
                                                     : TierSpent(priority, flameNearness);
    // The spray share draws each quad that fits in what is left of it.
    // The newest quads come first, and they are the small ones.
    if (priority == PORT_FX_FILL_SPRAY && fxSprayDrawn + screens > SprayShareScreens())
        exhausted = true;
    bool drawn = !(applyCap && capFraction > 0.0f && screens > capFraction) && !exhausted;
    const bool isFlameTier = IsFlame(priority);
#ifdef GTASA_3DS_COUNTERS
    int sizeClass = screens < 1.0f / 16.0f ? 0 : screens < 1.0f / 4.0f ? 1 : screens < 1.0f / 2.0f ? 2 : 3;
    for (int i = 0; i < 2; i++) {
        PortFxFillTotals &totals = fxTotals[i];
        totals.particles++;
        totals.screens += screens;
        if (screens > totals.largest)
            totals.largest = screens;
        totals.sizeParticles[sizeClass]++;
        totals.sizeScreens[sizeClass] += screens;
        if (drawn) {
            totals.drawnParticles++;
            totals.drawnScreens += screens;
        }
        if (isFlameTier) {
            totals.flameParticles++;
            if (drawn) {
                totals.flameDrawnParticles++;
                totals.flameDrawnScreens += screens;
                totals.flameGroupScreens[FlameGroup(priority, flameNearness)] += screens;
                if (flameClamped)
                    totals.flameClamped++;
            }
        }
        if (priority == PORT_FX_FILL_SPRAY) {
            totals.sprayParticles++;
            if (drawn) {
                totals.sprayDrawnParticles++;
                totals.sprayDrawnScreens += screens;
            }
        }
    }
#else
    (void)flameClamped;
#endif
    if (isFlameTier) {
        float fit = PortFxFlameFit(flameNearness, priority);
        AddFlame(&FxFlames::screens, priority, flameNearness, screens / (fit * fit));
    }
    if (drawn) {
        if (priority == PORT_FX_FILL_PLAYER_FLAME) {
            float own = PlayerPartScreens() - fxPlayerDrawn;
            own = own < screens ? own : screens;
            fxPlayerDrawn += own;
            screens -= own;
        }
        if (priority == PORT_FX_FILL_HEATHAZE)
            fxHeatHazeDrawn += screens;
        else
            fxFrameDrawn += screens;
        if (priority == PORT_FX_FILL_NORMAL)
            fxNormalDrawn += screens;
        if (priority == PORT_FX_FILL_SPRAY)
            fxSprayDrawn += screens;
        if (isFlameTier)
            AddFlame(&FxFlames::drawn, priority, flameNearness, screens);
    }
#ifdef GTASA_3DS_COUNTERS
    if (isFlameTier && !drawn)
        for (int i = 0; i < 2; i++)
            fxTotals[i].flameLost[PORT_FX_FLAME_BUDGET]++;
#endif
    return drawn;
}

#ifdef GTASA_3DS_COUNTERS
void PortFxFlameEmitted()
{
    for (int i = 0; i < 2; i++)
        fxTotals[i].flameEmitted++;
}

void PortFxFlameLost(PortFxFlameLoss reason, unsigned count)
{
    for (int i = 0; i < 2; i++)
        fxTotals[i].flameLost[reason] += count;
}
#endif

void PortFxHeatHazeBegin()
{
    fxHeatHazeDrawn = 0.0f;
    fxHeatHazeCount = 0;
    fxHeatHazeMinX = 1.0f;
    fxHeatHazeMinY = 1.0f;
    fxHeatHazeMaxX = 0.0f;
    fxHeatHazeMaxY = 0.0f;
}

void PortFxHeatHazeRecordQuad(float minX, float minY, float maxX, float maxY)
{
    if (minX > maxX) {
        float tmp = minX;
        minX = maxX;
        maxX = tmp;
    }
    if (minY > maxY) {
        float tmp = minY;
        minY = maxY;
        maxY = tmp;
    }
    if (!(maxX > 0.0f) || !(minX < 1.0f) || !(maxY > 0.0f) || !(minY < 1.0f))
        return;
    if (minX < 0.0f)
        minX = 0.0f;
    if (minY < 0.0f)
        minY = 0.0f;
    if (maxX > 1.0f)
        maxX = 1.0f;
    if (maxY > 1.0f)
        maxY = 1.0f;
    if (fxHeatHazeCount == 0) {
        fxHeatHazeMinX = minX;
        fxHeatHazeMinY = minY;
        fxHeatHazeMaxX = maxX;
        fxHeatHazeMaxY = maxY;
    } else {
        if (minX < fxHeatHazeMinX)
            fxHeatHazeMinX = minX;
        if (minY < fxHeatHazeMinY)
            fxHeatHazeMinY = minY;
        if (maxX > fxHeatHazeMaxX)
            fxHeatHazeMaxX = maxX;
        if (maxY > fxHeatHazeMaxY)
            fxHeatHazeMaxY = maxY;
    }
    fxHeatHazeCount++;
}

bool PortFxHeatHazeGetBounds(float *minX, float *minY, float *maxX, float *maxY)
{
    if (fxHeatHazeCount == 0)
        return false;
    if (minX)
        *minX = fxHeatHazeMinX;
    if (minY)
        *minY = fxHeatHazeMinY;
    if (maxX)
        *maxX = fxHeatHazeMaxX;
    if (maxY)
        *maxY = fxHeatHazeMaxY;
    return true;
}

#ifdef GTASA_3DS_COUNTERS
void PortFxFillWindow(PortFxFillTotals *totals, bool snap)
{
    PortFxFillTotals &window = fxTotals[snap ? 1 : 0];
    if (totals)
        *totals = window;
    memset(&window, 0, sizeof(window));
}
#endif
