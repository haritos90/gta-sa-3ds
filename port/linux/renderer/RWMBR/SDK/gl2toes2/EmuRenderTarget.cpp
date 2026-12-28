#include "../../../OSWrapper/OS_BASE/OS/OSSystem.h"
#include "../rq/RQRenderTarget.h"
#include "../rq/RQTexture.h"
#include "../rq/RQVector.h"
#include "../rq/RenderQueue.h"
#include "emuinternal.h"
#include "glinterface.h"
#include "stubbedgl.h"

#define GL_DEPTH_BUFFER_BIT 0x00000100
#define GL_STENCIL_BUFFER_BIT 0x00000400
#define GL_COLOR_BUFFER_BIT 0x00004000

using GLclampd = double;

// defined in rq/es2/RQES2ShaderBuilder.cpp
extern const char *contrastVShader;
extern const char *contrastPShader;
extern const char *gradingPShader;
extern const char *blurPShader;
extern const char *shadowResolvePShader;

// defined in driver/mbr/barstate.cpp
void ResetBlend();

bool NoRenderTarget;
bool UseWP8ForcedPortrait = true;
RQRenderTarget *backTarget;
RQRenderTarget *hackTarget;
RQRenderTarget *shadowTarget;
static GLvoid *contrastShader;
RQVector contrastMult(1.0f, 1.0f, 1.0f, 1.0f);
// Explicitly zero: the default constructor is the identity, and contrastAdd is
// in .bss
RQVector contrastAdd(0.0f, 0.0f, 0.0f, 0.0f);
static GLvoid *gradingShader;
static GLvoid *blurShader;
static RQVector redGrade(1.0f, 0.0f, 0.0f, 0.0f);
static RQVector greenGrade(0.0f, 1.0f, 0.0f, 0.0f);
static RQVector blueGrade(0.0f, 0.0f, 1.0f, 0.0f);
bool usingGrading;
float gradeBlur;
static GLvoid *shadowResolveShader;
int renderWidth;
int renderHeight;
bool flushedSinceSwap;

void emu_glViewport(GLint x, GLint y, GLsizei width, GLsizei height) {
  if (emu_IsAltRenderTarget()) {
    if (flushedSinceSwap)
      return;
    x = x * renderWidth / OS_ScreenGetWidth();
    y = y * renderHeight / OS_ScreenGetHeight();
    width = width * renderWidth / OS_ScreenGetWidth();
    height = height * renderHeight / OS_ScreenGetHeight();
  }
  RQRenderTarget::Viewport(x, y, width, height);
}

static float curClearColor[4] = {0.0f, 0.0f, 0.0f, 1.0f};
static float curClearDepth = 1.0f;
static int curClearStencil = 0;

void emu_glClear(GLbitfield mask) {
  unsigned int rqFlags = 0;
  if (mask & GL_COLOR_BUFFER_BIT)
    rqFlags |= CC_Color;
  if (mask & GL_DEPTH_BUFFER_BIT)
    rqFlags |= CC_Depth;
  if (mask & GL_STENCIL_BUFFER_BIT)
    rqFlags |= CC_Stencil;
  if (rqFlags)
    RQRenderTarget::Clear(rqFlags, curClearColor, curClearDepth,
                          curClearStencil);
}

void emu_glClearColor(GLclampf red, GLclampf green, GLclampf blue,
                      GLclampf alpha) {
  curClearColor[0] = red;
  curClearColor[1] = green;
  curClearColor[2] = blue;
  curClearColor[3] = alpha;
}

void emu_glClearDepth(GLclampd depth) { curClearDepth = depth; }

void emu_glClearStencil(GLint s) { curClearStencil = s; }

void emu_glScissor(GLint x, GLint y, GLsizei width, GLsizei height) {}

int emu_IsAltRenderTarget() { return !NoRenderTarget && backTarget != nullptr; }

GLboolean emu_IsAltDrawing() {
  return emu_IsAltRenderTarget() && !flushedSinceSwap;
}

void emu_SetAltRenderTarget(GLsizei width, GLsizei height) {
  if (renderWidth == width && renderHeight == height)
    return;

  if (backTarget) {
    RQRenderTarget::Delete(backTarget);
    if (width == 0 || height == 0) {
      if (shadowTarget) {
        RQRenderTarget::Delete(shadowTarget);
        shadowTarget = nullptr;
      }
      backTarget = nullptr;
      renderWidth = 0;
      renderHeight = 0;
      return;
    }
    if (shadowTarget) {
      RQRenderTarget::Delete(shadowTarget);
      shadowTarget = nullptr;
    }
  } else {
    if (!contrastShader) {
      contrastShader = emu_CustomShaderCreate(contrastPShader, contrastVShader);
      gradingShader = emu_CustomShaderCreate(gradingPShader, contrastVShader);
      blurShader = emu_CustomShaderCreate(blurPShader, contrastVShader);
      shadowResolveShader =
          emu_CustomShaderCreate(shadowResolvePShader, contrastVShader);
    }
    if (RQHasCap(RQC_IsAdreno320))
      hackTarget = RQRenderTarget::Create(32, 32, TCT_RGBA_8888, TDT_None);
  }

  if (NoRenderTarget)
    return;

  renderWidth = width;
  renderHeight = height;
  backTarget = RQRenderTarget::Create(width, height, TCT_RGB_565, TDT_HighAcc);
  RQRenderTarget::Select(backTarget, true);
  float black[4] = {0.0f, 0.0f, 0.0f, 0.0f};
  RQRenderTarget::Clear(CC_Color, black, 0.0f, 0);
}

void emu_ClearAltRenderTarget(float r, float g, float b) {
  RQRenderTarget::Select(backTarget, true);
  float color[4] = {r, g, b, 1.0f};
  RQRenderTarget::Clear(CC_Color, color, 0.0f, 0);
}

// A full-screen quad. z carries the blur amount, which contrastVShader passes
// to the pixel shader as Out_Z (the blur shader's sample distance);
// UseWP8Orientation isn't used on Android
void SetTargetCoords(bool UseWP8Orientation) {
  emu_glVertex3f(-1.0f, 1.0f, gradeBlur);
  emu_glTexCoord2f(0.0f, 1.0f);
  emu_glVertex3f(1.0f, 1.0f, gradeBlur);
  emu_glTexCoord2f(1.0f, 1.0f);
  emu_glVertex3f(-1.0f, -1.0f, gradeBlur);
  emu_glTexCoord2f(0.0f, 0.0f);
  emu_glVertex3f(1.0f, -1.0f, gradeBlur);
  emu_glTexCoord2f(1.0f, 0.0f);
}

void emu_SetAltTargetTexture() { backTarget->GetTexture()->Select(0); }

void emu_SetShadowTargetTexture() { shadowTarget->GetTexture()->Select(0); }

void emu_BindAltRenderTarget();

void emu_ResolveShadowTarget(float alpha) {
  emu_BindAltRenderTarget();
  if (NoRenderTarget)
    return;

  bool wasDepthEnabled = (curEmulatorStateFlags & EMUFLAG_DEPTHTEST) != 0;
  GLboolean wasBlendEnabled = emu_InternalGetBlend();

  float alphaColor[4] = {alpha, alpha, alpha, alpha};

  emu_CustomShaderSet(shadowResolveShader);
  // the shadow resolve shader takes its alpha in the RedGrade uniform
  emu_CustomShaderUniform(shadowResolveShader, SCV_RedGrade, 4, alphaColor);

  renderQueue->QueueCommand(rqEnableDepthRead);
  {
    const int send = 0;
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->ApplyQueued();
  emu_InternalEnableBlend();
  renderQueue->QueueCommand(rqBlendFunc);
  {
    const int send = RBF_SrcAlpha;
    renderQueue->QueueData(&send, sizeof(send));
  }
  {
    const int send = RBF_InvSrcAlpha;
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->ApplyQueued();
  renderQueue->QueueCommand(rqSetCull);
  {
    const unsigned int send = RCM_None;
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->ApplyQueued();

  RQTexture *selected = RQTexture::GetSelected(0);
  shadowTarget->GetTexture()->Select(0);

  emu_glBegin(GL_TRIANGLE_STRIP);
  SetTargetCoords(false);
  emu_glEnd();

  emu_CustomShaderSet(nullptr);

  if (wasDepthEnabled) {
    renderQueue->QueueCommand(rqEnableDepthRead);
    {
      const int send = 1;
      renderQueue->QueueData(&send, sizeof(send));
    }
    renderQueue->ApplyQueued();
  }

  ResetBlend();
  if (wasBlendEnabled)
    emu_InternalEnableBlend();
  else
    emu_InternalDisableBlend();

  if (selected)
    selected->Select(0);
}

void emu_FlushAltRenderTarget() {
  if (flushedSinceSwap || !backTarget)
    return;

  RQRenderTarget::Select(nullptr, true);

  bool wasDepthEnabled = (curEmulatorStateFlags & EMUFLAG_DEPTHTEST) != 0;
  GLboolean wasBlendEnabled = emu_InternalGetBlend();

  if (usingGrading) {
    void *curShader = gradeBlur != 0.0f ? blurShader : gradingShader;
    emu_CustomShaderSet(curShader);
    emu_CustomShaderUniform(curShader, SCV_RedGrade, 4, redGrade.arr);
    emu_CustomShaderUniform(curShader, SCV_GreenGrade, 4, greenGrade.arr);
    emu_CustomShaderUniform(curShader, SCV_BlueGrade, 4, blueGrade.arr);
  } else {
    emu_CustomShaderSet(contrastShader);
    emu_CustomShaderUniform(contrastShader, SCV_ContrastMult, 3,
                            contrastMult.arr);
    emu_CustomShaderUniform(contrastShader, SCV_ContrastAdd, 3,
                            contrastAdd.arr);
  }

  renderQueue->QueueCommand(rqEnableDepthRead);
  {
    const int send = 0;
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->ApplyQueued();
  emu_InternalDisableBlend();
  renderQueue->QueueCommand(rqSetCull);
  {
    const unsigned int send = RCM_None;
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->ApplyQueued();

  RQTexture *selected = RQTexture::GetSelected(0);
  backTarget->GetTexture()->Select(0);

  emu_glBegin(GL_TRIANGLE_STRIP);
  SetTargetCoords(false);
  emu_glEnd();

  emu_CustomShaderSet(nullptr);

  if (wasDepthEnabled) {
    renderQueue->QueueCommand(rqEnableDepthRead);
    {
      const int send = 1;
      renderQueue->QueueData(&send, sizeof(send));
    }
    renderQueue->ApplyQueued();
  }

  if (wasBlendEnabled)
    emu_InternalEnableBlend();
  else
    emu_InternalDisableBlend();

  if (selected)
    selected->Select(0);

  flushedSinceSwap = true;
}

void emu_SetAltRTContrast(GLfloat multR, GLfloat multG, GLfloat multB,
                          GLfloat addR, GLfloat addG, GLfloat addB) {
  usingGrading = false;
  contrastMult.Set(multR, multG, multB, 1.0f);
  contrastAdd.Set(addR, addG, addB, 0.0f);
}

void emu_SetAltRTGrading(const RQVector &rGrade, const RQVector &gGrade,
                         const RQVector &bGrade) {
  usingGrading = true;
  redGrade = rGrade;
  greenGrade = gGrade;
  blueGrade = bGrade;
}

void emu_SetAltBlurAmt(float amt) { gradeBlur = amt; }

void emu_DropAltRenderTarget() {
  flushedSinceSwap = true;
  RQRenderTarget::Select(nullptr, true);
  float color[4] = {0.0f, 0.0f, 0.0f, 0.0f};
  RQRenderTarget::Clear(CC_Depth, color, 1.0f, 0);
}

void emu_SwapAltRenderTarget() {
  if (!flushedSinceSwap)
    emu_FlushAltRenderTarget();
  flushedSinceSwap = false;
}

void emu_BindAltRenderTarget() {
  if (RQHasCap(RQC_IsAdreno320)) {
    RQRenderTarget::Select(hackTarget, false);
    float cc[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    RQRenderTarget::Clear(CC_Color, cc, 1.0f, 0);
  }
  RQRenderTarget::Select(backTarget, false);
}

void emu_BindShadowRenderTarget() {
  // without the back target, a small dummy one; else one the back target's
  // size, sharing its depth buffer
  if (NoRenderTarget && !shadowTarget)
    shadowTarget = RQRenderTarget::Create(16, 16, TCT_RGB_565, TDT_None);
  if (!shadowTarget)
    shadowTarget = RQRenderTarget::Create(renderWidth, renderHeight,
                                          TCT_RGB_565, backTarget);
  RQRenderTarget::Select(shadowTarget, false);
  float color[4] = {1.0f, 1.0f, 1.0f, 1.0f};
  RQRenderTarget::Clear(CC_Color, color, 0.0f, 0);
}

void emu_ShutdownAltRenderTarget() {
  RQRenderTarget::Select(nullptr, false);
  if (hackTarget) {
    RQRenderTarget::Delete(hackTarget);
    hackTarget = nullptr;
  }
  if (backTarget) {
    RQRenderTarget::Delete(backTarget);
    backTarget = nullptr;
  }
  if (shadowTarget) {
    RQRenderTarget::Delete(shadowTarget);
    shadowTarget = nullptr;
  }
  if (contrastShader) {
    emu_CustomShaderDelete(contrastShader);
    contrastShader = nullptr;
  }
  if (gradingShader) {
    emu_CustomShaderDelete(gradingShader);
    gradingShader = nullptr;
  }
  // original bug: blurShader isn't deleted (emu_SetAltRenderTarget creates a
  // new one, as contrastShader is NULL)
  if (shadowResolveShader) {
    emu_CustomShaderDelete(shadowResolveShader);
    shadowResolveShader = nullptr;
  }
}
