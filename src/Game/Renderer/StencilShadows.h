// PC only: StencilShadows.cpp's functions that other units call. libGTASA has
// no stencil shadows; these are their home, with StencilShadows.cpp's
// signatures.
#pragma once

class CVector;

bool AreStencilShadowsEnabled();
bool InitStencilShadows();
bool SetStencilShadowLightDirection(const CVector &vecDirection);
void ShutdownStencilShadows();
bool RenderStencilShadows();
bool CStencilShadows__Process(const CVector &vecCentre);
