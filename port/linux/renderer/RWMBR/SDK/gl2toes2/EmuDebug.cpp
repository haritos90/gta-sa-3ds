#include "emushader.h"
#include "stubbedgl.h"

GLboolean debug_DrawCalls = true;
GLboolean debug_Lighting = true;
GLboolean debug_Texturing = true;
GLboolean debug_AlphaTest = true;
GLboolean debug_BlendDrawing = true;

void emu_DebugDrawCallsEnabled(GLboolean enable) { debug_DrawCalls = enable; }

void emu_DebugLightingEnabled(GLboolean enable) {
  debug_Lighting = enable;
  EmuShader::RecompileShaders();
}

void emu_DebugTexturingEnabled(GLboolean enable) {
  debug_Texturing = enable;
  EmuShader::RecompileShaders();
}

void emu_DebugAlphaTestEnabled(GLboolean enable) {
  debug_AlphaTest = enable;
  EmuShader::RecompileShaders();
}

// Also turns draw calls back on, as if emu_DebugDrawCallsEnabled(true)
void emu_DebugDrawWhenBlendEnabled(GLboolean enable) {
  debug_BlendDrawing = enable;
  debug_DrawCalls = true;
}
