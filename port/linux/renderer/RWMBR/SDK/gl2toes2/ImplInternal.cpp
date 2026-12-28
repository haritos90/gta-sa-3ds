#include "emuinternal.h"

void emu_ShutdownShaders();         // ImplShader.cpp
void emu_ShutdownAltRenderTarget(); // EmuRenderTarget.cpp
void emu_ShutdownImm();             // EmuImmRendering.cpp

bool emu_InternalBlendEnabled = false;

void emu_Shutdown() {
  emu_ShutdownShaders();
  emu_ShutdownAltRenderTarget();
  emu_ShutdownImm();
}
