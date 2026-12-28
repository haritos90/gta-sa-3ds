// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"

class CVector;

// CalcSpeedVariationInBend's variation for a turn of 90 degrees or more (a
// third), and the directions' dot product above which it takes the bend for a
// nearly straight one; the most of a bend on each line; and the shortest length
// CalcCorrectedDist works with
#define CURVE_MAX_SPEED_VARIATION 0.3333333f // real name unknown
#define CURVE_STRAIGHT_DOT_PRODUCT 0.7f      // real name unknown
#define CURVE_MAX_BEND_SEGMENT 5.0f          // real name unknown
#define CURVE_MIN_TOTAL_DIST 0.00001f        // real name unknown

class CCurves {
public:
  static float DistForLineToCrossOtherLine(float LineBaseX, float LineBaseY,
                                           float LineDirX, float LineDirY,
                                           float OtherLineBaseX,
                                           float OtherLineBaseY,
                                           float OtherLineDirX,
                                           float OtherLineDirY);
  static float CalcSpeedVariationInBend(const CVector &startCoors,
                                        const CVector &endCoors,
                                        float StartDirX, float StartDirY,
                                        float EndDirX, float EndDirY);
  static float CalcSpeedScaleFactor(const CVector &startCoors,
                                    const CVector &endCoors, float StartDirX,
                                    float StartDirY, float EndDirX,
                                    float EndDirY);
  static void CalcCurvePoint(const CVector &startCoors, const CVector &endCoors,
                             const CVector &startDir, const CVector &endDir,
                             float Time, Int32 TraverselTimeInMillis,
                             CVector &resultCoor, CVector &resultSpeed);
  static void CalcCurveLength(const CVector &, const CVector &, const CVector &,
                              const CVector &, float *);
  static float CalcCorrectedDist(float Current, float Total,
                                 float SpeedVariation, float *pInterPol);
};
