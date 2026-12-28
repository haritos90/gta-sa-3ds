#include <rpworld.h>
#include <rwcore.h>
/* RWERROR: rpdbgerr.h's release one, with the world plugin's ID from this
 * folder's rpplugin.h */
#include <rpdbgerr.h>

/* The file's RCS id, which the exe holds with these bytes */
static const char rcsid[] =
    "@@(#)$Id: //RenderWare/RW36Active/rwsdk/world/bamatlst.c#1 $";

/* how many entries a full material list grows by: name ours, not the original's
 * (unconfirmed) */
#define rpMATERIALLISTGRANULARITY 20

RpMaterialList *_rpMaterialListDeinitialize(RpMaterialList *matList) {
  RpMaterial **materialArray = matList->materials;

  if (materialArray) {
    RwInt32 materialCount = matList->numMaterials;
    RwInt32 nI;

    for (nI = 0; nI < materialCount; nI++) {
      RpMaterialDestroy(materialArray[nI]);
      materialArray[nI] = NULL;
    }

    RwFree(materialArray);
    matList->materials = NULL;
  }

  matList->numMaterials = 0;
  matList->space = 0;

  return matList;
}

RpMaterialList *_rpMaterialListInitialize(RpMaterialList *matList) {
  matList->space = 0;
  matList->materials = NULL;
  matList->numMaterials = 0;

  return matList;
}

RpMaterial **_rpMaterialListAlloc(RwUInt32 count) {
  RpMaterial **result;
  RwUInt32 memSize = sizeof(RpMaterial *) * count;

  result = (RpMaterial **)RwMalloc(
      memSize, rwMEMHINTFLAG_RESIZABLE | rwMEMHINTDUR_EVENT | rwID_MATLIST);

  return result;
}

RpMaterialList *_rpMaterialListCopy(RpMaterialList *matListOut,
                                    const RpMaterialList *matListIn) {
  RwInt32 i;

  matListOut->numMaterials = matListIn->numMaterials;
  matListOut->space = matListIn->space;
  matListOut->materials = NULL;

  if (matListIn->materials) {
    matListOut->materials = _rpMaterialListAlloc(matListOut->space);
    if (!matListOut->materials) {
      size_t memSize = sizeof(RpMaterial *) * matListOut->space;
      RWERROR((E_RW_NOMEM, memSize));
      return NULL;
    }

    for (i = 0; i < matListOut->numMaterials; i++) {
      matListOut->materials[i] = matListIn->materials[i];
      matListOut->materials[i]->refCount++;
    }

    for (; i < matListOut->space; i++)
      matListOut->materials[i] = NULL;
  }

  return matListOut;
}

RpMaterial *_rpMaterialListGetMaterial(const RpMaterialList *matList,
                                       RwInt32 matIndex) {
  return matList->materials[matIndex];
}

RpMaterialList *_rpMaterialListSetSize(RpMaterialList *matList, RwInt32 size) {
  if (matList->space < size) {
    RpMaterial **materials;
    size_t memSize = sizeof(RpMaterial *) * size;

    if (matList->materials)
      materials = (RpMaterial **)RwRealloc(
          matList->materials, memSize,
          rwMEMHINTFLAG_RESIZABLE | rwMEMHINTDUR_EVENT | rwID_MATLIST);
    else
      materials = (RpMaterial **)RwMalloc(
          memSize, rwMEMHINTFLAG_RESIZABLE | rwMEMHINTDUR_EVENT | rwID_MATLIST);

    if (!materials) {
      RWERROR((E_RW_NOMEM, memSize));
      return NULL;
    }

    matList->materials = materials;
    matList->space = size;
  }

  return matList;
}

RwInt32 _rpMaterialListAppendMaterial(RpMaterialList *matList,
                                      RpMaterial *material) {
  RpMaterial **materials;
  RwUInt32 count;
  size_t memSize;

  if (matList->space > matList->numMaterials) {
    matList->materials[matList->numMaterials] = material;
    material->refCount++;
    matList->numMaterials++;
  } else {
    count = matList->space + rpMATERIALLISTGRANULARITY;
    memSize = sizeof(RpMaterial *) * count;

    if (matList->materials)
      materials = (RpMaterial **)RwRealloc(
          matList->materials, memSize,
          rwMEMHINTFLAG_RESIZABLE | rwMEMHINTDUR_EVENT | rwID_MATLIST);
    else
      materials = _rpMaterialListAlloc(count);

    if (!materials) {
      RWERROR((E_RW_NOMEM, memSize));
      return -1;
    }

    matList->materials = materials;
    matList->space += rpMATERIALLISTGRANULARITY;

    materials[matList->numMaterials] = material;
    material->refCount++;
    matList->numMaterials++;
  }
  return matList->numMaterials - 1;
}

RwInt32 _rpMaterialListFindMaterialIndex(const RpMaterialList *matList,
                                         const RpMaterial *material) {
  RwInt32 numMats = matList->numMaterials;

  while (numMats-- > 0) {
    if (matList->materials[numMats] == material)
      break;
  }

  return numMats;
}

static RwUInt32 MaterialListStreamGetSizeActual(const RpMaterialList *matList) {
  RwUInt32 size = sizeof(RwInt32) + sizeof(RwInt32) * matList->numMaterials;

  return size;
}

RwUInt32 _rpMaterialListStreamGetSize(const RpMaterialList *matList) {
  RwInt32 i;
  RwUInt32 size = rwCHUNKHEADERSIZE + MaterialListStreamGetSizeActual(matList);

  for (i = 0; i < matList->numMaterials; i++) {
    RwInt32 j = i;

    while (j--) {
      if (matList->materials[j] == matList->materials[i])
        break;
    }

    if (j < 0)
      size +=
          RpMaterialStreamGetSize(matList->materials[i]) + rwCHUNKHEADERSIZE;
  }

  return size;
}

const RpMaterialList *_rpMaterialListStreamWrite(const RpMaterialList *matList,
                                                 RwStream *stream) {
  RwInt32 i, j;

  if (!RwStreamWriteChunkHeader(stream, rwID_MATLIST,
                                _rpMaterialListStreamGetSize(matList)))
    return NULL;

  if (!RwStreamWriteChunkHeader(stream, rwID_STRUCT,
                                MaterialListStreamGetSizeActual(matList)))
    return NULL;

  if (!RwStreamWriteInt32(stream, &matList->numMaterials, sizeof(RwInt32)))
    return NULL;

  for (i = 0; i < matList->numMaterials; i++) {
    j = i;
    while (j--) {
      if (matList->materials[j] == matList->materials[i])
        break;
    }

    if (!RwStreamWriteInt32(stream, &j, sizeof(RwInt32)))
      return NULL;
  }

  for (i = 0; i < matList->numMaterials; i++) {
    j = i;
    while (j--) {
      if (matList->materials[j] == matList->materials[i])
        break;
    }

    if (j < 0) {
      if (!RpMaterialStreamWrite(matList->materials[i], stream))
        return NULL;
    }
  }

  return matList;
}

RpMaterialList *_rpMaterialListStreamRead(RwStream *stream,
                                          RpMaterialList *matList) {
  RwInt32 len;
  RwInt32 *matindex;
  RwInt32 i;
  RwUInt32 size, version;

  if (!RwStreamFindChunk(stream, rwID_STRUCT, &size, &version))
    return NULL;

  if (version >= rwLIBRARYBASEVERSION && version <= rwLIBRARYCURRENTVERSION) {
    RwBool status;

    status = RwStreamReadInt32(stream, &len, sizeof(RwInt32)) != NULL;
    if (!status)
      return NULL;

    _rpMaterialListInitialize(matList);

    if (len == 0)
      return matList;

    if (!_rpMaterialListSetSize(matList, len)) {
      _rpMaterialListDeinitialize(matList);
      return NULL;
    }

    matindex = (RwInt32 *)RwMalloc(sizeof(RwInt32) * len,
                                   rwMEMHINTDUR_FUNCTION | rwID_MATERIALMODULE);

    status = RwStreamReadInt32(stream, matindex, sizeof(RwInt32) * len) != NULL;
    if (!status) {
      RwFree(matindex);
      _rpMaterialListDeinitialize(matList);
      return NULL;
    }

    for (i = 0; i < len; i++) {
      RpMaterial *material;

      if (matindex[i] < 0) {
        if (RwStreamFindChunk(stream, rwID_MATERIAL, NULL, &version)) {
          if (version >= rwLIBRARYBASEVERSION &&
              version <= rwLIBRARYCURRENTVERSION) {
            material = RpMaterialStreamRead(stream);
            if (!material) {
              RwFree(matindex);
              _rpMaterialListDeinitialize(matList);
              return NULL;
            }
          } else {
            RWERROR((E_RW_BADVERSION));
            RwFree(matindex);
            _rpMaterialListDeinitialize(matList);
            return NULL;
          }
        } else {
          RwFree(matindex);
          _rpMaterialListDeinitialize(matList);
          return NULL;
        }
      } else {
        material = _rpMaterialListGetMaterial(matList, matindex[i]);
        material->refCount++;
      }

      _rpMaterialListAppendMaterial(matList, material);
      RpMaterialDestroy(material);
    }

    RwFree(matindex);

    return matList;
  }

  RWERROR((E_RW_BADVERSION));
  return NULL;
}
