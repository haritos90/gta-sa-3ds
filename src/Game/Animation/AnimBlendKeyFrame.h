// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Collision/CompressedFloat.h"
#include "../Maths/Quaternion.h"
#include "../Maths/Vector.h"

typedef struct {
  QuaternionData m_quatRotation;
  float m_fDeltaTime;
  CVector m_vecTranslation;
} CAnimBlendKeyFrame;

typedef struct {
  QuaternionData m_quatRotation;
  float m_fDeltaTime;
} CAnimBlendKeyFrameNoTrans;

typedef struct {
  CompressedQuat m_quatRotation;
  CompressedFloat m_fDeltaTime;
  CompressedVector m_vecTranslation;
} CCompressedAnimBlendKeyFrame;

typedef struct {
  CompressedQuat m_quatRotation;
  CompressedFloat m_fDeltaTime;
} CCompressedAnimBlendKeyFrameNoTrans;
