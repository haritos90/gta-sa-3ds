#include "worldscan.h"
// the original's file works out Camera.h's MIN_HORIZONTAL_ACCEL at startup
// (855550, #383)
#include "../Core/Camera.h"
#include "../Core/General.h"
#include "../Maths/Maths.h"

// real name unknown: named from its use in CWorldScan::ScanWorld, as Android's
// worldscan.cpp names it (was 4)
#define MAX_EXTRA_BLOCKS 4

Int32 NumExtraBlocks;
Int32 ExtraBlocksX[MAX_EXTRA_BLOCKS];
Int32 ExtraBlocksY[MAX_EXTRA_BLOCKS];

float CalcNewDeltaVal(RwV2d *pStartPoint, RwV2d *pEndPoint) {
  return (pEndPoint->x - pStartPoint->x) / (pEndPoint->y - pStartPoint->y);
}

#ifdef PLATFORM_3DS
static inline int32 PortScanFloor(float x) {
  int32 i = (int32)x;
  return (x < (float)i) ? (i - 1) : i;
}

static inline float PortScanCeil(float x) {
  int32 i = (int32)x;
  return (float)((x > (float)i) ? (i + 1) : i);
}
#define WORLDSCAN_FLOOR(x) PortScanFloor(x)
#define WORLDSCAN_CEIL(x) PortScanCeil(x)
#else
#define WORLDSCAN_FLOOR(x) ((int32)CMaths::Floor(x))
#define WORLDSCAN_CEIL(x) CMaths::Ceil(x)
#endif
void CWorldScan::ScanWorld(RwV2d *Points, Int32 NumPoints,
                           void (*HitFunc)(Int32, Int32)) {
  bool bFrustumPointAllreadyFound[MAX_WORLDSCAN_POINTS] = {false, false, false,
                                                           false, false};
  Int32 C2, C3, C, NumHullPoints;
  RwV2d HullPoints[MAX_WORLDSCAN_POINTS];

  // remove points that are on top of each other
  for (C = 0; C < NumPoints - 1; C++) {
    for (C2 = C + 1; C2 < NumPoints; C2++) {
      if (Points[C].x == Points[C2].x && Points[C].y == Points[C2].y) {
        for (C3 = C2; C3 < NumPoints - 1; C3++) {
          Points[C3].x = Points[C3 + 1].x;
          Points[C3].y = Points[C3 + 1].y;
        }

        NumPoints--;
        C2--;
      }
    }
  }

  // find the convex hull, starting with the point with the smallest y
#ifdef PLATFORM_3DS
  if (NumPoints < 3)
    return;

  Int32 StartIndex = 0;
  float SmallestY = Points[0].y;
  float SmallestX = Points[0].x;
  for (C = 1; C < NumPoints; C++) {
    if (Points[C].y < SmallestY ||
        (Points[C].y == SmallestY && Points[C].x < SmallestX)) {
      SmallestY = Points[C].y;
      SmallestX = Points[C].x;
      StartIndex = C;
    }
  }

  // Gift-wrap counter-clockwise using 2D cross products without atanf calls.
  Int32 CurrentIndex = StartIndex;
  HullPoints[0] = Points[StartIndex];
  bFrustumPointAllreadyFound[StartIndex] = true;
  NumHullPoints = 1;

  while (NumHullPoints < MAX_WORLDSCAN_POINTS) {
    Int32 CandidateIndex = (CurrentIndex == 0) ? 1 : 0;
    const float px = Points[CurrentIndex].x;
    const float py = Points[CurrentIndex].y;
    float ax = Points[CandidateIndex].x - px;
    float ay = Points[CandidateIndex].y - py;

    for (C = 0; C < NumPoints; C++) {
      if (C == CurrentIndex || C == CandidateIndex)
        continue;
      const float bx = Points[C].x - px;
      const float by = Points[C].y - py;
      const float cross = ax * by - ay * bx;
      if (cross < 0.0f ||
          (cross == 0.0f && (bx * bx + by * by) > (ax * ax + ay * ay))) {
        CandidateIndex = C;
        ax = bx;
        ay = by;
      }
    }

    if (CandidateIndex == StartIndex ||
        bFrustumPointAllreadyFound[CandidateIndex])
      break;

    HullPoints[NumHullPoints] = Points[CandidateIndex];
    bFrustumPointAllreadyFound[CandidateIndex] = true;
    NumHullPoints++;
    CurrentIndex = CandidateIndex;
  }
#else
  Int32 CurrentIndex = 0;
  float SmallestY = Points[0].y;

  for (C = 1; C < NumPoints; C++) {
    if (Points[C].y < SmallestY) {
      SmallestY = Points[C].y;
      CurrentIndex = C;
    }
  }

  HullPoints[0].x = Points[CurrentIndex].x;
  HullPoints[0].y = Points[CurrentIndex].y;
  bFrustumPointAllreadyFound[CurrentIndex] = true;
  NumHullPoints = 1;

  float CurrentAngle = 0.0f;

  while (true) {
    float SmallestAngleDiff = WORLDSCAN_ANGLE_DIFF_INIT;
    // (no candidate left keeps the first point, already found: the walk ends
    // below, where it read an unset index)
    Int32 CandidateIndex = 0;

    for (C = 0; C < NumPoints; C++) {
      if (C != CurrentIndex) {
        float Angle =
            CGeneral::GetATanOfXY(Points[C].x - Points[CurrentIndex].x,
                                  Points[C].y - Points[CurrentIndex].y);
        float AngleDiff = Angle - CurrentAngle;
        while (AngleDiff < 0.0f)
          AngleDiff += TWOPI;
        while (AngleDiff >= TWOPI)
          AngleDiff -= TWOPI;
        if (AngleDiff < SmallestAngleDiff) {
          SmallestAngleDiff = AngleDiff;
          CandidateIndex = C;
        }
      }
    }

    if (bFrustumPointAllreadyFound[CandidateIndex])
      break;

    HullPoints[NumHullPoints].x = Points[CandidateIndex].x;
    HullPoints[NumHullPoints].y = Points[CandidateIndex].y;
    bFrustumPointAllreadyFound[CandidateIndex] = true;
    NumHullPoints++;
    CurrentAngle += SmallestAngleDiff;
    CurrentIndex = CandidateIndex;
  }
#endif

  if (NumHullPoints < 3)
    return;

  // scan the hull
  int32 lowest = 0;
  int32 left, right, nextLeft, nextRight;
  float lowestY = HullPoints[0].y;
  float highestY = HullPoints[0].y;
  int32 iHighestY;
  float leftDelta, rightDelta;
  float leftValue, rightValue;
  int32 tempLeftValue = WORLDSCAN_EXTENT_INIT,
        tempRightValue = -WORLDSCAN_EXTENT_INIT;
  int32 count;
  float difference;
  int32 i;

  for (i = 1; i < NumHullPoints; i++) {
    if (HullPoints[i].y < lowestY) {
      lowest = i;
      lowestY = HullPoints[i].y;
    } else if (HullPoints[i].y > highestY) {

      highestY = HullPoints[i].y;
    }
  }

  i = WORLDSCAN_FLOOR(lowestY);
  iHighestY = WORLDSCAN_FLOOR(highestY);

  nextLeft = lowest;
  nextRight = lowest;
  count = 0;
  do {
    count++;
    left = nextLeft;
    nextLeft = left - 1;
    if (nextLeft < 0)
      nextLeft = NumHullPoints - 1;
    if (HullPoints[left].x < tempLeftValue)
      tempLeftValue = WORLDSCAN_FLOOR(HullPoints[left].x);
  } while (WORLDSCAN_FLOOR(HullPoints[left].y) ==
               WORLDSCAN_FLOOR(HullPoints[nextLeft].y) &&
           count < NumHullPoints);

  count = 0;
  do {
    count++;
    right = nextRight;
    nextRight = right + 1;
    if (nextRight == NumHullPoints)
      nextRight = 0;
    if (HullPoints[right].x > tempRightValue)
      tempRightValue = WORLDSCAN_FLOOR(HullPoints[right].x);
  } while (WORLDSCAN_FLOOR(HullPoints[right].y) ==
               WORLDSCAN_FLOOR(HullPoints[nextRight].y) &&
           count < NumHullPoints);

  difference = WORLDSCAN_CEIL(HullPoints[right].y) - HullPoints[right].y;
  rightValue = HullPoints[right].x;
  rightDelta = CalcNewDeltaVal(&HullPoints[right], &HullPoints[nextRight]);
  rightValue += difference * rightDelta;
  difference = WORLDSCAN_CEIL(HullPoints[left].y) - HullPoints[left].y;
  leftValue = HullPoints[left].x;
  leftDelta = CalcNewDeltaVal(&HullPoints[left], &HullPoints[nextLeft]);
  leftValue += difference * leftDelta;

  if (i != iHighestY) {
    if (leftDelta < 0.0f && tempLeftValue > WORLDSCAN_FLOOR(leftValue))
      tempLeftValue = WORLDSCAN_FLOOR(leftValue);
    if (rightDelta >= 0.0f && tempRightValue < WORLDSCAN_FLOOR(rightValue))
      tempRightValue = WORLDSCAN_FLOOR(rightValue);
  }

  while (i <= iHighestY) {
    for (C = tempLeftValue; C <= tempRightValue; C++) {
      HitFunc(C, i);

      for (Int32 Ex = 0; Ex < NumExtraBlocks; Ex++) {
        if (C == ExtraBlocksX[Ex] && i == ExtraBlocksY[Ex]) {
          for (Int32 R = Ex; R < NumExtraBlocks - 1; R++) {
            ExtraBlocksX[R] = ExtraBlocksX[R + 1];
            ExtraBlocksY[R] = ExtraBlocksY[R + 1];
          }
          NumExtraBlocks--;
          Ex = MAX_EXTRA_BLOCKS;
        }
      }
    }

    rightValue += rightDelta;
    leftValue += leftDelta;
    i++;

    if (i == WORLDSCAN_FLOOR(HullPoints[nextLeft].y)) {
      if (i != iHighestY) {
        if (leftDelta < 0.0f)
          tempLeftValue = WORLDSCAN_FLOOR(HullPoints[nextLeft].x);
        else
          tempLeftValue = WORLDSCAN_FLOOR(leftValue - leftDelta);

        do {
          left = nextLeft;
          nextLeft = left - 1;
          if (nextLeft < 0)
            nextLeft = NumHullPoints - 1;
          leftValue = HullPoints[left].x;
          if (tempLeftValue > WORLDSCAN_FLOOR(leftValue))
            tempLeftValue = WORLDSCAN_FLOOR(leftValue);
        } while (i == WORLDSCAN_FLOOR(HullPoints[nextLeft].y));

        leftDelta = CalcNewDeltaVal(&HullPoints[left], &HullPoints[nextLeft]);
        difference = WORLDSCAN_CEIL(HullPoints[left].y) - HullPoints[left].y;
        leftValue += difference * leftDelta;

        if (leftDelta < 0.0f && tempLeftValue > WORLDSCAN_FLOOR(leftValue))
          tempLeftValue = WORLDSCAN_FLOOR(leftValue);
      } else {
        if (leftDelta < 0.0f) {
          do {
            tempLeftValue = WORLDSCAN_FLOOR(HullPoints[nextLeft].x);
            left = nextLeft;
            nextLeft = left - 1;
            if (nextLeft < 0)
              nextLeft = NumHullPoints - 1;
          } while (tempLeftValue > WORLDSCAN_FLOOR(HullPoints[nextLeft].x));
        } else {
          // the brackets keep this copy's fld/fsub out of the first sunk merge
          tempLeftValue = WORLDSCAN_FLOOR((leftValue - leftDelta));
        }
      }
    } else {
      if (leftDelta < 0.0f)
        tempLeftValue = WORLDSCAN_FLOOR(leftValue);
      else
        tempLeftValue = WORLDSCAN_FLOOR(leftValue - leftDelta);
    }

    if (i == WORLDSCAN_FLOOR(HullPoints[nextRight].y)) {
      if (i != iHighestY) {
        if (rightDelta >= 0.0f)
          tempRightValue = WORLDSCAN_FLOOR(HullPoints[nextRight].x);
        else
          tempRightValue = WORLDSCAN_FLOOR(rightValue - rightDelta);

        do {
          right = nextRight;
          nextRight = right + 1;
          if (nextRight == NumHullPoints)
            nextRight = 0;
          rightValue = HullPoints[right].x;
          if (tempRightValue < WORLDSCAN_FLOOR(rightValue))
            tempRightValue = WORLDSCAN_FLOOR(rightValue);
        } while (i == WORLDSCAN_FLOOR(HullPoints[nextRight].y));

        rightDelta =
            CalcNewDeltaVal(&HullPoints[right], &HullPoints[nextRight]);
        difference = WORLDSCAN_CEIL(HullPoints[right].y) - HullPoints[right].y;
        rightValue += difference * rightDelta;

        if (rightDelta >= 0.0f && tempRightValue < WORLDSCAN_FLOOR(rightValue))
          tempRightValue = WORLDSCAN_FLOOR(rightValue);
      } else {
        if (rightDelta >= 0.0f) {
          do {
            tempRightValue = WORLDSCAN_FLOOR(HullPoints[nextRight].x);
            right = nextRight;
            nextRight = right + 1;
            if (nextRight == NumHullPoints)
              nextRight = 0;
          } while (tempRightValue < WORLDSCAN_FLOOR(HullPoints[nextRight].x));
        } else {
          tempRightValue = WORLDSCAN_FLOOR(rightValue - rightDelta);
        }
      }
    } else {
      if (rightDelta >= 0.0f)
        tempRightValue = WORLDSCAN_FLOOR(rightValue);
      else
        tempRightValue = WORLDSCAN_FLOOR(rightValue - rightDelta);
    }
  }

  for (Int32 E = 0; E < NumExtraBlocks; E++) {
    HitFunc(ExtraBlocksX[E], ExtraBlocksY[E]);
  }

  NumExtraBlocks = 0;
}

void CWorldScan::SetExtraRectangleToScan(float MinX, float MaxX, float MinY,
                                         float MaxY) {
  Int32 X, Y;

  for (X = WORLDSCAN_FLOOR(MinX); X < (Int32)WORLDSCAN_CEIL(MaxX); X++) {
    for (Y = WORLDSCAN_FLOOR(MinY); Y < (Int32)WORLDSCAN_CEIL(MaxY); Y++) {
      ExtraBlocksX[NumExtraBlocks] = X;
      ExtraBlocksY[NumExtraBlocks] = Y;
      NumExtraBlocks++;
    }
  }
}
