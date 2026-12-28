#pragma once

#include "../Core/dma.h"
#include "../Maths/Vector.h"

// the skidmark slots (CSkidmarks::aSkidmarks) and a skidmark's points. Real
// names unknown: Android has the literals
#define NUM_SKIDMARKS 32       // real name unknown
#define NUM_SKIDMARK_POINTS 16 // real name unknown

// how long a skidmark that's no longer laid takes to start fading and to go, in
// ms, by its points: a short one (fewer than SKIDMARK_SHORT_POINTS), a medium
// one (fewer than SKIDMARK_MEDIUM_POINTS) and a long one, also used for a full
// one or one whose blood changed. Real names unknown: Android has the literals
#define SKIDMARK_SHORT_POINTS 4           // real name unknown
#define SKIDMARK_MEDIUM_POINTS 9          // real name unknown
#define SKIDMARK_SHORT_FADE_TIME 2500     // real name unknown
#define SKIDMARK_SHORT_REMOVE_TIME 5000   // real name unknown
#define SKIDMARK_MEDIUM_FADE_TIME 5000    // real name unknown
#define SKIDMARK_MEDIUM_REMOVE_TIME 10000 // real name unknown
#define SKIDMARK_LONG_FADE_TIME 10000     // real name unknown
#define SKIDMARK_LONG_REMOVE_TIME 20000   // real name unknown
// RegisterOne adds a point at most this often (ms). Real name unknown
#define SKIDMARK_POINT_INTERVAL 100 // real name unknown
// Render draws a skidmark this far above its points, and repeats the texture's
// V this often per point. Real names unknown
#define SKIDMARK_HEIGHT_ABOVE_GROUND 0.1f // real name unknown
#define SKIDMARK_V_PER_POINT 5.01f        // real name unknown
// the vertex indices Render draws per point: two triangles between it and the
// next. Real name unknown: Android has the literal
#define SKIDMARK_INDICES_PER_POINT 6 // real name unknown
// RegisterOne stops a skidmark being bloody once it has more points than this.
// Real name unknown: Android has the literal
#define SKIDMARK_BLOODY_POINTS 8 // real name unknown

enum eSkidmarkType {
  SKIDMARKTYPE_DEFAULT,
  SKIDMARKTYPE_MUDDY,
  SKIDMARKTYPE_SANDY,
  SKIDMARKTYPE_BLOODY,
};

class CActiveSkidmark {
public:
  CVector aPoints[NUM_SKIDMARK_POINTS];
  float SidesX[NUM_SKIDMARK_POINTS];
  float SidesY[NUM_SKIDMARK_POINTS];
  UInt32 ID;
  UInt32 LastPointStoredTime;
  UInt32 FadeOutTime;
  UInt32 RemoveTime;
  eSkidmarkType Type;
  Int16 NumPoints;
  UInt8 Status;
  bool bUpdatedThisFrame;

  // Status's values: the DWARF's anonymous enum in the class (skidmarks.h:60),
  // as Android's skidmarks.h has it. An active skidmark is still being laid; an
  // inactive one fades out and is removed
  enum {
    EMPTY,
    ACTIVE,
    INACTIVE,
  };
};

class CSkidmarks {
public:
  static CActiveSkidmark aSkidmarks[NUM_SKIDMARKS];
  static void Init();
  static void Shutdown();
  static void Clear();
  static void Update();
  static void Render();
  static void RegisterOne(UInt32 ID, const CVector &Coors, float CarFrontX,
                          float CarFrontY, bool *pMuddy, bool *pBloody,
                          float Width);
  static void RegisterOne(UInt32 ID, const CVector &Coors, float CarFrontX,
                          float CarFrontY, eSkidmarkType Type, bool *pBloody,
                          float Width);
};
