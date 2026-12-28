// PC: not Android's. The emulator's side of what PC's custom pipelines
// (CCustomCarEnvMapPipeline, CCustomBuildingPipeline,
// CCustomBuildingDNPipeline: renderer/pipes/, #4451) ask of D3D9's fixed
// function beyond what the emulator has:
//  - texture stage 1: an env map at the camera-space normal
//  (D3DTSS_TCI_CAMERASPACENORMAL) or at the second texture
//    coordinates, through a texture transform (optionally projected), added to
//    or blended with stage 0's result (SHADERFLAG_PCENVMAP,
//    SHADERFLAG_PCENVMAP2), or combined as PC's matfx pipeline's stages and
//    pixel shaders do (emu_PCSetStageOp);
//  - one more directional light with D3D9's specular (D3DRS_SPECULARENABLE, a
//  viewer at infinity), and that light's
//    ambient and diffuse (SHADERFLAG_PCSPECULAR).
// The shader lines are RQES2ShaderBuilder.cpp's, under the same flags;
// EmuShader::Select (ImplShader.cpp) sets the uniforms from here.
#include "../rq/RQShader.h"
#include "../rq/RQTexture.h"
#include "emuinternal.h"
#include "stubbedgl.h"

namespace {

float envU[4] = {1.0f, 0.0f, 0.0f, 0.0f};
float envV[4] = {0.0f, 1.0f, 0.0f, 0.0f};
float envW[4] = {0.0f, 0.0f, 0.0f, 1.0f};
float envCombine[4]; // x, y, z: the sum's weights; w: the stage's op
                     // (EmuPCStageOp)

float specDirection[3] = {0.0f, 0.0f, 1.0f};
float specColor[3];
float specLight[3];

} // namespace

void emu_PCSetEnvMap(void *texture, GLboolean fromTexCoord1, const float *u,
                     const float *v, const float *w, float coefficient,
                     float diffuseWeight, float blend) {
  curShaderStateFlags &= ~SHADERFLAG_PCENVMAPS;
  curShaderStateFlags |=
      fromTexCoord1 ? SHADERFLAG_PCENVMAP2 : SHADERFLAG_PCENVMAP;

  RQTexture *tex = (RQTexture *)texture;
  tex->Select(1);
  tex->SetWrap(WM_Repeat, WM_Repeat);

  for (int i = 0; i < 4; i++) {
    envU[i] = u[i];
    envV[i] = v[i];
    envW[i] = w[i];
  }
  envCombine[0] = coefficient;
  envCombine[1] = diffuseWeight;
  envCombine[2] = blend;
  envCombine[3] = (float)EMU_PCSTAGE_ENVMAP;
}

void emu_PCSetStageOp(int op) { envCombine[3] = (float)op; }

void emu_PCResetEnvMap() { curShaderStateFlags &= ~SHADERFLAG_PCENVMAPS; }

void emu_PCSetSpecular(const float *directionToLight, const float *color,
                       float lightAmbient, float lightDiffuse, float power) {
  curShaderStateFlags |= SHADERFLAG_PCSPECULAR;

  for (int i = 0; i < 3; i++) {
    specDirection[i] = directionToLight[i];
    specColor[i] = color[i];
  }
  specLight[0] = lightAmbient;
  specLight[1] = lightDiffuse;
  specLight[2] = power;
}

void emu_PCResetSpecular() { curShaderStateFlags &= ~SHADERFLAG_PCSPECULAR; }

void emu_PCApplyShaderConstants(RQShader *shader, unsigned int programFlags) {
  if (programFlags & SHADERFLAG_PCENVMAPS) {
    shader->SetVectorConstant(SCV_PCEnvU, envU, 4);
    shader->SetVectorConstant(SCV_PCEnvV, envV, 4);
    shader->SetVectorConstant(SCV_PCEnvW, envW, 4);
    shader->SetVectorConstant(SCV_PCEnvCombine, envCombine, 4);
  }

  if (programFlags & SHADERFLAG_PCSPECULAR) {
    shader->SetVectorConstant(SCV_PCSpecDirection, specDirection, 3);
    shader->SetVectorConstant(SCV_PCSpecColor, specColor, 3);
    shader->SetVectorConstant(SCV_PCSpecLight, specLight, 3);
  }
}
