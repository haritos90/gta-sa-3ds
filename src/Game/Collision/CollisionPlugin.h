#pragma once

class CClumpModelInfo;

class CCollisionPlugin {
public:
  static bool PluginAttach();
  static void SetModelInfo(CClumpModelInfo *pModelInfo);
};
