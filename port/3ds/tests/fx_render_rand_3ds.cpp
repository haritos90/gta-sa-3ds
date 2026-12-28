// Host test verifying that smoke-trail spawning inside FxEmitterBP_c::Render
// uses its own deterministic RNG state on 3DS and leaves the game's RNG
// sequence untouched across fill-budget exits, thinning, stereo, and quality skips.
#include "Core/Camera.h"
#include "Core/General.h"
#include "Core/Timer.h"
#include "Effects/fx.h"
#include "Effects/fxEmitter.h"
#include "Effects/fxInfo.h"
#include "Effects/fxManager.h"
#include "Effects/fxSystem.h"
#include "Effects/fxUtils.h"
#include "Maths/Maths.h"
#include "Renderer/Sprite.h"
#include "Renderer/weather.h"
#include "Vehicles/WaterLevel.h"
#include "fx_fill_3ds.h"
#include "particle_crop_3ds.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

// Global definitions required by the linked fxEmitter.cpp translation unit.
Fx_c g_fx;
FxManager_c g_fxMan;
CCamera TheCamera;
VertexBuffer TempVertexBuffer;
RwImVertexIndex TempBufferRenderIndexList[TEMPBUFFERINDEXSIZE];
float CTimer::ms_fTimeStep = 1.0f;
float CWeather::Wind = 0.0f;
float CWeather::Rain = 0.0f;
float CMaths::ms_SinTable[SIN_TABLE_SIZE];

extern "C" {
static RwGlobals g_testRwGlobals;
void *RwEngineInstance = &g_testRwGlobals;
}

namespace {

int failures = 0;

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition)) {                                                        \
      printf("FAIL line %d: %s\n", __LINE__, #condition);                      \
      failures++;                                                              \
    }                                                                          \
  } while (0)

const int TEST_PARTICLE_POOL_SIZE = 64;
FxEmitterPrt_c g_testParticlePool[TEST_PARTICLE_POOL_SIZE];
RwMatrix g_testTempMatrices[FX_NUM_TEMP_MATRICES];
RwRaster g_testRaster;
RwTexture g_testTexture;
RwFrame g_testCamFrame;
RwCamera g_testCamera;
int g_testDrawnQuads = 0;
int g_testSmokeTrailPerFrame = 1;
FxQuality_e g_testFxQuality = FX_QUALITY_HIGH;
float g_testSmokeBright = 64.0f;
float g_testParticleSize = 1.0f;
bool g_testEmitSmokeTrail = true;

void SetIdentityMatrix(RwMatrix *mat) {
  memset(mat, 0, sizeof(*mat));
  mat->right.x = 1.0f;
  mat->up.y = 1.0f;
  mat->at.z = 1.0f;
}

void InitTestCamera() {
  for (int i = 0; i < SIN_TABLE_SIZE; i++)
    CMaths::ms_SinTable[i] = sinf((float)i * (TWOPI / (float)SIN_TABLE_SIZE));

  memset(&g_testCamFrame, 0, sizeof(g_testCamFrame));
  SetIdentityMatrix(&g_testCamFrame.ltm);
  SetIdentityMatrix(&g_testCamFrame.modelling);

  memset(&g_testCamera, 0, sizeof(g_testCamera));
  g_testCamera.object.object.parent = &g_testCamFrame;
  g_testCamera.viewWindow.x = 1.0f;
  g_testCamera.viewWindow.y = 1.0f;
  g_testCamera.nearPlane = 0.3f;
  g_testCamera.farPlane = 200.0f;
  SetIdentityMatrix(&g_testCamera.viewMatrix);

  // Frustum planes: outward normals so dot(pos, n) - d <= radius is inside.
  // Plane 0: far (z <= 200), Plane 1: near (z >= 0.3), Planes 2..5: sides.
  const float invSqrt2 = 0.70710678f;
  g_testCamera.frustumPlanes[0].plane.normal = {0.0f, 0.0f, 1.0f};
  g_testCamera.frustumPlanes[0].plane.distance = 200.0f;
  g_testCamera.frustumPlanes[1].plane.normal = {0.0f, 0.0f, -1.0f};
  g_testCamera.frustumPlanes[1].plane.distance = -0.3f;
  g_testCamera.frustumPlanes[2].plane.normal = {invSqrt2, 0.0f, -invSqrt2};
  g_testCamera.frustumPlanes[2].plane.distance = 0.0f;
  g_testCamera.frustumPlanes[3].plane.normal = {-invSqrt2, 0.0f, -invSqrt2};
  g_testCamera.frustumPlanes[3].plane.distance = 0.0f;
  g_testCamera.frustumPlanes[4].plane.normal = {0.0f, invSqrt2, -invSqrt2};
  g_testCamera.frustumPlanes[4].plane.distance = 0.0f;
  g_testCamera.frustumPlanes[5].plane.normal = {0.0f, -invSqrt2, -invSqrt2};
  g_testCamera.frustumPlanes[5].plane.distance = 0.0f;

  memset(&g_testRaster, 0, sizeof(g_testRaster));
  g_testRaster.width = 32;
  g_testRaster.height = 32;
  memset(&g_testTexture, 0, sizeof(g_testTexture));
  g_testTexture.raster = &g_testRaster;
}

struct SpawnedSmokeRecord {
  uint8 multR;
  uint8 multG;
  uint8 multB;
  uint8 randR;
  uint8 randG;
  uint8 randB;
  float life;
  float currRot;
  float posX;
  float posY;
  float posZ;
};

} // namespace

// Stubs for RenderWare and non-Effects game dependencies referenced by
// fxEmitter.cpp and fxPrim.cpp.
static RwBool TestRenderStateGet(RwRenderState, void *value) {
  if (value)
    *(void **)value = NULL;
  return TRUE;
}
static RwBool TestRenderStateSet(RwRenderState, void *) { return TRUE; }

extern "C" {
void *RwIm3DTransform(RwIm3DVertex *verts, RwUInt32, RwMatrix *, RwUInt32) {
  return verts;
}
RwBool RwIm3DRenderPrimitive(RwPrimitiveType) { return TRUE; }
RwBool RwIm3DRenderIndexedPrimitive(RwPrimitiveType, RwImVertexIndex *,
                                    RwInt32 numIndices) {
  g_testDrawnQuads += numIndices / 6;
  return TRUE;
}
RwBool RwIm3DEnd(void) { return TRUE; }
RwBool RwTextureDestroy(RwTexture *) { return TRUE; }

RwMatrix *RwMatrixUpdate(RwMatrix *mat) { return mat; }
RwMatrix *RwMatrixMultiply(RwMatrix *out, const RwMatrix *a,
                           const RwMatrix *b) {
  if (out && a && b)
    *out = *a;
  return out;
}
RwV3d *RwV3dTransformPoints(RwV3d *out, const RwV3d *in, RwInt32 n,
                            const RwMatrix *mat) {
  for (RwInt32 i = 0; i < n; i++) {
    out[i].x = in[i].x * mat->right.x + in[i].y * mat->up.x +
               in[i].z * mat->at.x + mat->pos.x;
    out[i].y = in[i].x * mat->right.y + in[i].y * mat->up.y +
               in[i].z * mat->at.y + mat->pos.y;
    out[i].z = in[i].x * mat->right.z + in[i].y * mat->up.z +
               in[i].z * mat->at.z + mat->pos.z;
  }
  return out;
}
RwV3d *RwV3dTransformVectors(RwV3d *out, const RwV3d *in, RwInt32 n,
                             const RwMatrix *mat) {
  for (RwInt32 i = 0; i < n; i++) {
    out[i].x = in[i].x * mat->right.x + in[i].y * mat->up.x +
               in[i].z * mat->at.x;
    out[i].y = in[i].x * mat->right.y + in[i].y * mat->up.y +
               in[i].z * mat->at.y;
    out[i].z = in[i].x * mat->right.z + in[i].y * mat->up.z +
               in[i].z * mat->at.z;
  }
  return out;
}
RwReal RwV3dLength(const RwV3d *v) {
  return sqrtf(v->x * v->x + v->y * v->y + v->z * v->z);
}
RwReal RwV3dNormalize(RwV3d *out, const RwV3d *in) {
  float len = RwV3dLength(in);
  if (len > 0.0f) {
    out->x = in->x / len;
    out->y = in->y / len;
    out->z = in->z / len;
  } else {
    out->x = out->y = out->z = 0.0f;
  }
  return len;
}
} // extern "C"

bool CWaterLevel::GetWaterLevel(float, float, float, float *, bool, CVector *) {
  return false;
}

// Stubs for particle crop helpers (full uncropped quad).
PortParticleCrop PortParticleCropGet(const void *) {
  return PortParticleCropFull();
}
void PortParticleCropQuadCorners(const float center[3], const float left[3],
                                 const float right[3], const float top[3],
                                 const float bottom[3],
                                 const PortParticleCrop &, float tl[3],
                                 float br[3], float tr[3], float bl[3]) {
  for (int i = 0; i < 3; i++) {
    tl[i] = center[i] + top[i] + left[i];
    br[i] = center[i] + bottom[i] + right[i];
    tr[i] = center[i] + top[i] + right[i];
    bl[i] = center[i] + bottom[i] + left[i];
  }
}

// Minimal Effects glue: FxMemoryPool_c, FxPrtMult_c, FxInfoManager_c, and the
// real FxSystem_c::AddParticle extracted from src/Game/Effects/fxSystem.cpp.
CMatrix::~CMatrix() {}
CPlaceable::CPlaceable() {}
CPlaceable::~CPlaceable() {}
void CCam::Init() {}
CCamera::CCamera() {}
CCamera::~CCamera() {}
CAESound::~CAESound() {}
void CAEAudioEntity::UpdateParameters(CAESound *, Int16) {}
void CAEFireAudioEntity::UpdateParameters(CAESound *, Int16) {}
FxSphere_c::FxSphere_c() : m_lastPlaneRejected(0) {}
bool8 FxEmitterBP_c::Load(s_native, int32, FxName32_t *) { return false; }
bool8 FxEmitterBP_c::LoadTextures(FxName32_t *, int32) { return false; }
FxMemoryPool_c::FxMemoryPool_c() : m_pMem(NULL), m_size(0), m_currByte(0) {}
FxMemoryPool_c::~FxMemoryPool_c() {}
uint8 *FxMemoryPool_c::GetMem(s_native, int32) { return NULL; }
Fx_c::Fx_c() {}
Fx_c::~Fx_c() {}
FxQuality_e Fx_c::GetFxQuality() { return g_testFxQuality; }
int32 FxParticlesThisFrame(int32, uint32) { return g_testSmokeTrailPerFrame; }

FxPrtMult_c::FxPrtMult_c()
    : m_red(1.0f), m_green(1.0f), m_blue(1.0f), m_alpha(1.0f), m_size(1.0f),
      m_rot(1.0f), m_life(1.0f) {}

FxSystemBP_c::FxSystemBP_c() {
  m_hashName = 0;
  m_length = 1.0f;
  m_loopIntervalMin = 0.0f;
  m_loopIntervalMax = 0.0f;
  m_cullDist_ui16 = 0;
  m_playMode = FX_PLAY_ONCE;
  m_numFxPrimBPs = 0;
  m_fxPrimBPPtrs = NULL;
  m_boundingSphere = NULL;
}
FxSystemBP_c::~FxSystemBP_c() {}

FxSystem_c::FxSystem_c() {
  m_bpPtr = NULL;
  m_parentMat = NULL;
  SetIdentityMatrix(&m_offsetMat);
  m_playStatus = FX_PLAYING;
  m_killStatus = FX_NOT_KILLED;
  m_useConstTime = false;
  m_currTime = 0.25f;
  m_distToCam = 5.0f;
  m_constTime_ui16 = 0;
  m_rateMult_ui16 = FX_MULT_ONE;
  m_timeMult_ui16 = FX_MULT_ONE;
  m_allocatedParentMat = false;
  m_createLocal = false;
  m_useZTest = true;
  m_stopParticleCreation = false;
  m_prevCulled = false;
  m_mustCreatePrts = false;
  m_loopInterval = 0.0f;
  m_velAdd = {0.0f, 0.0f, 0.0f};
  m_boundingSphere = NULL;
  m_fxPrimPtrs = NULL;
}
FxSystem_c::~FxSystem_c() {}

void FxSystem_c::GetCompositeMatrix(RwMatrix *compMat) {
  if (m_parentMat == NULL)
    *compMat = m_offsetMat;
  else
    *compMat = *m_parentMat;
}

#include "fx_system_add.inc"

FxInfoManager_c::~FxInfoManager_c() {}

void FxInfoManager_c::ProcessEmissionInfo(float, float, float, bool8,
                                          EmissionInfo_t *info) {
  memset(info, 0, sizeof(*info));
  info->count = 1.0f;
  info->radius = 0.75f;
  info->sizeMin = {-0.5f, -0.5f, -0.5f};
  info->sizeMax = {0.5f, 0.5f, 0.5f};
  info->speed = {1.0f, 0.5f};
  info->dir = {0.0f, 0.0f, 1.0f};
  info->angle = {0.0f, 45.0f};
  info->life = {2.0f, 0.5f};
  info->rot[0] = 0.0f;
  info->rot[1] = 360.0f;
}

void FxInfoManager_c::ProcessMovementInfo(float, float, float, float, bool8,
                                          MovementInfo_t *info) {
  info->rot[0] = info->rot[1] = info->rot[2] = info->rot[3] = 0.0f;
  info->hasFloatInfo = false;
  info->hasUnderwaterInfo = false;
}

void FxInfoManager_c::ProcessRenderInfo(float, float, float, float, bool8,
                                        RenderInfo_t *info) {
  memset(info, 0, sizeof(*info));
  info->colour.red = 200;
  info->colour.green = 180;
  info->colour.blue = 160;
  info->colour.alpha = 200;
  info->size.x = g_testParticleSize;
  info->size.y = g_testParticleSize;
  info->spriteRect.x = 0.5f;
  info->spriteRect.y = -0.5f;
  info->spriteRect.z = 0.5f;
  info->spriteRect.w = -0.5f;
  info->trailId = FX_TRAIL_NONE;
  if (g_testEmitSmokeTrail) {
    info->smokeType = 0;
    info->smokeRed = 140.0f;
    info->smokeGreen = 135.0f;
    info->smokeBlue = 130.0f;
    info->smokeAlpha = 180.0f;
    info->smokeBright = g_testSmokeBright;
    info->smokeSize = 1.25f;
    info->smokeTime = 1.5f;
  } else {
    info->smokeType = -1;
  }
}

FxManager_c::FxManager_c() {
  m_emitterParticles = NULL;
  m_activeEmitterHead = NULL;
  m_activeEmitterTail = NULL;
  m_activeIterNext = NULL;
  m_currTempMatrix = 0;
  m_foundHeatHazeInfo = false;
}
FxManager_c::~FxManager_c() {}

void FxManager_c::RegisterActiveEmitter(FxEmitterBP_c *) {}
void FxManager_c::UnregisterActiveEmitter(FxEmitterBP_c *) {}

Particle_c *FxManager_c::GetParticle(int8 primType) {
  if (primType == FX_PRIM_EMITTER)
    return (Particle_c *)m_emitterParticleList.RemoveHead();
  return NULL;
}

void FxManager_c::ReturnParticle(FxEmitterPrt_c *prtPtr) {
  m_emitterParticleList.AddItem(prtPtr);
}

void FxManager_c::FreeUpParticle() {}

RwMatrix *FxManager_c::FxRwMatrixCreate() {
  return m_pFxMatrices[m_currTempMatrix++];
}

void FxManager_c::FxRwMatrixDestroy(RwMatrix *) { m_currTempMatrix--; }

// Friend helper inside FxManager_c's friend relationship via FxSystem_c /
// FxManager_c methods to wire up test emitters cleanly without modifying game
// headers.
bool8 FxManager_c::Init() {
  m_emitterParticles = g_testParticlePool;
  m_emitterParticleList.RemoveAll();
  for (int i = 0; i < TEST_PARTICLE_POOL_SIZE; i++)
    m_emitterParticleList.AddItem(&g_testParticlePool[i]);
  m_currTempMatrix = 0;
  for (int i = 0; i < FX_NUM_TEMP_MATRICES; i++) {
    SetIdentityMatrix(&g_testTempMatrices[i]);
    m_pFxMatrices[i] = &g_testTempMatrices[i];
  }
  FxResetRenderRandSeed();
  return true;
}

// Use FxManager_c::ShouldCreate as an internal test-fixture helper is awkward,
// so expose a tiny friend-backed harness using FxSystemBP_c / FxManager_c's
// existing declarations is avoided; instead use FxManager_c::UnloadFxProject
// to reset pool state and FxSystem_c::ForAllParticles to inspect spawned
// particles.
struct TestScene {
  FxSystemBP_c debrisSysBP;
  FxEmitterBP_c debrisBP;
  FxSystem_c debrisSys;
  FxPrimBP_c *debrisPrimPtrs[1];

  FxSystemBP_c smokeSysBP;
  FxEmitterBP_c smokeBP;
  FxEmitter_c smokeEmitter;
  FxSystem_c smokeSys;
  FxPrimBP_c *smokePrimBPPtrs[1];
  FxPrim_c *smokePrimPtrs[1];
};

// Static helpers declared as friends? FxManager_c is already a friend of
// FxEmitterBP_c, FxEmitterPrt_c, FxSystemBP_c, FxSystem_c, and FxPrimBP_c.
// Wire the fixture through FxManager_c::CreateFxSystem / DestroyFxSystem overloads.
namespace {

TestScene *g_scene = NULL;
int g_collectCount = 0;
SpawnedSmokeRecord g_collected[TEST_PARTICLE_POOL_SIZE];

} // namespace

// FxSystem_c::Init / Exit / ForAllParticles / UpdateBoundingBoxCB give clean
// friend access to private particle and blueprint fields.
bool8 FxSystem_c::Init(FxSystemBP_c *bp, RwMatrix *offsetMat, RwMatrix *) {
  m_bpPtr = bp;
  m_offsetMat = *offsetMat;
  m_parentMat = NULL;
  m_currTime = 0.25f;
  m_timeMult_ui16 = FX_MULT_ONE;
  m_rateMult_ui16 = FX_MULT_ONE;
  m_playStatus = FX_PLAYING;
  m_killStatus = FX_NOT_KILLED;
  m_useConstTime = false;
  m_mustCreatePrts = false;
  return true;
}

void FxSystem_c::Exit() {}

int32 FxSystem_c::ForAllParticles(particleCB cb, void *userPtr) {
  int32 count = 0;
  for (int32 i = 0; i < m_bpPtr->m_numFxPrimBPs; i++) {
    FxEmitterBP_c *bp = (FxEmitterBP_c *)m_bpPtr->m_fxPrimBPPtrs[i];
    FxEmitterPrt_c *p = (FxEmitterPrt_c *)bp->m_particleList.GetHead();
    while (p) {
      FxEmitterPrt_c *next = (FxEmitterPrt_c *)bp->m_particleList.GetNext(p);
      cb(p, FX_PRIM_EMITTER, &userPtr);
      count++;
      p = next;
    }
  }
  return count;
}

void FxSystem_c::UpdateBoundingBoxCB(Particle_c *prtPtr, int32, void **) {
  if (g_collectCount >= TEST_PARTICLE_POOL_SIZE)
    return;
  FxEmitterPrt_c *p = (FxEmitterPrt_c *)prtPtr;
  SpawnedSmokeRecord &rec = g_collected[g_collectCount++];
  rec.multR = p->m_multR;
  rec.multG = p->m_multG;
  rec.multB = p->m_multB;
  rec.randR = p->m_randR;
  rec.randG = p->m_randG;
  rec.randB = p->m_randB;
  rec.life = p->m_life;
  rec.currRot = p->m_currRot;
  rec.posX = p->m_pos.x;
  rec.posY = p->m_pos.y;
  rec.posZ = p->m_pos.z;
}

FxSystem_c *FxManager_c::CreateFxSystem(const char *mode, RwV3d *, RwMatrix *,
                                        bool8 isFlame) {
  TestScene &s = *g_scene;
  if (strcmp(mode, "setup") == 0) {
    Init();
    g_testDrawnQuads = 0;

    s.debrisBP.m_particleList.RemoveAll();
    s.debrisBP.m_alphaOn = true;
    s.debrisBP.m_srcBlendId = 4; // rwBLENDSRCALPHA
    s.debrisBP.m_dstBlendId = 5; // rwBLENDINVSRCALPHA
    s.debrisBP.m_texturePtr = &g_testTexture;
    s.debrisBP.m_coarseBoundsReady = true;
    s.debrisBP.m_canCoarseCull = false;
    s.debrisBP.m_isSelfLit = false;
    s.debrisBP.m_isFlamePriority = isFlame;
    s.debrisBP.m_flameTier = PORT_FX_FILL_FLAME;
    s.debrisBP.m_isSprayPriority = false;
    s.debrisBP.m_matVals_i16 = NULL;

    s.debrisPrimPtrs[0] = &s.debrisBP;
    s.debrisSysBP.m_numFxPrimBPs = 1;
    s.debrisSysBP.m_fxPrimBPPtrs = s.debrisPrimPtrs;
    s.debrisSysBP.m_length = 2.0f;
    RwMatrix id;
    SetIdentityMatrix(&id);
    s.debrisSys.Init(&s.debrisSysBP, &id, NULL);

    s.smokeBP.m_particleList.RemoveAll();
    s.smokeBP.m_alphaOn = true;
    s.smokeBP.m_srcBlendId = 4;
    s.smokeBP.m_dstBlendId = 5;
    s.smokeBP.m_texturePtr = &g_testTexture;
    s.smokeBP.m_coarseBoundsReady = true;
    s.smokeBP.m_canCoarseCull = false;
    s.smokeBP.m_isSelfLit = false;
    s.smokeBP.m_isFlamePriority = false;
    s.smokeBP.m_flameTier = PORT_FX_FILL_NORMAL;
    s.smokeBP.m_isSprayPriority = false;
    s.smokeBP.m_matVals_i16 = NULL;

    s.smokePrimBPPtrs[0] = &s.smokeBP;
    s.smokeSysBP.m_numFxPrimBPs = 1;
    s.smokeSysBP.m_fxPrimBPPtrs = s.smokePrimBPPtrs;
    s.smokeSysBP.m_length = 2.0f;
    s.smokeSys.Init(&s.smokeSysBP, &id, NULL);

    FxPrim_c *prim = &s.smokeEmitter;
    s.smokePrimPtrs[0] = prim;
    s.smokeSys.m_fxPrimPtrs = s.smokePrimPtrs;
    // Initialize the real FxEmitter_c through its base FxPrim_c interface.
    s.smokeSys.EnablePrim(0, true);
    // Attach blueprint and owning system via FxSystem_c friend access.
    g_fx.m_fxSysSmokeHuge = &s.smokeSys;
    return &s.smokeSys;
  }
  if (strcmp(mode, "add_debris") == 0) {
    FxEmitterPrt_c *p = (FxEmitterPrt_c *)GetParticle(FX_PRIM_EMITTER);
    if (!p)
      return NULL;
    p->m_life = 2.0f;
    p->m_currLife = 0.5f;
    p->m_pos.x = 0.0f;
    p->m_pos.y = 0.0f;
    p->m_pos.z = 8.0f;
    p->m_vel = {0.0f, 0.0f, 0.0f};
    p->m_fxSysPtr = &s.debrisSys;
    p->m_multR = FX_PRT_MULT_ONE;
    p->m_multG = FX_PRT_MULT_ONE;
    p->m_multB = FX_PRT_MULT_ONE;
    p->m_multA = FX_PRT_MULT_ONE;
    p->m_multSize = FX_PRT_MULT_ONE;
    p->m_multRot = FX_PRT_MULT_ONE;
    p->m_randR = 128;
    p->m_randG = 128;
    p->m_randB = 128;
    p->m_brightness = 120;
    p->m_zRot = FX_PRT_NO_ZROT;
    p->m_localToSystem = false;
    p->m_currRot = 0.0f;
    s.debrisBP.m_particleList.AddItem(p);
    return &s.debrisSys;
  }
  if (strcmp(mode, "clear_smoke") == 0) {
    FxEmitterPrt_c *p = (FxEmitterPrt_c *)s.smokeBP.m_particleList.GetHead();
    while (p) {
      FxEmitterPrt_c *next =
          (FxEmitterPrt_c *)s.smokeBP.m_particleList.GetNext(p);
      s.smokeBP.m_particleList.RemoveItem(p);
      ReturnParticle(p);
      p = next;
    }
    return &s.smokeSys;
  }
  return NULL;
}

void FxSystem_c::EnablePrim(int32 primId, bool8 on) {
  m_fxPrimPtrs[primId]->Init(m_bpPtr->m_fxPrimBPPtrs[primId], this);
  m_fxPrimPtrs[primId]->Enable(on);
}

namespace {

void SetupScene(TestScene &scene, int debrisCount, bool isFlame) {
  g_scene = &scene;
  g_fxMan.CreateFxSystem("setup", (RwV3d *)NULL, NULL, isFlame);
  for (int i = 0; i < debrisCount; i++)
    g_fxMan.CreateFxSystem("add_debris", (RwV3d *)NULL, NULL, false);
}

int CollectSpawnedSmoke(TestScene &scene, SpawnedSmokeRecord *out) {
  g_collectCount = 0;
  scene.smokeSys.ForAllParticles(FxSystem_c::UpdateBoundingBoxCB, NULL);
  for (int i = 0; i < g_collectCount; i++)
    out[i] = g_collected[i];
  return g_collectCount;
}

void FillSequence(unsigned int seed, int *out, int count) {
  CGeneral::SetRandomSeed(seed);
  for (int i = 0; i < count; i++)
    out[i] = CGeneral::GetRandomNumber();
}

void TestDrawingLeavesGameRngUntouched() {
  const unsigned int gameSeed = 0x12345678u;
  int expected[64];
  FillSequence(gameSeed, expected, 64);

  TestScene scene;
  SetupScene(scene, 5, false);
  g_testFxQuality = FX_QUALITY_HIGH;
  g_testEmitSmokeTrail = true;
  g_testSmokeTrailPerFrame = 1;
  PortFxFillSetStereoActive(false);
  PortFxFillSetBudget(28);
  PortFxFillBeginFrame();

  CGeneral::SetRandomSeed(gameSeed);
  scene.debrisBP.Render(&g_testCamera, 0, 1.0f, false);

  CHECK(gtasa_rand_seed() == gameSeed);
  for (int i = 0; i < 64; i++)
    CHECK(CGeneral::GetRandomNumber() == expected[i]);

  SpawnedSmokeRecord firstRun[TEST_PARTICLE_POOL_SIZE];
  const int spawned = CollectSpawnedSmoke(scene, firstRun);
  CHECK(spawned == 5);
  CHECK(g_testDrawnQuads == 5);

  // Confirm both smoke brightness (Place 1) and CreateParticle fields (Place 2)
  // vary across consecutive spawned particles rather than staying constant.
  bool brightVaried = false;
  bool particleRandVaried = false;
  for (int i = 1; i < spawned; i++) {
    if (firstRun[i].multR != firstRun[0].multR)
      brightVaried = true;
    if (firstRun[i].randR != firstRun[0].randR ||
        firstRun[i].currRot != firstRun[0].currRot ||
        firstRun[i].posX != firstRun[0].posX)
      particleRandVaried = true;
  }
  CHECK(brightVaried);
  CHECK(particleRandVaried);

  // Resetting the draw RNG reproduces the exact same smoke particles regardless
  // of the game's RNG seed, and leaves the new game seed untouched too.
  g_fxMan.CreateFxSystem("clear_smoke", (RwV3d *)NULL, NULL, false);
  FxResetRenderRandSeed();
  PortFxFillBeginFrame();

  const unsigned int otherGameSeed = 0xDEADBEEFu;
  CGeneral::SetRandomSeed(otherGameSeed);
  scene.debrisBP.Render(&g_testCamera, 0, 1.0f, false);
  CHECK(gtasa_rand_seed() == otherGameSeed);

  SpawnedSmokeRecord secondRun[TEST_PARTICLE_POOL_SIZE];
  const int spawned2 = CollectSpawnedSmoke(scene, secondRun);
  CHECK(spawned2 == spawned);
  for (int i = 0; i < spawned; i++) {
    CHECK(secondRun[i].multR == firstRun[i].multR);
    CHECK(secondRun[i].multG == firstRun[i].multG);
    CHECK(secondRun[i].multB == firstRun[i].multB);
    CHECK(secondRun[i].randR == firstRun[i].randR);
    CHECK(secondRun[i].randG == firstRun[i].randG);
    CHECK(secondRun[i].randB == firstRun[i].randB);
    CHECK(secondRun[i].life == firstRun[i].life);
    CHECK(secondRun[i].currRot == firstRun[i].currRot);
    CHECK(secondRun[i].posX == firstRun[i].posX);
    CHECK(secondRun[i].posY == firstRun[i].posY);
    CHECK(secondRun[i].posZ == firstRun[i].posZ);
  }
}

void TestDrawSkipsAndCutsNeverShiftGameRng() {
  const unsigned int gameSeed = 0xCAFEBABEu;
  int expected[32];
  FillSequence(gameSeed, expected, 32);

  // Case A: normal fill budget exhausted before Render (early return).
  {
    TestScene scene;
    SetupScene(scene, 5, false);
    g_testFxQuality = FX_QUALITY_HIGH;
    PortFxFillSetStereoActive(false);
    PortFxFillSetBudget(28);
    PortFxFillBeginFrame();
    for (int i = 0; i < 60; i++)
      PortFxFillTake(0.05f, true, PORT_FX_FILL_NORMAL);
    CHECK(PortFxFillExhausted(PORT_FX_FILL_NORMAL));

    CGeneral::SetRandomSeed(gameSeed);
    scene.debrisBP.Render(&g_testCamera, 0, 1.0f, false);
    CHECK(gtasa_rand_seed() == gameSeed);
    SpawnedSmokeRecord recs[TEST_PARTICLE_POOL_SIZE];
    CHECK(CollectSpawnedSmoke(scene, recs) == 0);
  }

  // Case B: fill budget runs out mid-emitter loop (some drawn, rest skipped).
  {
    TestScene scene;
    SetupScene(scene, 8, false);
    g_testFxQuality = FX_QUALITY_HIGH;
    g_testParticleSize = 3.0f;
    PortFxFillSetStereoActive(false);
    PortFxFillSetBudget(28);
    PortFxFillBeginFrame();
    for (int i = 0; i < 54; i++)
      PortFxFillTake(0.039f, true, PORT_FX_FILL_NORMAL);
    CHECK(!PortFxFillExhausted(PORT_FX_FILL_NORMAL));

    CGeneral::SetRandomSeed(gameSeed);
    scene.debrisBP.Render(&g_testCamera, 0, 1.0f, false);
    CHECK(gtasa_rand_seed() == gameSeed);
    SpawnedSmokeRecord recs[TEST_PARTICLE_POOL_SIZE];
    const int spawned = CollectSpawnedSmoke(scene, recs);
    CHECK(spawned > 0 && spawned < 8);
    CHECK(PortFxFillExhausted(PORT_FX_FILL_NORMAL));
    for (int i = 0; i < 32; i++)
      CHECK(CGeneral::GetRandomNumber() == expected[i]);
    g_testParticleSize = 1.0f;
  }

  // Case C: flame-priority emitter with PortFxFlameSkip thinning active.
  {
    TestScene scene;
    SetupScene(scene, 12, true);
    g_testFxQuality = FX_QUALITY_HIGH;
    g_testParticleSize = 1.0f;
    PortFxFillSetStereoActive(false);
    PortFxFillSetBudget(28);
    PortFxFlameSetContext(false, 0.0f, 0.0f, 8.0f);
    // Warm up flame demand so PortFxFlameSkip lowers keep fraction below 1.
    for (int frame = 0; frame < 4; frame++) {
      PortFxFillBeginFrame();
      for (unsigned i = 0; i < 80; i++) {
        if (!PortFxFlameSkip(PORT_FX_FILL_FLAME, 1.0f, i))
          PortFxFillTake(0.18f, false, PORT_FX_FILL_FLAME, false, 1.0f);
      }
    }
    PortFxFillBeginFrame();

    CGeneral::SetRandomSeed(gameSeed);
    scene.debrisBP.Render(&g_testCamera, 0, 1.0f, false);
    CHECK(gtasa_rand_seed() == gameSeed);
    SpawnedSmokeRecord recs[TEST_PARTICLE_POOL_SIZE];
    const int spawned = CollectSpawnedSmoke(scene, recs);
    CHECK(spawned > 0 && spawned < 12);
    for (int i = 0; i < 32; i++)
      CHECK(CGeneral::GetRandomNumber() == expected[i]);
  }

  // Case D: stereo 3D active with lower fill budget.
  {
    TestScene scene;
    SetupScene(scene, 6, false);
    g_testFxQuality = FX_QUALITY_HIGH;
    PortFxFillSetBudget(28);
    PortFxFillSetStereoActive(true);
    PortFxFillBeginFrame();

    CGeneral::SetRandomSeed(gameSeed);
    scene.debrisBP.Render(&g_testCamera, 0, 1.0f, false);
    CHECK(gtasa_rand_seed() == gameSeed);
    PortFxFillSetStereoActive(false);
  }

  // Case E: low FX quality skips ~50% of smoke spawns inside AddParticle after
  // drawing particleChance; game seed must still be restored identically.
  {
    TestScene scene;
    SetupScene(scene, 16, false);
    g_testFxQuality = FX_QUALITY_LOW;
    PortFxFillSetStereoActive(false);
    PortFxFillSetBudget(28);
    PortFxFillBeginFrame();

    CGeneral::SetRandomSeed(gameSeed);
    scene.debrisBP.Render(&g_testCamera, 0, 1.0f, false);
    CHECK(gtasa_rand_seed() == gameSeed);
    SpawnedSmokeRecord recs[TEST_PARTICLE_POOL_SIZE];
    const int spawned = CollectSpawnedSmoke(scene, recs);
    CHECK(spawned > 0 && spawned < 16);
    for (int i = 0; i < 32; i++)
      CHECK(CGeneral::GetRandomNumber() == expected[i]);
    g_testFxQuality = FX_QUALITY_HIGH;
  }
}

void TestSimulationParticleAddStillAdvancesGameRng() {
  TestScene scene;
  SetupScene(scene, 0, false);
  g_testFxQuality = FX_QUALITY_HIGH;

  const unsigned int gameSeed = 0x13579BDFu;
  CGeneral::SetRandomSeed(gameSeed);
  CVector pos(1.0f, 2.0f, 3.0f);
  CVector vel(0.0f, 0.0f, 0.0f);
  FxPrtMult_c mults;
  g_fx.m_fxSysSmokeHuge->AddParticle(&pos, &vel, 0.0f, &mults, FX_NO_ZROT,
                                     FX_LIGHT_MULT_FULL, FX_LIGHT_MULT_LIMIT,
                                     false);

  const unsigned int afterSeed = gtasa_rand_seed();
  CHECK(afterSeed != gameSeed);
  // Expect 1 quality roll in FxSystem_c::AddParticle + 9 draws in
  // FxEmitter_c::CreateParticle (life, randR/G/B, currRot, 3 sphere + 1 radius).
  CHECK(gtasa_rand_calls(gameSeed, afterSeed, 32u) == 10u);
}

} // namespace

int main() {
  memset(&g_testRwGlobals, 0, sizeof(g_testRwGlobals));
  g_testRwGlobals.dOpenDevice.fpRenderStateGet = TestRenderStateGet;
  g_testRwGlobals.dOpenDevice.fpRenderStateSet = TestRenderStateSet;
  InitTestCamera();
  TestDrawingLeavesGameRngUntouched();
  TestDrawSkipsAndCutsNeverShiftGameRng();
  TestSimulationParticleAddStillAdvancesGameRng();
  if (failures)
    fprintf(stderr, "%d failure(s)\n", failures);
  return failures ? 1 : 0;
}
