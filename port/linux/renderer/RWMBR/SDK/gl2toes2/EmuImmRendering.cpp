#include "../rq/RQBuffer.h"
#include "../rq/RQVector.h"
#include "../rq/RenderQueue.h"
#include "emuinternal.h"
#include "emushader.h"
#include "emutypebuffer.h"
#include "stubbedgl.h"
#include <stdlib.h>
#include <string.h>

// defined elsewhere; which headers declared these isn't in the DWARF
RQDrawMode GLDrawModeToRQ(GLenum mode); // ImplArrays.cpp
void RQDrawNonIndexed(RQShader *withShader, RQDrawMode mode,
                      unsigned int offset, unsigned int count); // RQDraw.cpp

// The glBegin/glEnd arrays, in RQVertexAttributeType's order (VAT_Position,
// VAT_TexCoord, VAT_Normal, VAT_Color): glEnd hands Arrays[i] to the vertex
// description as attribute i
struct ImmModeStorage {
  union {
    struct {
      EmuTypeBuffer VertexArray;
      EmuTypeBuffer TexCoordArray;
      EmuTypeBuffer NormalArray;
      EmuTypeBuffer ColorArray;
    };
    EmuTypeBuffer Arrays[4];
  };
};

ImmModeStorage Imm;
bool storageInited = false;

GLenum ImmArrayMode;
RQVertexBufferDescription desc;
RQVector GlobalColor(1.0f, 1.0f, 1.0f, 1.0f);
bool GlobalColorDirty = true;

void SetGlobalColor(float r, float g, float b, float a) {
  if (GlobalColor.Set(r, g, b, a))
    GlobalColorDirty = true;
}

RQVector &GetGlobalColor() { return GlobalColor; }

bool &GetGlobalColorDirty() { return GlobalColorDirty; }

EmuTypeBuffer *GetImmediateVertexArray() { return &Imm.VertexArray; }

EmuTypeBuffer *GetImmediateColorArray() { return &Imm.ColorArray; }

EmuTypeBuffer *GetImmediateTexCoordArray() { return &Imm.TexCoordArray; }

EmuTypeBuffer *GetImmediateNormalArray() { return &Imm.NormalArray; }

void emu_glBegin(GLenum mode) {
  if (!storageInited) {
    memset(&Imm, 0, sizeof(Imm));
    storageInited = true;
  }
  // between glBegin and glEnd: glColor4* add to the colour array instead of
  // setting the global colour
  curEmulatorStateFlags |= EMUFLAG_INBEGINEND;
  Imm.VertexArray.Reset();
  Imm.ColorArray.Reset();
  Imm.TexCoordArray.Reset();
  Imm.NormalArray.Reset();
  ImmArrayMode = mode;
}

void QueueImmCPUData() {
  renderQueue->QueueAlign();
  for (unsigned int i = 0; i < 4; i++) {
    if (Imm.Arrays[i].GetNum() > 0)
      renderQueue->QueueData(Imm.Arrays[i].GetData(), Imm.Arrays[i].GetSize());
  }
  renderQueue->QueueAlign();
}

void emu_glEndInternal() {
  curEmulatorStateFlags &= ~EMUFLAG_INBEGINEND;
  unsigned int totalSize = 0;
  unsigned int totalStride = 0;
  for (unsigned int i = 0; i < 4; i++) {
    if (Imm.Arrays[i].GetNum() > 0) {
      desc.SetAttribute(
          (RQVertexAttributeType)i, Imm.Arrays[i].GetValuesPerConstant(),
          Imm.Arrays[i].GetType(), Imm.Arrays[i].ShouldNormalize(),
          Imm.Arrays[i].GetTypeSize(), totalSize);
      const unsigned int curSize = Imm.Arrays[i].GetSize();
      totalSize += curSize;
    } else
      desc.DisableAttribute((RQVertexAttributeType)i);
  }
  renderQueue->PrepareFor(totalSize + 64);
  RQVertexBuffer::Set(NULL, totalSize, QueueImmCPUData);
  RQSetDescription(desc);
  RQDrawNonIndexed(EmuShader::curSelectedShader, GLDrawModeToRQ(ImmArrayMode),
                   0, Imm.VertexArray.GetNum());
}

// Picks the shader for what the arrays hold, then draws them
void emu_glEnd() {
  // texture coordinates: four components are projective (the shader divides by
  // w), integers are fixed point (the shader divides by 512)
  if (Imm.TexCoordArray.GetNum() > 0) {
    if (Imm.TexCoordArray.GetValuesPerConstant() == 4)
      curShaderStateFlags |= SHADERFLAG_TEXCOORDPROJECTED;
    else
      curShaderStateFlags &= ~SHADERFLAG_TEXCOORDPROJECTED;
    if (Imm.TexCoordArray.GetType() == VAF_Float)
      curShaderStateFlags &= ~SHADERFLAG_TEXCOORDFIXED;
    else
      curShaderStateFlags |= SHADERFLAG_TEXCOORDFIXED;
  } else
    curShaderStateFlags &= ~SHADERFLAG_TEXCOORDPROJECTED;

  // per-vertex colours, or the global colour (ImplShader sets it as a constant
  // attribute)
  if (Imm.ColorArray.GetNum() > 0) {
    curEmulatorStateFlags |= EMUFLAG_VERTEXCOLORS;
    curShaderStateFlags &= ~SHADERFLAG_GLOBALCOLOR;
  } else {
    curEmulatorStateFlags &= ~EMUFLAG_VERTEXCOLORS;
    curShaderStateFlags |= SHADERFLAG_GLOBALCOLOR;
  }

  if (Imm.NormalArray.GetNum() > 0 && Imm.NormalArray.GetType() == VAF_UByte)
    curShaderStateFlags |= SHADERFLAG_BYTENORMALS;
  else
    curShaderStateFlags &= ~SHADERFLAG_BYTENORMALS;
  // no skinning in immediate mode
  curShaderStateFlags &= ~SHADERFLAG_SKIN;

  EmuShader::AssignShader(Imm.NormalArray.GetNum() > 0);
  emu_glEndInternal();
}

void emu_glColor3b(GLbyte red, GLbyte green, GLbyte blue) {
  Imm.ColorArray.Add4<signed char, VAF_Byte>(red, green, blue, 127);
}

void emu_glColor3bv(const GLbyte *v) {
  Imm.ColorArray.Add4<signed char, VAF_Byte>(v[0], v[1], v[2], 127);
}

void emu_glColor3d(GLdouble red, GLdouble green, GLdouble blue) {
  Imm.ColorArray.Add3<float, VAF_Float>((float)red, (float)green, (float)blue);
}

void emu_glColor3dv(const GLdouble *v) {
  Imm.ColorArray.Add3<float, VAF_Float>((float)v[0], (float)v[1], (float)v[2]);
}

void emu_glColor3f(GLfloat red, GLfloat green, GLfloat blue) {
  Imm.ColorArray.Add3<float, VAF_Float>(red, green, blue);
}

void emu_glColor3fv(const GLfloat *v) {
  Imm.ColorArray.Add3<float, VAF_Float>(v[0], v[1], v[2]);
}

void emu_glColor3s(GLshort red, GLshort green, GLshort blue) {
  Imm.ColorArray.Add4<short, VAF_Short>(red, green, blue, 0x7fff);
}

void emu_glColor3sv(const GLshort *v) {
  Imm.ColorArray.Add4<short, VAF_Short>(v[0], v[1], v[2], 0x7fff);
}

void emu_glColor3ub(GLubyte red, GLubyte green, GLubyte blue) {
  Imm.ColorArray.Add4<unsigned char, VAF_UByte>(red, green, blue, 255);
}

void emu_glColor3ubv(const GLubyte *v) {
  Imm.ColorArray.Add4<unsigned char, VAF_UByte>(v[0], v[1], v[2], 255);
}

void emu_glColor3us(GLushort red, GLushort green, GLushort blue) {
  Imm.ColorArray.Add4<unsigned short, VAF_UShort>(red, green, blue, 0xffff);
}

void emu_glColor3usv(const GLushort *v) {
  Imm.ColorArray.Add4<unsigned short, VAF_UShort>(v[0], v[1], v[2], 0xffff);
}

void emu_glColor4b(GLbyte red, GLbyte green, GLbyte blue, GLbyte alpha) {
  if (curEmulatorStateFlags & EMUFLAG_INBEGINEND)
    Imm.ColorArray.Add4<signed char, VAF_Byte>(red, green, blue, alpha);
  else
    SetGlobalColor(red / 127.0f, green / 127.0f, blue / 127.0f, alpha / 127.0f);
}

void emu_glColor4bv(const GLbyte *v) {
  if (curEmulatorStateFlags & EMUFLAG_INBEGINEND)
    Imm.ColorArray.Add4<signed char, VAF_Byte>(v[0], v[1], v[2], v[3]);
  else
    SetGlobalColor(v[0] / 127.0f, v[1] / 127.0f, v[2] / 127.0f, v[3] / 127.0f);
}

void emu_glColor4d(GLdouble red, GLdouble green, GLdouble blue,
                   GLdouble alpha) {
  if (curEmulatorStateFlags & EMUFLAG_INBEGINEND)
    Imm.ColorArray.Add4<float, VAF_Float>((float)red, (float)green, (float)blue,
                                          (float)alpha);
  else
    SetGlobalColor((float)red, (float)green, (float)blue, (float)alpha);
}

void emu_glColor4dv(const GLdouble *v) {
  if (curEmulatorStateFlags & EMUFLAG_INBEGINEND)
    Imm.ColorArray.Add4<float, VAF_Float>((float)v[0], (float)v[1], (float)v[2],
                                          (float)v[3]);
  else
    SetGlobalColor((float)v[0], (float)v[1], (float)v[2], (float)v[3]);
}

void emu_glColor4f(GLfloat red, GLfloat green, GLfloat blue, GLfloat alpha) {
  if (curEmulatorStateFlags & EMUFLAG_INBEGINEND)
    Imm.ColorArray.Add4<float, VAF_Float>(red, green, blue, alpha);
  else
    SetGlobalColor(red, green, blue, alpha);
}

void emu_glColor4fv(const GLfloat *v) {
  if (curEmulatorStateFlags & EMUFLAG_INBEGINEND)
    Imm.ColorArray.Add4<float, VAF_Float>(v[0], v[1], v[2], v[3]);
  else
    SetGlobalColor(v[0], v[1], v[2], v[3]);
}

void emu_glColor4s(GLshort red, GLshort green, GLshort blue, GLshort alpha) {
  if (curEmulatorStateFlags & EMUFLAG_INBEGINEND)
    Imm.ColorArray.Add4<short, VAF_Short>(red, green, blue, alpha);
  else
    SetGlobalColor(red / 32677.0f, green / 32677.0f, blue / 32677.0f,
                   alpha / 32677.0f);
}

void emu_glColor4sv(const GLshort *v) {
  if (curEmulatorStateFlags & EMUFLAG_INBEGINEND)
    Imm.ColorArray.Add4<short, VAF_Short>(v[0], v[1], v[2], v[3]);
  else
    SetGlobalColor(v[0] / 32677.0f, v[1] / 32677.0f, v[2] / 32677.0f,
                   v[3] / 32677.0f);
}

void emu_glColor4ub(GLubyte red, GLubyte green, GLubyte blue, GLubyte alpha) {
  if (curEmulatorStateFlags & EMUFLAG_INBEGINEND)
    Imm.ColorArray.Add4<unsigned char, VAF_UByte>(red, green, blue, alpha);
  else
    SetGlobalColor(red / 255.0f, green / 255.0f, blue / 255.0f, alpha / 255.0f);
}

void emu_glColor4ubv(const GLubyte *v) {
  if (curEmulatorStateFlags & EMUFLAG_INBEGINEND)
    Imm.ColorArray.Add4<unsigned char, VAF_UByte>(v[0], v[1], v[2], v[3]);
  else
    SetGlobalColor(v[0] / 255.0f, v[1] / 255.0f, v[2] / 255.0f, v[3] / 255.0f);
}

void emu_glColor4us(GLushort red, GLushort green, GLushort blue,
                    GLushort alpha) {
  if (curEmulatorStateFlags & EMUFLAG_INBEGINEND)
    Imm.ColorArray.Add4<unsigned short, VAF_UShort>(red, green, blue, alpha);
  else
    SetGlobalColor(red / 65535.0f, green / 65535.0f, blue / 65535.0f,
                   alpha / 65535.0f);
}

void emu_glColor4usv(const GLushort *v) {
  if (curEmulatorStateFlags & EMUFLAG_INBEGINEND)
    Imm.ColorArray.Add4<unsigned short, VAF_UShort>(v[0], v[1], v[2], v[3]);
  else
    SetGlobalColor(v[0] / 65535.0f, v[1] / 65535.0f, v[2] / 65535.0f,
                   v[3] / 65535.0f);
}

void emu_glTexCoord1d(GLdouble s) {
  Imm.TexCoordArray.Add1<float, VAF_Float>((float)s);
}

void emu_glTexCoord1dv(const GLdouble *v) {
  Imm.TexCoordArray.Add1<float, VAF_Float>((float)v[0]);
}

void emu_glTexCoord1f(GLfloat s) {
  Imm.TexCoordArray.Add1<float, VAF_Float>(s);
}

void emu_glTexCoord1fv(const GLfloat *v) {
  Imm.TexCoordArray.Add1<float, VAF_Float>(v[0]);
}

void emu_glTexCoord1s(GLshort s) {
  Imm.TexCoordArray.Add1<short, VAF_Short>(s);
}

void emu_glTexCoord1sv(const GLshort *v) {
  Imm.TexCoordArray.Add1<short, VAF_Short>(v[0]);
}

void emu_glTexCoord2d(GLdouble s, GLdouble t) {
  Imm.TexCoordArray.Add2<float, VAF_Float>((float)s, (float)t);
}

void emu_glTexCoord2dv(const GLdouble *v) {
  Imm.TexCoordArray.Add2<float, VAF_Float>((float)v[0], (float)v[1]);
}

void emu_glTexCoord2f(GLfloat s, GLfloat t) {
  Imm.TexCoordArray.Add2<float, VAF_Float>(s, t);
}

void emu_glTexCoord2fv(const GLfloat *v) {
  Imm.TexCoordArray.Add2<float, VAF_Float>(v[0], v[1]);
}

void emu_glTexCoord2s(GLshort s, GLshort t) {
  Imm.TexCoordArray.Add2<short, VAF_Short>(s, t);
}

void emu_glTexCoord2sv(const GLshort *v) {
  Imm.TexCoordArray.Add2<short, VAF_Short>(v[0], v[1]);
}

void emu_glTexCoord3d(GLdouble s, GLdouble t, GLdouble r) {
  Imm.TexCoordArray.Add3<float, VAF_Float>((float)s, (float)t, (float)r);
}

void emu_glTexCoord3dv(const GLdouble *v) {
  Imm.TexCoordArray.Add3<float, VAF_Float>((float)v[0], (float)v[1],
                                           (float)v[2]);
}

void emu_glTexCoord3f(GLfloat s, GLfloat t, GLfloat r) {
  Imm.TexCoordArray.Add3<float, VAF_Float>(s, t, r);
}

void emu_glTexCoord3fv(const GLfloat *v) {
  Imm.TexCoordArray.Add3<float, VAF_Float>(v[0], v[1], v[2]);
}

void emu_glTexCoord3s(GLshort s, GLshort t, GLshort r) {
  Imm.TexCoordArray.Add4<short, VAF_Short>(s, t, r, 0x7fff);
}

void emu_glTexCoord3sv(const GLshort *v) {
  Imm.TexCoordArray.Add4<short, VAF_Short>(v[0], v[1], v[2], 0x7fff);
}

void emu_glTexCoord4d(GLdouble s, GLdouble t, GLdouble r, GLdouble q) {
  Imm.TexCoordArray.Add4<float, VAF_Float>((float)s, (float)t, (float)r,
                                           (float)q);
}

void emu_glTexCoord4dv(const GLdouble *v) {
  Imm.TexCoordArray.Add4<float, VAF_Float>((float)v[0], (float)v[1],
                                           (float)v[2], (float)v[3]);
}

void emu_glTexCoord4f(GLfloat s, GLfloat t, GLfloat r, GLfloat q) {
  Imm.TexCoordArray.Add4<float, VAF_Float>(s, t, r, q);
}

void emu_glTexCoord4fv(const GLfloat *v) {
  Imm.TexCoordArray.Add4<float, VAF_Float>(v[0], v[1], v[2], v[3]);
}

void emu_glTexCoord4s(GLshort s, GLshort t, GLshort r, GLshort q) {
  Imm.TexCoordArray.Add4<short, VAF_Short>(s, t, r, q);
}

void emu_glTexCoord4sv(const GLshort *v) {
  Imm.TexCoordArray.Add4<short, VAF_Short>(v[0], v[1], v[2], v[3]);
}

void emu_glVertex2d(GLdouble x, GLdouble y) {
  Imm.VertexArray.Add2<float, VAF_Float>((float)x, (float)y);
}

void emu_glVertex2dv(const GLdouble *v) {
  Imm.VertexArray.Add2<float, VAF_Float>((float)v[0], (float)v[1]);
}

void emu_glVertex2f(GLfloat x, GLfloat y) {
  Imm.VertexArray.Add2<float, VAF_Float>(x, y);
}

void emu_glVertex2fv(const GLfloat *v) {
  Imm.VertexArray.Add2<float, VAF_Float>(v[0], v[1]);
}

void emu_glVertex2s(GLshort x, GLshort y) {
  Imm.VertexArray.Add2<short, VAF_Short>(x, y);
}

void emu_glVertex2sv(const GLshort *v) {
  Imm.VertexArray.Add2<short, VAF_Short>(v[0], v[1]);
}

void emu_glVertex3d(GLdouble x, GLdouble y, GLdouble z) {
  Imm.VertexArray.Add3<float, VAF_Float>((float)x, (float)y, (float)z);
}

void emu_glVertex3dv(const GLdouble *v) {
  Imm.VertexArray.Add3<float, VAF_Float>((float)v[0], (float)v[1], (float)v[2]);
}

void emu_glVertex3f(GLfloat x, GLfloat y, GLfloat z) {
  Imm.VertexArray.Add3<float, VAF_Float>(x, y, z);
}

void emu_glVertex3fv(const GLfloat *v) {
  Imm.VertexArray.Add3<float, VAF_Float>(v[0], v[1], v[2]);
}

void emu_glVertex3s(GLshort x, GLshort y, GLshort z) {
  Imm.VertexArray.Add4<short, VAF_Short>(x, y, z, 0x7fff);
}

void emu_glVertex3sv(const GLshort *v) {
  Imm.VertexArray.Add4<short, VAF_Short>(v[0], v[1], v[2], 0x7fff);
}

void emu_glVertex4d(GLdouble x, GLdouble y, GLdouble z, GLdouble w) {
  Imm.VertexArray.Add4<float, VAF_Float>((float)x, (float)y, (float)z,
                                         (float)w);
}

void emu_glVertex4dv(const GLdouble *v) {
  Imm.VertexArray.Add4<float, VAF_Float>((float)v[0], (float)v[1], (float)v[2],
                                         (float)v[3]);
}

void emu_glVertex4f(GLfloat x, GLfloat y, GLfloat z, GLfloat w) {
  Imm.VertexArray.Add4<float, VAF_Float>(x, y, z, w);
}

void emu_glVertex4fv(const GLfloat *v) {
  Imm.VertexArray.Add4<float, VAF_Float>(v[0], v[1], v[2], v[3]);
}

void emu_glVertex4s(GLshort x, GLshort y, GLshort z, GLshort w) {
  Imm.VertexArray.Add4<short, VAF_Short>(x, y, z, w);
}

void emu_glVertex4sv(const GLshort *v) {
  Imm.VertexArray.Add4<short, VAF_Short>(v[0], v[1], v[2], v[3]);
}

void emu_glNormal3b(GLbyte nx, GLbyte ny, GLbyte nz) {
  Imm.NormalArray.Add3<signed char, VAF_Byte>(nx, ny, nz);
}

void emu_glNormal3bv(const GLbyte *v) {
  Imm.NormalArray.Add3<signed char, VAF_Byte>(v[0], v[1], v[2]);
}

void emu_glNormal3d(GLdouble nx, GLdouble ny, GLdouble nz) {
  Imm.NormalArray.Add3<float, VAF_Float>((float)nx, (float)ny, (float)nz);
}

void emu_glNormal3dv(const GLdouble *v) {
  Imm.NormalArray.Add3<float, VAF_Float>((float)v[0], (float)v[1], (float)v[2]);
}

void emu_glNormal3f(GLfloat nx, GLfloat ny, GLfloat nz) {
  Imm.NormalArray.Add3<float, VAF_Float>(nx, ny, nz);
}

void emu_glNormal3fv(const GLfloat *v) {
  Imm.NormalArray.Add3<float, VAF_Float>(v[0], v[1], v[2]);
}

void emu_glNormal3s(GLshort nx, GLshort ny, GLshort nz) {
  Imm.NormalArray.Add4<short, VAF_Short>(nx, ny, nz, 0x7fff);
}

void emu_glNormal3sv(const GLshort *v) {
  Imm.NormalArray.Add4<short, VAF_Short>(v[0], v[1], v[2], 0x7fff);
}

RQVertexAttributeFormat GLTypeToRQ(GLenum type) {
  switch (type) {
  case GL_BYTE:
    return VAF_Byte;
  case GL_UNSIGNED_BYTE:
    return VAF_UByte;
  case GL_SHORT:
    return VAF_Short;
  case GL_UNSIGNED_SHORT:
    return VAF_UShort;
  }
  return VAF_Float;
}

// PC: which material term the vertex colour stands for under GL_COLOR_MATERIAL:
// GL_EMISSION (Android's only one) or GL_AMBIENT (D3D9's
// D3DRS_AMBIENTMATERIALSOURCE D3DMCS_COLOR1, which RwD3D9SetSurfaceProperties
// sets for a prelit mesh with a material colour); the shader reads it
// (ImplShader.cpp, SHADERFLAG_COLORMATERIALAMBIENT)
static GLenum colorMaterialMode = GL_EMISSION;

void emu_glColorMaterial(GLenum face, GLenum mode) { colorMaterialMode = mode; }

GLenum emu_GetColorMaterialMode() { return colorMaterialMode; }

void emu_ShutdownImm() {
  for (unsigned int i = 0; i < 4; i++)
    Imm.Arrays[i].Clear();
}
