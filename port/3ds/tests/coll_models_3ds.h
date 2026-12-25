#ifndef GTASA_3DS_COLL_MODELS_TEST_H
#define GTASA_3DS_COLL_MODELS_TEST_H

#include "Collision/ColModel.h"
#include "Collision/ColPoint.h"
#include "Maths/matrix.h"

// CCollision::ProcessColModels as the PC text has it, without the port's changes
int32 OriginalProcessColModels(const CMatrix &matA, CColModel &colModelA, const CMatrix &matB, CColModel &colModelB,
                               CColPoint *aColPoints, CColPoint *aLineColPoints, float *aLineRatios,
                               bool bReturnAllCollisions);

#endif
