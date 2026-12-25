// The PC text of the collision tests, for coll_models_3ds.cpp to compare the port's with:
// - the headers are the port's, so both read the same models
// - what it defines has other names, as the port's own is in the same program
#define CCollision OriginalCollision
#define CalculateColPointInsideBox OriginalColPointInsideBox
#define ProcessDiscCollision OriginalDiscCollision

#include "coll_models_3ds.h"

#include "Collision/ColTriangle.h"
#include "Collision/Collision.h"
#include "Collision/StoredCollPoly.h"
#include "Core/SurfaceTable.h"
#include "Maths/Maths.h"

#undef PLATFORM_3DS
#undef GTASA_3DS_COLL_SELECT
#include "coll_models_source.inc"

uint32 CCollision::ms_iProcessLineNumCrossings;

void CCollision::CalculateTrianglePlanes(CCollisionData *pColData)
{
    if (pColData->m_nNoOfTriangles && !pColData->m_pTrianglePlaneArray)
        pColData->CalculateTrianglePlanes();
}

void CCollision::CalculateTrianglePlanes(CColModel *pModel)
{
    CalculateTrianglePlanes(pModel->GetCollisionData());
}

int32 OriginalProcessColModels(const CMatrix &matA, CColModel &colModelA, const CMatrix &matB, CColModel &colModelB,
                               CColPoint *aColPoints, CColPoint *aLineColPoints, float *aLineRatios,
                               bool bReturnAllCollisions)
{
    return CCollision::ProcessColModels(matA, colModelA, matB, colModelB, aColPoints, aLineColPoints, aLineRatios,
                                        bReturnAllCollisions);
}
