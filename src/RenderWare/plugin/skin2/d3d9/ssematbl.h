#pragma once

#include <rpskin.h>
#include <rpworld.h>
#include <rwcore.h>

/* functions (defined in ssematbl.c) that other files use, not in the SDK's
 * headers */
void _rpSkinIntelSSEMatrixBlend(RwInt32 numVertices,
                                const RwMatrixWeights *matrixWeightsMap,
                                const RwUInt32 *matrixIndexMap,
                                const RwMatrix *matrixArray, RwUInt8 *vertices,
                                const RwV3d *originalVertices, RwUInt8 *normals,
                                const RwV3d *originalNormals, RwUInt32 stride);
void _rpSkinIntelSSEMatrixBlend2Weights(
    RwInt32 numVertices, const RwMatrixWeights *matrixWeightsMap,
    const RwUInt32 *matrixIndexMap, const RwMatrix *matrixArray,
    RwUInt8 *vertices, const RwV3d *originalVertices, RwUInt8 *normals,
    const RwV3d *originalNormals, RwUInt32 stride);
void _rpSkinIntelSSEMatrixBlend1Matrix(
    RwInt32 numVertices, const RwMatrix *matrix, RwUInt8 *vertices,
    const RwV3d *originalVertices, RwUInt8 *normals,
    const RwV3d *originalNormals, RwUInt32 stride);
void _rpSkinIntelSSEMatrixBlend1Weight(
    RwInt32 numVertices, const RwUInt32 *matrixIndexMap,
    const RwMatrix *matrixArray, RwUInt8 *vertices,
    const RwV3d *originalVertices, RwUInt8 *normals,
    const RwV3d *originalNormals, RwUInt32 stride);
