// The OpenGL driver's 2D immediate mode.
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "../../gl2toes2/emuinternal.h"
#include "../../gl2toes2/stubbedgl.h"
#include "../../src/bacamera.h"
#include "../../src/baraster.h"
#include "../../src/plcore/badevice.h"
#include "../../src/plcore/baimmedi.h"
#include "../common/barwtyp.h"
#include "drvmodel.h"

static GLenum PrimLookup[7];
static RwDevice *GlobalDevice;

// PC: the game's 2D vertices are D3D9's (RwD3D9Vertex: a D3DCOLOR, blue first
// in memory, where RWMBR's has r, g, b, a), so they're drawn from a copy with
// red and blue swapped. emu_ArraysDrawCurrent takes them at once
static RwIm2DVertex *glVertices;
static RwInt32 glVerticesSize;

static RwIm2DVertex *ToGLVertices(const RwIm2DVertex *vertices,
                                  RwInt32 numVertices) {
  if (numVertices > glVerticesSize) {
    RwIm2DVertex *grown = (RwIm2DVertex *)realloc(
        glVertices, (numVertices + 256) * sizeof(RwIm2DVertex));
    // out of memory: the old buffer is kept, and the call draws nothing
    if (!grown)
      return nullptr;
    glVertices = grown;
    glVerticesSize = numVertices + 256;
  }
  for (RwInt32 i = 0; i < numVertices; i++) {
    RwUInt32 colour = vertices[i].emissiveColor;
    glVertices[i] = vertices[i];
    glVertices[i].emissiveColor = (colour & 0xff00ff00) |
                                  ((colour >> 16) & 0xff) |
                                  ((colour & 0xff) << 16);
    // PC: D3D9 doesn't clip pretransformed vertices (D3DFVF_XYZRHW, the Im2D
    // ones) at the near and far planes, where GL clips every primitive at its
    // clip space's -w and w, so screen z is held to the depth range, 0 to 1, as
    // D3D9's depth test sees it. CHud::DrawWeaponIcon draws the weapon's icon
    // with CSprite::RenderOneXLUSprite at a distance of 1, whose screen z goes
    // below 0 when the camera's near clip is further than that (2 for a flying
    // ped, CCamera::ImproveNearClip's gFlyingPedNearClip, up to 5 in a plane or
    // helicopter): GL cut the icon, so it went away on the jet pack, in the air
    // and wherever the camera's collision pushed the near clip out (#4938).
    // Real D3D9 (the HD 630) and wined3d draw it at a near clip of 2
    if (glVertices[i].z < 0.0f)
      glVertices[i].z = 0.0f;
    else if (glVertices[i].z > 1.0f)
      glVertices[i].z = 1.0f;
  }
  return glVertices;
}

static RwBool OpenGLIm2DRenderLine(RwIm2DVertex *verts, RwInt32 numVerts,
                                   RwInt32 vert1, RwInt32 vert2) {
  RwImVertexIndex indices[2];

  indices[0] = (RwImVertexIndex)vert1;
  indices[1] = (RwImVertexIndex)vert2;

  GlobalDevice->fpIm2DRenderIndexedPrimitive(rwPRIMTYPELINELIST, verts,
                                             numVerts, indices, 2);

  return TRUE;
}

static RwBool OpenGLIm2DRenderTriangle(RwIm2DVertex *verts, RwInt32 numVerts,
                                       RwInt32 vert1, RwInt32 vert2,
                                       RwInt32 vert3) {
  RwImVertexIndex indices[3];

  indices[0] = (RwImVertexIndex)vert1;
  indices[1] = (RwImVertexIndex)vert2;
  indices[2] = (RwImVertexIndex)vert3;

  GlobalDevice->fpIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, verts, numVerts,
                                             indices, 3);

  return TRUE;
}

inline void SetupScreenSpaceProjection() {
  emu_glMatrixMode(GL_PROJECTION);
  emu_glPushMatrix();
  emu_glLoadIdentity();

  // PC: a 2D vertex's screen z is D3D9's depth buffer value, 0 at the near
  // plane and 1 at the far one (the device's zBufferNear and zBufferFar), where
  // GL's clip space runs from -1 to 1: z is taken to 2z - 1, so it lands in the
  // depth buffer as itself, as the 3D view's depths do (glFrustum's (z + 1) /
  // 2). Without it a sprite drawn with the depth test on landed half way to the
  // far plane from where the game put it (CSprite's ZBufferVal is D3D9's depth
  // of its distance), so it hid behind nearer surfaces than PC's: the coronas
  // of bollards and street lamps cut off by a straight line across the ground
  // in front of them, or gone, as the camera turned (#4931). A millionth inside
  // the range, so the 2D passes at the near screen z (the HUD, the post
  // effects) stay off GL's near clip plane itself. RQMatrix's Scale3D
  // multiplies from the left and Translate3D from the right (glScale and
  // glTranslate both do from the right), so on the identity the scale comes
  // first: z * 2i - 0.5 * 2i
  const double inside = 1.0 - 1.0 / 1048576.0;
  emu_glScaled(1.0, 1.0, 2.0 * inside);
  emu_glTranslated(0.0, 0.0, -0.5);

  if (dgGGlobals.curCamera) {
    RwRaster *frameBuffer = RwCameraGetRaster(dgGGlobals.curCamera);
    RwRaster *rasterParent = frameBuffer;

    while (rasterParent != rasterParent->parent)
      rasterParent = rasterParent->parent;

    if (frameBuffer->cType == rwRASTERTYPECAMERATEXTURE)
      emu_glScalef(1.0f, -1.0f, 1.0f);

    emu_glScaled(2.0 / frameBuffer->width, -2.0 / frameBuffer->height, 1.0);
    // PC: D3D9's pixel centres are at whole screen coordinates, GL's half way
    // between them, so a vertex is drawn half a pixel right and down, where
    // D3D9 put it (#4744). Without it, CShadowCamera's resample and blur passes
    // (D3D9's half texel in their texture coordinates, TEXELOFFSET) sampled
    // texel centres: no blur, and the real-time shadow moved a texel each pass,
    // a quarter of a metre in all. A 128th of a pixel less than half: D3D9's
    // quads at whole coordinates have their edges on its pixel centres, which
    // its top-left rule settles (a quad from y 0 to 2 covers rows 0 and 1);
    // shifted by exactly half a pixel the edges lie on GL's centres too, and GL
    // settles them the other way in a flipped target, a row lower (#4735: the
    // CCTV effect's lines, CPostEffects::CCTV, a row below the Windows
    // build's). Off the centres, both rules give D3D9's rows
    emu_glTranslated(frameBuffer->width * -0.5 + 0.5 - 1.0 / 128.0,
                     frameBuffer->height * -0.5 + 0.5 - 1.0 / 128.0, 0.0);
  }

  emu_glMatrixMode(EMU_MATRIXMODE_VIEW);
  emu_glPushMatrix();
  emu_glLoadIdentity();
  emu_glMatrixMode(GL_MODELVIEW);
  emu_glPushMatrix();
  emu_glLoadIdentity();
}

inline void CleanUpScreenSpaceProjection() {
  emu_glMatrixMode(GL_PROJECTION);
  emu_glPopMatrix();
  emu_glMatrixMode(EMU_MATRIXMODE_VIEW);
  emu_glPopMatrix();
  emu_glMatrixMode(GL_MODELVIEW);
  emu_glPopMatrix();
}

static RwBool OpenGLIm2DRenderPrimitive(RwPrimitiveType primType,
                                        RwIm2DVertex *vertices,
                                        RwInt32 numVertices) {

  SetupScreenSpaceProjection();

  vertices = ToGLVertices(vertices, numVertices);
  if (!vertices) {
    CleanUpScreenSpaceProjection();
    return FALSE;
  }
  emu_ArraysReset();
  emu_ArraysVertex(vertices, numVertices * sizeof(RwIm2DVertex), numVertices,
                   sizeof(RwIm2DVertex));
  emu_ArraysVertexAttrib(0, 3, GL_FLOAT, GL_FALSE, 0);
  emu_ArraysVertexAttrib(3, 4, GL_UNSIGNED_BYTE, GL_TRUE,
                         offsetof(RwIm2DVertex, emissiveColor));
  emu_ArraysVertexAttrib(1, 2, GL_FLOAT, GL_FALSE, offsetof(RwIm2DVertex, u));
  emu_ArraysDrawCurrent(PrimLookup[primType]);

  CleanUpScreenSpaceProjection();

  return TRUE;
}

static RwBool OpenGLIm2DRenderIndexedPrimitive(RwPrimitiveType primType,
                                               RwIm2DVertex *vertices,
                                               RwInt32 numVertices,
                                               RwImVertexIndex *indices,
                                               RwInt32 numIndices) {
  SetupScreenSpaceProjection();

  vertices = ToGLVertices(vertices, numVertices);
  if (!vertices) {
    CleanUpScreenSpaceProjection();
    return FALSE;
  }
  emu_ArraysReset();
  emu_ArraysIndices(indices, GL_UNSIGNED_SHORT, numIndices);
  emu_ArraysVertex(vertices, numVertices * sizeof(RwIm2DVertex), numVertices,
                   sizeof(RwIm2DVertex));
  emu_ArraysVertexAttrib(0, 3, GL_FLOAT, GL_FALSE, 0);
  emu_ArraysVertexAttrib(3, 4, GL_UNSIGNED_BYTE, GL_TRUE,
                         offsetof(RwIm2DVertex, emissiveColor));
  emu_ArraysVertexAttrib(1, 2, GL_FLOAT, GL_FALSE, offsetof(RwIm2DVertex, u));
  emu_ArraysDrawCurrent(PrimLookup[primType]);

  CleanUpScreenSpaceProjection();

  return TRUE;
}

void _rwOpenGLIm2DSetSubmitFuncs() {
  GlobalDevice->fpIm2DRenderPrimitive = OpenGLIm2DRenderPrimitive;
  GlobalDevice->fpIm2DRenderIndexedPrimitive = OpenGLIm2DRenderIndexedPrimitive;
}

void _rwOpenGLIm2DSetVertexFuncs(RwBool zTestOn, RwBool zWriteOn,
                                 RwBool alphaVertexOn) {}

void _rwOpenGLIm2DOpen(RwDevice *device) {
  GlobalDevice = device;

  memset(PrimLookup, 0, sizeof(PrimLookup));
  PrimLookup[rwPRIMTYPELINELIST] = GL_LINES;
  PrimLookup[rwPRIMTYPEPOLYLINE] = GL_LINE_STRIP;
  PrimLookup[rwPRIMTYPETRILIST] = GL_TRIANGLES;
  PrimLookup[rwPRIMTYPETRISTRIP] = GL_TRIANGLE_STRIP;
  PrimLookup[rwPRIMTYPETRIFAN] = GL_TRIANGLE_FAN;

  device->fpIm2DRenderLine = OpenGLIm2DRenderLine;
  device->fpIm2DRenderTriangle = OpenGLIm2DRenderTriangle;
  _rwOpenGLIm2DSetSubmitFuncs();
}

void _rwOpenGLIm2DClose() {}
