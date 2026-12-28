#pragma once

#include "../Core/dma.h"

class COneSheet;
class CVehicle;

class CRubbish {
public:
  static void Init();
  static void Shutdown();
  static void Update();
  static void Render();
  static int16 ListSize(COneSheet *);
  static void StirUp(CVehicle *);
  static void SetVisibility(bool bRubbishVisible);
  static void DoOneVortex();
};
