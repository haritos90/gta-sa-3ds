// Partial: declarations are added as decompiled units need them.
#pragma once

#include <rwcore.h>

#include "../Core/dma.h"
#include "fxInfo.h"
#include "fxList.h"
#include "fxSystem.h"

// FxPrimBP_c::m_type, the kind of primitive (and of particle
// FxManager_c::GetParticle hands out): only emitters exist (name ours, not the
// original's (unconfirmed))
#define FX_PRIM_EMITTER 0

// the blend functions a primitive's m_srcBlendId and m_dstBlendId index
// (g_blendFunctions). Real name unknown
#define FX_NUM_BLEND_FUNCTIONS 11 // real name unknown
// a primitive's matrix (m_matVals_i16): its 12 values (right, up, at, pos) as
// signed 16-bit fractions of FX_MATRIX_SCALE. Real names unknown: Android has
// the literals
#define FX_NUM_MATRIX_VALUES 12  // real name unknown
#define FX_MATRIX_SCALE 32767.0f // real name unknown
// FxSystemBP_c::Load's texture names: up to FX_MAX_PRIMS primitives with
// FX_NUM_PRIM_TEXTURES each (m_texturePtr to m_texturePtr4). Real names
// unknown: Android has the literals
#define FX_MAX_PRIMS 8         // real name unknown
#define FX_NUM_PRIM_TEXTURES 4 // real name unknown

class FxPrim_c;
class FxPrtMult_c;
class FxSystem_c;

extern RwBlendFunction g_blendFunctions[FX_NUM_BLEND_FUNCTIONS];

class Particle_c : public ListItem_c {};

class FxPrimBP_c {
  // FxManager_c::DestroyFxSystem takes the particles out of m_particleList
  friend class FxManager_c;
  // FxSystem_c::Init instances it, and the bounding box goes through its
  // particles
  friend class FxSystemBP_c;
  friend class FxSystem_c;
  // an emitter makes its particles from its blueprint
  friend class FxEmitter_c;

protected:
  int8 m_type;
  int8 m_srcBlendId;
  int8 m_dstBlendId;
  bool8 m_alphaOn;
  int16 *m_matVals_i16;
  RwTexture *m_texturePtr;
  RwTexture *m_texturePtr2;
  RwTexture *m_texturePtr3;
  RwTexture *m_texturePtr4;
  int32 m_txdIndex;
  List_c m_particleList;
  FxInfoManager_c m_fxInfoMan;
  FxPrimBP_c();
  virtual ~FxPrimBP_c() = 0;
  virtual bool8 Load(s_native fileId, int32 version,
                     FxName32_t *textureInfo) = 0;
  virtual bool8 LoadTextures(FxName32_t *, int32) = 0;
  virtual FxPrim_c *CreateInstance() = 0;
  virtual int32 Update(float) = 0;
  virtual void Render(RwCamera *, uint32, float, bool8) = 0;
  virtual bool8 FreePrtFromPrim(FxSystem_c *) = 0;
  void GetRWMatrix(RwMatrix *mat);
};

class FxPrim_c {
  friend class FxSystem_c;

protected:
  FxPrimBP_c *m_bpPtr;
  FxSystem_c *m_fxSysPtr;
  bool8 m_enabled;
  FxPrim_c();
  virtual ~FxPrim_c() = 0;
  virtual bool8 Init(FxPrimBP_c *, FxSystem_c *) = 0;
  virtual void Update(float, float) = 0;
  virtual void Reset() = 0;
  virtual void AddParticle(RwV3d *, RwV3d *, float, FxPrtMult_c *, float, float,
                           bool8) = 0;
  virtual void AddParticle(RwMatrix *, RwV3d *, float, FxPrtMult_c *, float,
                           float, bool8) = 0;
  void Enable(bool8 on);
};
