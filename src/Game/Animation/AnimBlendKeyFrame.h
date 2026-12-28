// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Collision/CompressedFloat.h"
#include "../Maths/Quaternion.h"
#include "../Maths/Vector.h"

struct CAnimBlendKeyFrame {
  QuaternionData m_quatRotation;
  float m_fDeltaTime;
  CVector m_vecTranslation;
};

struct CAnimBlendKeyFrameNoTrans {
  QuaternionData m_quatRotation;
  float m_fDeltaTime;
};

struct CCompressedAnimBlendKeyFrame {
  CompressedQuat m_quatRotation;
  CompressedFloat m_fDeltaTime;
  CompressedVector m_vecTranslation;
};

struct CCompressedAnimBlendKeyFrameNoTrans {
  CompressedQuat m_quatRotation;
  CompressedFloat m_fDeltaTime;
};
