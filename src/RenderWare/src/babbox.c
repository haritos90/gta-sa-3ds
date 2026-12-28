#include <rwcore.h>

/* The file's RCS id, which the exe holds with these bytes */
static const char rcsid[] =
    "@@(#)$Id: //RenderWare/RW36Active/rwsdk/src/babbox.c#1 $";

/* RwBBox and the functions' declarations come from rwplcore.h (sup at 0, inf at
 * 0xc) */

RwBBox *RwBBoxCalculate(RwBBox *boundBox, const RwV3d *verts,
                        RwInt32 numVerts) {
  boundBox->inf = *verts;
  boundBox->sup = *verts;

  verts++;
  numVerts--;

  while (numVerts--) {
    if (boundBox->inf.x > verts->x) {
      boundBox->inf.x = verts->x;
    }
    if (boundBox->inf.y > verts->y) {
      boundBox->inf.y = verts->y;
    }
    if (boundBox->inf.z > verts->z) {
      boundBox->inf.z = verts->z;
    }

    if (boundBox->sup.x < verts->x) {
      boundBox->sup.x = verts->x;
    }
    if (boundBox->sup.y < verts->y) {
      boundBox->sup.y = verts->y;
    }
    if (boundBox->sup.z < verts->z) {
      boundBox->sup.z = verts->z;
    }

    verts++;
  }

  return boundBox;
}

RwBBox *RwBBoxInitialize(RwBBox *boundBox, const RwV3d *vertex) {
  boundBox->inf = *vertex;
  boundBox->sup = *vertex;

  return boundBox;
}

RwBBox *RwBBoxAddPoint(RwBBox *boundBox, const RwV3d *vertex) {
  if (boundBox->inf.x > vertex->x) {
    boundBox->inf.x = vertex->x;
  }
  if (boundBox->inf.y > vertex->y) {
    boundBox->inf.y = vertex->y;
  }
  if (boundBox->inf.z > vertex->z) {
    boundBox->inf.z = vertex->z;
  }
  if (boundBox->sup.x < vertex->x) {
    boundBox->sup.x = vertex->x;
  }
  if (boundBox->sup.y < vertex->y) {
    boundBox->sup.y = vertex->y;
  }
  if (boundBox->sup.z < vertex->z) {
    boundBox->sup.z = vertex->z;
  }

  return boundBox;
}

RwBool RwBBoxContainsPoint(const RwBBox *boundBox, const RwV3d *vertex) {
  if (boundBox->inf.x > vertex->x) {
    return FALSE;
  }
  if (boundBox->inf.y > vertex->y) {
    return FALSE;
  }
  if (boundBox->inf.z > vertex->z) {
    return FALSE;
  }
  if (boundBox->sup.x < vertex->x) {
    return FALSE;
  }
  if (boundBox->sup.y < vertex->y) {
    return FALSE;
  }
  if (boundBox->sup.z < vertex->z) {
    return FALSE;
  }

  return TRUE;
}
