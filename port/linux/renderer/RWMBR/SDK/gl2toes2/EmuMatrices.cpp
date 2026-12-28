#include "../rq/RQMatrix.h"
#include "../rq/RQVector.h"
#include "emuinternal.h"
#include "glinterface.h"
#include "stubbedgl.h"
#include <math.h>
#include <string.h>

struct EmulatedMatrixStack {
  RQMatrix mat[8];
  int curDepth;

  EmulatedMatrixStack() : curDepth(0) {}

  RQMatrix *GetCurMatrix() { return &mat[curDepth]; }

  void PushMatrix() {
    curDepth++;
    *GetCurMatrix() = GetCurMatrix()[-1];
    GetCurMatrix()->dirty = true;
  }

  void PopMatrix() {
    curDepth--;
    mat[curDepth].dirty = true;
  }

  void PushAndLoadMatrix(float *rwMatrix) {
    curDepth++;

    memcpy(mat[curDepth].arr, rwMatrix, 15 * sizeof(float));

    mat[curDepth].f41 = 0.0f;
    mat[curDepth].f42 = 0.0f;
    mat[curDepth].f43 = 0.0f;
    mat[curDepth].f44 = 1.0f;

    mat[curDepth].dirty = true;
  }
};

EmulatedMatrixStack ModelViewStack;
EmulatedMatrixStack ViewStack;
EmulatedMatrixStack ProjectionStack;
EmulatedMatrixStack TextureStack;

RQMatrix *GetCurrentObjectMatrix() { return ModelViewStack.GetCurMatrix(); }

RQMatrix *GetCurrentViewMatrix() { return ViewStack.GetCurMatrix(); }

RQMatrix *GetCurrentProjectionMatrix() {
  return ProjectionStack.GetCurMatrix();
}

RQMatrix *GetCurrentTextureMatrix() { return TextureStack.GetCurMatrix(); }

EmulatedMatrixStack *curStack = &ModelViewStack;

void emu_glMatrixMode(GLenum mode) {
  switch (mode) {
  case GL_MODELVIEW:
    curStack = &ModelViewStack;
    break;
  case GL_PROJECTION:
    curStack = &ProjectionStack;
    break;
  case GL_TEXTURE:
    curStack = &TextureStack;
    break;
  case EMU_MATRIXMODE_VIEW:
    curStack = &ViewStack;
    break;
  }
}

void emu_glPushMatrix() { curStack->PushMatrix(); }

void emu_glPushAndLoadMatrix(float *m) { curStack->PushAndLoadMatrix(m); }

void emu_glPopMatrix() { curStack->PopMatrix(); }

void emu_glLoadIdentity() { *curStack->GetCurMatrix() = RQMatrix::Identity; }

void emu_glMultMatrixd(const GLdouble *m) {
  RQMatrix otherMatrix(m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7], m[8],
                       m[9], m[10], m[11], m[12], m[13], m[14], m[15]);
  *curStack->GetCurMatrix() *= otherMatrix;
}

void emu_glMultMatrixf(const GLfloat *m) {
  RQMatrix otherMatrix(m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7], m[8],
                       m[9], m[10], m[11], m[12], m[13], m[14], m[15]);
  *curStack->GetCurMatrix() *= otherMatrix;
}

void emu_glRotated(GLdouble angle, GLdouble x, GLdouble y, GLdouble z) {
  emu_glRotatef(angle, x, y, z);
}

void emu_glRotatef(GLfloat angle, GLfloat x, GLfloat y, GLfloat z) {
  RQVector vec(x, y, z, 0.0f);
  vec.normalizeXYZ();

  float a = angle * 3.14159265f / 180.0f;
  float c = cosf(a);
  float s = sinf(a);
  float ic = 1.0f - c;

  RQMatrix rotateMat(
      c + vec.x * vec.x * ic, vec.y * vec.x * ic + vec.z * s,
      vec.x * vec.z * ic - vec.y * s, 0.0f, vec.y * vec.x * ic - vec.z * s,
      c + vec.y * vec.y * ic, vec.y * vec.z * ic + vec.x * s, 0.0f,
      vec.x * vec.z * ic + vec.y * s, vec.y * vec.z * ic - vec.x * s,
      c + vec.z * vec.z * ic, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f);
  *curStack->GetCurMatrix() *= rotateMat;
}

void emu_glScaled(GLdouble x, GLdouble y, GLdouble z) { emu_glScalef(x, y, z); }

void emu_glScalef(GLfloat x, GLfloat y, GLfloat z) {
  curStack->GetCurMatrix()->Scale3D(x, y, z);
}

void emu_glTranslated(GLdouble x, GLdouble y, GLdouble z) {
  emu_glTranslatef(x, y, z);
}

void emu_glTranslatef(GLfloat x, GLfloat y, GLfloat z) {
  curStack->GetCurMatrix()->Translate3D(x, y, z);
}

void emu_glFrustum(GLdouble dleft, GLdouble dright, GLdouble dbottom,
                   GLdouble dtop, GLdouble dzNear, GLdouble dzFar) {
  float left = dleft;
  float right = dright;
  float bottom = dbottom;
  float top = dtop;
  float zNear = dzNear;
  float zFar = dzFar;
  float zDiff = 1.0 / (dzFar - dzNear);
  float zDiffInv;

  // clang-format off
    *curStack->GetCurMatrix() *= RQMatrix(
        2.0f * zNear / (right - left), 0.0f, 0.0f, 0.0f,
        0.0f, 2.0f * zNear / (top - bottom), 0.0f, 0.0f,
        (right + left) / (right - left), (top + bottom) / (top - bottom), -(zFar + zNear) * zDiff, -1.0f,
        0.0f, 0.0f, -(2.0f * zFar * zNear) * zDiff, 0.0f);
  // clang-format on
}

void emu_glOrtho(GLdouble dleft, GLdouble dright, GLdouble dbottom,
                 GLdouble dtop, GLdouble dzNear, GLdouble dzFar) {
  float left = dleft;
  float right = dright;
  float bottom = dbottom;
  float top = dtop;
  float zNear = dzNear;
  float zFar = dzFar;
  float zDiff = zFar - zNear;

  // clang-format off
    *curStack->GetCurMatrix() *= RQMatrix(
        2.0f / (right - left), 0.0f, 0.0f, 0.0f,
        0.0f, 2.0f / (top - bottom), 0.0f, 0.0f,
        0.0f, 0.0f, -2.0f / zDiff, 0.0f,
        -(right + left) / (right - left), -(top + bottom) / (top - bottom), -(zFar + zNear) / zDiff, 1.0f);
  // clang-format on
}
