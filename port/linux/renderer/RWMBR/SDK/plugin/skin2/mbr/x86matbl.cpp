#include "../../../include/mbr/rpskin.h"
#include "../../../os/mbr/ostypes.h"
#include "../../../src/baframe.h"
#include "../../../src/plcore/bamatrix.h"
#include "../../../world/baclump.h"
#include "../../hanim/rphanim.h"
#include "../skin.h"
#include "skinmbr.h"

#define WEIGHTBITS(_w) (*(const RwInt32 *)&(_w))

RwMatrix *_rpSkinPrepareAtomicMatrix(RpAtomic *atomic, RpSkin *skin,
                                     RpHAnimHierarchy *hierarchy) {
  RwMatrix *matrixArray = nullptr;

  if (hierarchy) {
    RwInt32 i;
    const RwMatrix *skinToBone;

    matrixArray = _rpSkinGlobals.matrixCache.aligned;
    skinToBone = RpSkinGetSkinToBoneMatrices(skin);

    if (hierarchy->flags & rpHANIMHIERARCHYNOMATRICES) {
      RwFrame *frame;
      RwMatrix *ltm;
      RwMatrix inverseAtomicLTM;
      RwMatrix temmatrix;
      RwInt32 i;

      frame = RpAtomicGetFrame(atomic);
      ltm = RwFrameGetLTM(frame);
      RwMatrixInvert(&inverseAtomicLTM, ltm);

      for (i = 0; i < hierarchy->numNodes; i++) {
        RwFrame *node = hierarchy->pNodeInfo[i].pFrame;
        RwMatrix *ltm = RwFrameGetLTM(node);

        RwMatrixMultiply(&temmatrix, &skinToBone[i], ltm);
        RwMatrixMultiply(&matrixArray[i], &temmatrix, &inverseAtomicLTM);
      }
    } else if (hierarchy->flags & rpHANIMHIERARCHYLOCALSPACEMATRICES) {
      for (i = 0; i < hierarchy->numNodes; i++)
        RwMatrixMultiply(&matrixArray[i], &skinToBone[i],
                         &hierarchy->pMatrixArray[i]);
    } else {
      RwMatrix inverseAtomicLTM;
      RwMatrix temmatrix;

      RwMatrixInvert(&inverseAtomicLTM,
                     RwFrameGetLTM(RpAtomicGetFrame(atomic)));

      for (i = 0; i < hierarchy->numNodes; i++) {
        RwMatrixMultiply(&temmatrix, &skinToBone[i],
                         &hierarchy->pMatrixArray[i]);
        RwMatrixMultiply(&matrixArray[i], &temmatrix, &inverseAtomicLTM);
      }
    }
  }

  return matrixArray;
}

RwMatrix *_rpSkinPrepareAtomicMatrixWorldSpace(RpAtomic *atomic, RpSkin *skin,
                                               RpHAnimHierarchy *hierarchy) {
  RwMatrix *matrixArray = nullptr;

  if (hierarchy) {
    RwInt32 i;
    const RwMatrix *skinToBone;

    matrixArray = _rpSkinGlobals.matrixCache.aligned;
    skinToBone = RpSkinGetSkinToBoneMatrices(skin);

    if (hierarchy->flags & rpHANIMHIERARCHYNOMATRICES) {
      for (i = 0; i < hierarchy->numNodes; i++) {
        const RwMatrix *ltm = RwFrameGetLTM(hierarchy->pNodeInfo[i].pFrame);

        RwMatrixMultiply(&matrixArray[i], &skinToBone[i], ltm);
      }
    } else if (hierarchy->flags & rpHANIMHIERARCHYLOCALSPACEMATRICES) {
      const RwMatrix *localToWorld;
      RwMatrix temmatrix;

      localToWorld = RwFrameGetLTM(RpAtomicGetFrame(atomic));

      for (i = 0; i < hierarchy->numNodes; i++) {
        RwMatrixMultiply(&temmatrix, &skinToBone[i],
                         &hierarchy->pMatrixArray[i]);
        RwMatrixMultiply(&matrixArray[i], &temmatrix, localToWorld);
      }
    } else {
      for (i = 0; i < hierarchy->numNodes; i++)
        RwMatrixMultiply(&matrixArray[i], &skinToBone[i],
                         &hierarchy->pMatrixArray[i]);
    }
  }

  return matrixArray;
}

#define BLENDPOINT(_out, _in, _m, _w, _op)                                     \
  (_out)->x _op((_m)->right.x *(_in)->x + (_m)->up.x * (_in)->y +              \
                (_m)->at.x * (_in)->z + (_m)->pos.x) *                         \
      (_w);                                                                    \
  (_out)->y _op((_m)->right.y *(_in)->x + (_m)->up.y * (_in)->y +              \
                (_m)->at.y * (_in)->z + (_m)->pos.y) *                         \
      (_w);                                                                    \
  (_out)->z _op((_m)->right.z *(_in)->x + (_m)->up.z * (_in)->y +              \
                (_m)->at.z * (_in)->z + (_m)->pos.z) *                         \
      (_w)

#define BLENDNORMAL(_out, _in, _m, _w, _op)                                    \
  (_out)->x _op((_m)->right.x *(_in)->x + (_m)->up.x * (_in)->y +              \
                (_m)->at.x * (_in)->z) *                                       \
      (_w);                                                                    \
  (_out)->y _op((_m)->right.y *(_in)->x + (_m)->up.y * (_in)->y +              \
                (_m)->at.y * (_in)->z) *                                       \
      (_w);                                                                    \
  (_out)->z _op((_m)->right.z *(_in)->x + (_m)->up.z * (_in)->y +              \
                (_m)->at.z * (_in)->z) *                                       \
      (_w)

void _rpSkinGenericMatrixBlend(RwInt32 numVertices,
                               const RwMatrixWeights *matrixWeightsMap,
                               const RwUInt32 *matrixIndexMap,
                               const RwMatrix *matrixArray, RwUInt8 *vertices,
                               const RwV3d *originalVertices, RwUInt8 *normals,
                               const RwV3d *originalNormals, RwUInt32 stride) {
  RwInt32 i;

  // The outputs advance by stride in the loop's increment and the inputs are
  // indexed: walking the inputs by pointer gives the loop other induction
  // variables. The original has the increments on lines of their own (344, the
  // pointer advances, at column 11; 345, the counter, at column 10: a prefix
  // ++i).
  for (i = 0; i < numVertices; vertices += stride, normals += stride, ++i) {
    const RwUInt32 matrixIndices = matrixIndexMap[i];
    const RwMatrixWeights *matrixWeights = &matrixWeightsMap[i];
    const RwMatrix *matrix;

    if (WEIGHTBITS(matrixWeights->w0) > 0) {
      matrix = &matrixArray[matrixIndices & 0xFF];
      BLENDPOINT((RwV3d *)vertices, &originalVertices[i], matrix,
                 matrixWeights->w0, =);
      if (originalNormals) {
        BLENDNORMAL((RwV3d *)normals, &originalNormals[i], matrix,
                    matrixWeights->w0, =);
      }

      if (WEIGHTBITS(matrixWeights->w1) > 0) {
        matrix = &matrixArray[(matrixIndices >> 8) & 0xFF];
        BLENDPOINT((RwV3d *)vertices, &originalVertices[i], matrix,
                   matrixWeights->w1, +=);
        if (originalNormals) {
          BLENDNORMAL((RwV3d *)normals, &originalNormals[i], matrix,
                      matrixWeights->w1, +=);
        }

        if (WEIGHTBITS(matrixWeights->w2) > 0) {
          matrix = &matrixArray[(matrixIndices >> 16) & 0xFF];
          BLENDPOINT((RwV3d *)vertices, &originalVertices[i], matrix,
                     matrixWeights->w2, +=);
          if (originalNormals) {
            BLENDNORMAL((RwV3d *)normals, &originalNormals[i], matrix,
                        matrixWeights->w2, +=);
          }

          if (WEIGHTBITS(matrixWeights->w3) > 0) {
            matrix = &matrixArray[(matrixIndices >> 24) & 0xFF];
            BLENDPOINT((RwV3d *)vertices, &originalVertices[i], matrix,
                       matrixWeights->w3, +=);
            if (originalNormals) {
              BLENDNORMAL((RwV3d *)normals, &originalNormals[i], matrix,
                          matrixWeights->w3, +=);
            }
          }
        }
      }
    }
  }
}
