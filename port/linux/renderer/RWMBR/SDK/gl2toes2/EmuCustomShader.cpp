#include "../rq/RQMatrix.h"
#include "../rq/RQShader.h"
#include "../rq/RQVector.h"
#include "emuinternal.h"
#include "emushader.h"
#include "stubbedgl.h"

EmuShader *EmuShader::curCustomShader = nullptr;

GLvoid *emu_CustomShaderCreate(const char *pixelCode, const char *vertexCode) {
  EmuShader *newShader = new EmuShader(pixelCode, vertexCode);
  return newShader;
}

void emu_CustomShaderDelete(GLvoid *toDelete) { delete (EmuShader *)toDelete; }

void emu_CustomShaderSet(GLvoid *withShader) {
  EmuShader::SetCustomShader((EmuShader *)withShader);
  curAssignedShader = nullptr;
  if (withShader)
    EmuShader::curSelectedShader = ((EmuShader *)withShader)->GetShader();
}

GLvoid *emu_GetCustomShader() { return EmuShader::curCustomShader; }

void emu_CustomShaderUniform(GLvoid *withShader, unsigned int id, int numFloats,
                             GLfloat *floatData) {
  RQShader *shader = ((EmuShader *)withShader)->GetShader();
  shader->SetVectorConstant((RQShaderVectorConstantID)id, floatData, numFloats);
}

RQVector waterVars(0.0f, 0.0f, 0.0f, 1.0f);

// PC: Android's water detail shader isn't PC's (item 8): PC's CWaterLevel never
// calls this, and nothing is set
void emu_SetWater(GLboolean enabled) {}

// The water shader's constants: the animation time, and two fixed factors (1/90
// and 0.65)
void emu_SetWaterTime(float val) {
  static float waterAlphaDist = 1.0f / 90.0f;
  static float waterSpecMult = 0.65f;

  waterVars.x = val;
  waterVars.y = waterAlphaDist;
  waterVars.z = waterSpecMult;
}

float colorInterp;

void emu_SetSecondVertexColor(GLboolean enabled, GLfloat interpAmt) {
  if (enabled) {
    curShaderStateFlags |= SHADERFLAG_COLOR2;
    colorInterp = interpAmt;
  } else
    curShaderStateFlags &= ~SHADERFLAG_COLOR2;
}

// values is a column-major 4x4 GL matrix. Only its 2D affine part goes into the
// current texture matrix: the x and y rows of the first two columns and of the
// translation (values[12], values[13]); the rest stays the identity
void emu_SetTextureMatrixEnabled(float *values, GLboolean with) {
  if (with) {
    curShaderStateFlags |= SHADERFLAG_TEXMATRIX;

    RQMatrix *mat = GetCurrentTextureMatrix();
    *mat = RQMatrix::Identity;
    mat->f11 = values[0];
    mat->f21 = values[1];
    mat->f12 = values[4];
    mat->f22 = values[5];
    mat->f13 = values[12];
    mat->f23 = values[13];
  } else
    curShaderStateFlags &= ~SHADERFLAG_TEXMATRIX;
}
