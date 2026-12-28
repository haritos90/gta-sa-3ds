/* Direct3D 9 first, so that rwcore.h gives the driver's macros */
#include <d3d9.h>
#include <rphanim.h>
#include <rpskin.h>
#include <rpworld.h>
#include <rwcore.h>

#include "../skin.h"
#include "skind3d9.h"

/* x86matbl.obj */
#include "x86matbl.h"

/* still in asm here */
void _rwD3D9MatrixMultiplyTranspose(D3DMATRIX *dstMat, const RwMatrix *matA,
                                    const RwMatrix *matB);

/* The skin plugin's D3D9 bone matrices and generic (C) vertex blending (the
   SDK's plugin/skin2/d3d9/skind3d9generic.obj in rpskin.lib, stamped 48 build
   9044, which has the game's bytes). Android's x86matbl.cpp has the generic
   blend for its own driver, so only the names and signatures come from the SDK,
   and the bodies come from the asm. The matrices the vertex shaders are given
   are D3D ones, transposed: three rows of four, a row per output coordinate */

/* The SDK object's only .rdata (882d90, ahead of ssematbl.obj's 8-aligned
   .rdata), a static nothing in the object reads: its name is the object's
   symbol */
static const RwReal One = (RwReal)1.0;

/* A point and a normal through a transposed bone matrix */
#define D3D9SKINPOINTX(_in, _m)                                                \
  (_m)->_11 *(_in)->x + (_m)->_12 *(_in)->y + (_m)->_13 *(_in)->z + (_m)->_14
#define D3D9SKINPOINTY(_in, _m)                                                \
  (_m)->_21 *(_in)->x + (_m)->_22 *(_in)->y + (_m)->_23 *(_in)->z + (_m)->_24
#define D3D9SKINPOINTZ(_in, _m)                                                \
  (_m)->_31 *(_in)->x + (_m)->_32 *(_in)->y + (_m)->_33 *(_in)->z + (_m)->_34

#define D3D9SKINNORMALX(_in, _m)                                               \
  (_m)->_11 *(_in)->x + (_m)->_12 *(_in)->y + (_m)->_13 *(_in)->z
#define D3D9SKINNORMALY(_in, _m)                                               \
  (_m)->_21 *(_in)->x + (_m)->_22 *(_in)->y + (_m)->_23 *(_in)->z
#define D3D9SKINNORMALZ(_in, _m)                                               \
  (_m)->_31 *(_in)->x + (_m)->_32 *(_in)->y + (_m)->_33 *(_in)->z

#define D3D9SKINBLENDPOINT(_out, _in, _m)                                      \
  (_out)->x = D3D9SKINPOINTX(_in, _m);                                         \
  (_out)->y = D3D9SKINPOINTY(_in, _m);                                         \
  (_out)->z = D3D9SKINPOINTZ(_in, _m)

#define D3D9SKINBLENDNORMAL(_out, _in, _m)                                     \
  (_out)->x = D3D9SKINNORMALX(_in, _m);                                        \
  (_out)->y = D3D9SKINNORMALY(_in, _m);                                        \
  (_out)->z = D3D9SKINNORMALZ(_in, _m)

/* A weight compared by its bits: positive floats order as their bits do */
#define WEIGHTBITS(_w) (*(const RwInt32 *)&(_w))

/* 1.0f's bits */
#define WEIGHTONEBITS 0x3f800000

/* A point and a normal through a transposed bone matrix, scaled by a weight,
 * set or added to a sum */
#define D3D9SKINWEIGHTPOINT(_out, _op, _in, _m, _w)                            \
  (_out).x _op(D3D9SKINPOINTX(_in, _m)) * (_w);                                \
  (_out).y _op(D3D9SKINPOINTY(_in, _m)) * (_w);                                \
  (_out).z _op(D3D9SKINPOINTZ(_in, _m)) * (_w)

#define D3D9SKINWEIGHTNORMAL(_out, _op, _in, _m, _w)                           \
  (_out).x _op(D3D9SKINNORMALX(_in, _m)) * (_w);                               \
  (_out).y _op(D3D9SKINNORMALY(_in, _m)) * (_w);                               \
  (_out).z _op(D3D9SKINNORMALZ(_in, _m)) * (_w)

/* The flow is the original's: a vertex whose first weight is 1 goes through its
   first bone alone, and the third and fourth bones only count when their
   weights are over 0. As in Android's x86matbl.cpp, the weights are read
   through &matrixWeightsMap[i] and the weighted arm tests originalNormals (the
   SDK object's tests read the register its products read through); the one-bone
   arm and the last store test normals, as the object's do */
void _rpD3D9SkinGenericMatrixBlend(
    RwInt32 numVertices, const RwMatrixWeights *matrixWeightsMap,
    const RwUInt32 *matrixIndexMap, const D3DMATRIX *matrixArray,
    RwUInt8 *vertices, const RwV3d *originalVertices, RwUInt8 *normals,
    const RwV3d *originalNormals, RwUInt32 stride) {
  RwInt32 i;

  for (i = 0; i < numVertices; i++) {
    const RwUInt32 matrixIndices = matrixIndexMap[i];
    const RwMatrixWeights *matrixWeights = &matrixWeightsMap[i];
    const D3DMATRIX *matrix = &matrixArray[matrixIndices & 0xff];

    if (WEIGHTBITS(matrixWeights->w0) >= WEIGHTONEBITS) {
      D3D9SKINBLENDPOINT((RwV3d *)vertices, originalVertices, matrix);
      vertices += stride;
      originalVertices++;

      if (normals) {
        D3D9SKINBLENDNORMAL((RwV3d *)normals, originalNormals, matrix);
        normals += stride;
        originalNormals++;
      }
    } else {
      RwV3d vertex;
      RwV3d normal;

      D3D9SKINWEIGHTPOINT(vertex, =, originalVertices, matrix,
                          matrixWeights->w0);

      if (originalNormals) {
        D3D9SKINWEIGHTNORMAL(normal, =, originalNormals, matrix,
                             matrixWeights->w0);
      }

      matrix = &matrixArray[(matrixIndices >> 8) & 0xff];

      D3D9SKINWEIGHTPOINT(vertex, +=, originalVertices, matrix,
                          matrixWeights->w1);

      if (originalNormals) {
        D3D9SKINWEIGHTNORMAL(normal, +=, originalNormals, matrix,
                             matrixWeights->w1);
      }

      if (WEIGHTBITS(matrixWeights->w2) > 0) {
        matrix = &matrixArray[(matrixIndices >> 16) & 0xff];

        D3D9SKINWEIGHTPOINT(vertex, +=, originalVertices, matrix,
                            matrixWeights->w2);

        if (originalNormals) {
          D3D9SKINWEIGHTNORMAL(normal, +=, originalNormals, matrix,
                               matrixWeights->w2);
        }

        if (WEIGHTBITS(matrixWeights->w3) > 0) {
          matrix = &matrixArray[matrixIndices >> 24];

          D3D9SKINWEIGHTPOINT(vertex, +=, originalVertices, matrix,
                              matrixWeights->w3);

          if (originalNormals) {
            D3D9SKINWEIGHTNORMAL(normal, +=, originalNormals, matrix,
                                 matrixWeights->w3);
          }
        }
      }

      *(RwV3d *)vertices = vertex;
      vertices += stride;
      originalVertices++;

      if (normals) {
        *(RwV3d *)normals = normal;
        normals += stride;
        originalNormals++;
      }
    }
  }
}

/* The matrix index read into its own local first, as the general blend reads
   matrixIndices (and Android's): only then does vertices' priority pass
   originalNormals' (VC6's colour log: 164 against 176 with the index read
   inline), which gives the SDK object's registers (vertices in edx,
   originalNormals in esi). The sums are bracketed as in Blend1Matrix, found the
   same way (#2715) */
void _rpD3D9SkinGenericMatrixBlend1Weight(
    RwInt32 numVertices, const RwUInt32 *matrixIndexMap,
    const D3DMATRIX *matrixArray, RwUInt8 *vertices,
    const RwV3d *originalVertices, RwUInt8 *normals,
    const RwV3d *originalNormals, RwUInt32 stride) {
  do {
    const RwUInt32 matrixIndices = *matrixIndexMap++;
    const D3DMATRIX *matrix = &matrixArray[matrixIndices & 0xff];

    ((RwV3d *)vertices)->x = matrix->_11 * originalVertices->x +
                             matrix->_12 * originalVertices->y +
                             matrix->_13 * originalVertices->z + matrix->_14;
    ((RwV3d *)vertices)->y = (matrix->_21 * originalVertices->x +
                              matrix->_22 * originalVertices->y) +
                             matrix->_23 * originalVertices->z + matrix->_24;
    ((RwV3d *)vertices)->z = matrix->_31 * originalVertices->x +
                             matrix->_32 * originalVertices->y +
                             matrix->_33 * originalVertices->z + matrix->_34;
    vertices += stride;
    originalVertices++;

    if (normals) {
      ((RwV3d *)normals)->x = matrix->_11 * originalNormals->x +
                              matrix->_12 * originalNormals->y +
                              matrix->_13 * originalNormals->z;
      ((RwV3d *)normals)->y = (matrix->_21 * originalNormals->x +
                               matrix->_22 * originalNormals->y) +
                              matrix->_23 * originalNormals->z;
      ((RwV3d *)normals)->z = matrix->_31 * originalNormals->x +
                              matrix->_32 * originalNormals->y +
                              matrix->_33 * originalNormals->z;
      normals += stride;
      originalNormals++;
    }
  } while (--numVertices);
}

void _rpD3D9SkinGenericMatrixBlend1Matrix(
    RwInt32 numVertices, const D3DMATRIX *matrix, RwUInt8 *vertices,
    const RwV3d *originalVertices, RwUInt8 *normals,
    const RwV3d *originalNormals, RwUInt32 stride) {
  do {
    ((RwV3d *)vertices)->x = matrix->_11 * originalVertices->x +
                             matrix->_12 * originalVertices->y +
                             matrix->_13 * originalVertices->z + matrix->_14;
    ((RwV3d *)vertices)->y = matrix->_21 * originalVertices->x +
                             matrix->_22 * originalVertices->y +
                             matrix->_23 * originalVertices->z + matrix->_24;
    ((RwV3d *)vertices)->z = matrix->_31 * originalVertices->x +
                             matrix->_32 * originalVertices->y +
                             matrix->_33 * originalVertices->z + matrix->_34;
    vertices += stride;
    originalVertices++;

    if (normals) {
      ((RwV3d *)normals)->x = matrix->_11 * originalNormals->x +
                              matrix->_12 * originalNormals->y +
                              matrix->_13 * originalNormals->z;
      ((RwV3d *)normals)->y = matrix->_21 * originalNormals->x +
                              matrix->_22 * originalNormals->y +
                              matrix->_23 * originalNormals->z;
      ((RwV3d *)normals)->z = matrix->_31 * originalNormals->x +
                              matrix->_32 * originalNormals->y +
                              matrix->_33 * originalNormals->z;
      normals += stride;
      originalNormals++;
    }
  } while (--numVertices);
}

/* The weighted arm tests originalNormals, as Android's x86matbl.cpp does */
void _rpD3D9SkinGenericMatrixBlend2Weights(
    RwInt32 numVertices, const RwMatrixWeights *matrixWeightsMap,
    const RwUInt32 *matrixIndexMap, const D3DMATRIX *matrixArray,
    RwUInt8 *vertices, const RwV3d *originalVertices, RwUInt8 *normals,
    const RwV3d *originalNormals, RwUInt32 stride) {
  RwInt32 i;

  for (i = 0; i < numVertices; i++, matrixWeightsMap++) {
    const RwUInt32 matrixIndices = matrixIndexMap[i];
    const D3DMATRIX *matrix0 = &matrixArray[matrixIndices & 0xff];
    const D3DMATRIX *matrix1 = &matrixArray[(matrixIndices >> 8) & 0xff];
    const RwV3d *inNormal = originalNormals;

    if (WEIGHTBITS(matrixWeightsMap->w0) >= WEIGHTONEBITS) {
      ((RwV3d *)vertices)->x = matrix0->_11 * originalVertices->x +
                               matrix0->_12 * originalVertices->y +
                               matrix0->_13 * originalVertices->z +
                               matrix0->_14;
      ((RwV3d *)vertices)->y = matrix0->_21 * originalVertices->x +
                               matrix0->_22 * originalVertices->y +
                               matrix0->_23 * originalVertices->z +
                               matrix0->_24;
      ((RwV3d *)vertices)->z = (matrix0->_31 * originalVertices->x +
                                matrix0->_32 * originalVertices->y) +
                               matrix0->_33 * originalVertices->z +
                               matrix0->_34;
      vertices += stride;
      originalVertices++;

      if (normals) {
        ((RwV3d *)normals)->x = matrix0->_11 * inNormal->x +
                                matrix0->_12 * inNormal->y +
                                matrix0->_13 * inNormal->z;
        ((RwV3d *)normals)->y = matrix0->_21 * inNormal->x +
                                matrix0->_22 * inNormal->y +
                                matrix0->_23 * inNormal->z;
        ((RwV3d *)normals)->z =
            matrix0->_31 * inNormal->x +
            (matrix0->_32 * inNormal->y + matrix0->_33 * inNormal->z);
        normals += stride;
        originalNormals++;
      }
    } else {
      RwV3d vertex;
      RwV3d normal;

      vertex.x = (matrix0->_11 * originalVertices->x +
                  matrix0->_12 * originalVertices->y +
                  matrix0->_13 * originalVertices->z + matrix0->_14) *
                 matrixWeightsMap->w0;
      vertex.y = (matrix0->_21 * originalVertices->x +
                  matrix0->_22 * originalVertices->y +
                  matrix0->_23 * originalVertices->z + matrix0->_24) *
                 matrixWeightsMap->w0;
      vertex.z = ((matrix0->_31 * originalVertices->x +
                   matrix0->_32 * originalVertices->y) +
                  matrix0->_33 * originalVertices->z + matrix0->_34) *
                 matrixWeightsMap->w0;

      if (originalNormals) {
        normal.x = (matrix0->_11 * inNormal->x + matrix0->_12 * inNormal->y +
                    matrix0->_13 * inNormal->z) *
                   matrixWeightsMap->w0;
        normal.y = (matrix0->_21 * inNormal->x + matrix0->_22 * inNormal->y +
                    matrix0->_23 * inNormal->z) *
                   matrixWeightsMap->w0;
        normal.z = (matrix0->_31 * inNormal->x +
                    (matrix0->_32 * inNormal->y + matrix0->_33 * inNormal->z)) *
                   matrixWeightsMap->w0;
      }

      ((RwV3d *)vertices)->x =
          ((matrix1->_11 * originalVertices->x +
            matrix1->_12 * originalVertices->y) +
           matrix1->_13 * originalVertices->z + matrix1->_14) *
              matrixWeightsMap->w1 +
          vertex.x;
      ((RwV3d *)vertices)->y = ((matrix1->_21 * originalVertices->x +
                                 matrix1->_22 * originalVertices->y +
                                 matrix1->_23 * originalVertices->z) +
                                matrix1->_24) *
                                   matrixWeightsMap->w1 +
                               vertex.y;
      ((RwV3d *)vertices)->z =
          (matrix1->_31 * originalVertices->x +
           matrix1->_32 * originalVertices->y +
           matrix1->_33 * originalVertices->z + matrix1->_34) *
              matrixWeightsMap->w1 +
          vertex.z;
      vertices += stride;
      originalVertices++;

      if (originalNormals) {
        ((RwV3d *)normals)->x =
            ((matrix1->_11 * inNormal->x + matrix1->_12 * inNormal->y) +
             matrix1->_13 * inNormal->z) *
                matrixWeightsMap->w1 +
            normal.x;
        ((RwV3d *)normals)->y =
            ((matrix1->_21 * inNormal->x + matrix1->_22 * inNormal->y) +
             matrix1->_23 * inNormal->z) *
                matrixWeightsMap->w1 +
            normal.y;
        ((RwV3d *)normals)->z =
            (matrix1->_31 * inNormal->x + matrix1->_32 * inNormal->y +
             matrix1->_33 * inNormal->z) *
                matrixWeightsMap->w1 +
            normal.z;
        normals += stride;
        originalNormals++;
      }
    }
  }
}

void _rwD3D9MatrixMultiplyTranspose(D3DMATRIX *dstMat, const RwMatrix *matA,
                                    const RwMatrix *matB) {
  dstMat->_11 = matA->right.x * matB->right.x + matA->right.y * matB->up.x +
                matA->right.z * matB->at.x;
  dstMat->_21 = matA->right.x * matB->right.y + matA->right.y * matB->up.y +
                matA->right.z * matB->at.y;
  dstMat->_31 = matA->right.x * matB->right.z + matA->right.y * matB->up.z +
                matA->right.z * matB->at.z;

  dstMat->_12 = matA->up.x * matB->right.x + matA->up.y * matB->up.x +
                matA->up.z * matB->at.x;
  dstMat->_22 = matA->up.x * matB->right.y + matA->up.y * matB->up.y +
                matA->up.z * matB->at.y;
  dstMat->_32 = matA->up.x * matB->right.z + matA->up.y * matB->up.z +
                matA->up.z * matB->at.z;

  dstMat->_13 = matA->at.x * matB->right.x + matA->at.y * matB->up.x +
                matA->at.z * matB->at.x;
  dstMat->_23 = matA->at.x * matB->right.y + matA->at.y * matB->up.y +
                matA->at.z * matB->at.y;
  dstMat->_33 = matA->at.x * matB->right.z + matA->at.y * matB->up.z +
                matA->at.z * matB->at.z;

  dstMat->_14 = matA->pos.x * matB->right.x + matA->pos.y * matB->up.x +
                matA->pos.z * matB->at.x + matB->pos.x;
  dstMat->_24 = matA->pos.x * matB->right.y + matA->pos.y * matB->up.y +
                matA->pos.z * matB->at.y + matB->pos.y;
  dstMat->_34 = matA->pos.x * matB->right.z + matA->pos.y * matB->up.z +
                matA->pos.z * matB->at.z + matB->pos.z;
}

void _rwD3D9MatrixCopyTranspose(D3DMATRIX *dstMat, const RwMatrix *mat) {
  dstMat->_11 = mat->right.x;
  dstMat->_21 = mat->right.y;
  dstMat->_31 = mat->right.z;

  dstMat->_12 = mat->up.x;
  dstMat->_22 = mat->up.y;
  dstMat->_32 = mat->up.z;

  dstMat->_13 = mat->at.x;
  dstMat->_23 = mat->at.y;
  dstMat->_33 = mat->at.z;

  dstMat->_14 = mat->pos.x;
  dstMat->_24 = mat->pos.y;
  dstMat->_34 = mat->pos.z;
}

RwMatrix *_rwD3D9SkinPrepareMatrixTransposed(RpAtomic *atomic, RpSkin *skin,
                                             RpHAnimHierarchy *hierarchy) {
  if (_rpSkinGlobals.platform.lastHierarchy != hierarchy ||
      _rpSkinGlobals.platform.lastRenderFrame != RWSRCGLOBAL(renderFrame) ||
      _rpSkinGlobals.platform.lastFrame != RpAtomicGetFrame(atomic)) {
    if (hierarchy) {
      D3DMATRIX *matrixArray = (D3DMATRIX *)_rpSkinGlobals.matrixCache.aligned;
      const RwMatrix *skinToBone = RpSkinGetSkinToBoneMatrices(skin);
      RwInt32 i;
      RwMatrix inverseAtomicLTM;
      RwMatrix temmatrix;

      if (hierarchy->flags & rpHANIMHIERARCHYNOMATRICES) {
        RwMatrixInvert(&inverseAtomicLTM,
                       RwFrameGetLTM(RpAtomicGetFrame(atomic)));

        for (i = 0; i < hierarchy->numNodes; i++) {
          RwMatrix *ltm = RwFrameGetLTM(hierarchy->pNodeInfo[i].pFrame);

          RwMatrixMultiply(&temmatrix, &skinToBone[i], ltm);
          _rwD3D9MatrixMultiplyTranspose(&matrixArray[i], &temmatrix,
                                         &inverseAtomicLTM);
        }
      } else if (hierarchy->flags & rpHANIMHIERARCHYLOCALSPACEMATRICES) {
        for (i = 0; i < hierarchy->numNodes; i++) {
          _rwD3D9MatrixMultiplyTranspose(&matrixArray[i], &skinToBone[i],
                                         &hierarchy->pMatrixArray[i]);
        }
      } else {
        RwMatrixInvert(&inverseAtomicLTM,
                       RwFrameGetLTM(RpAtomicGetFrame(atomic)));

        for (i = 0; i < hierarchy->numNodes; i++) {
          RwMatrixMultiply(&temmatrix, &skinToBone[i],
                           &hierarchy->pMatrixArray[i]);
          _rwD3D9MatrixMultiplyTranspose(&matrixArray[i], &temmatrix,
                                         &inverseAtomicLTM);
        }
      }
    }

    _rpSkinGlobals.platform.lastHierarchy = hierarchy;
    _rpSkinGlobals.platform.lastRenderFrame = RWSRCGLOBAL(renderFrame);
    _rpSkinGlobals.platform.lastFrame = RpAtomicGetFrame(atomic);
  }

  return _rpSkinGlobals.matrixCache.aligned;
}

RwMatrix *_rwD3D9SkinPrepareMatrix(RpAtomic *atomic, RpSkin *skin,
                                   RpHAnimHierarchy *hierarchy) {
  if (_rpSkinGlobals.platform.lastHierarchy != hierarchy ||
      _rpSkinGlobals.platform.lastRenderFrame != RWSRCGLOBAL(renderFrame) ||
      _rpSkinGlobals.platform.lastFrame != RpAtomicGetFrame(atomic)) {
    RwMatrix *matrixArray;
    RwInt32 i;

    _rpSkinPrepareAtomicMatrix(atomic, skin, hierarchy);

    matrixArray = _rpSkinGlobals.matrixCache.aligned;

    for (i = 0; i < hierarchy->numNodes; i++) {
      matrixArray->flags = 0;
      matrixArray->pad1 = 0;
      matrixArray->pad2 = 0;
      matrixArray->pad3 = 0;
      matrixArray++;
    }

    _rpSkinGlobals.platform.lastHierarchy = hierarchy;
    _rpSkinGlobals.platform.lastRenderFrame = RWSRCGLOBAL(renderFrame);
    _rpSkinGlobals.platform.lastFrame = RpAtomicGetFrame(atomic);
  }

  return _rpSkinGlobals.matrixCache.aligned;
}
