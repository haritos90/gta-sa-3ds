// Partial: from the DWARF; declarations are added as decompiled units need
// them.
#pragma once

#include "../rq/RQVector.h"

enum EmuLightType {
  ELT_DIRECTIONAL,
  ELT_POINT,
  ELT_SPOT,
  ELT_MAX,
};

class EmuLight {
public:
  bool active;
  bool dirty;
  RQVector ambientIntensity;
  RQVector diffuseIntensity;
  RQVector specularIntensity;
  RQVector position;
  RQVector spotDirection;
  float spotExponent;
  float spotCutoff;
  RQVector attenuation;
  EmuLight()
      : active(false), dirty(false), ambientIntensity(0.0f, 0.0f, 0.0f, 1.0f),
        diffuseIntensity(1.0f, 1.0f, 1.0f, 1.0f),
        specularIntensity(0.0f, 0.0f, 0.0f, 1.0f),
        position(0.0f, 0.0f, 1.0f, 0.0f),
        spotDirection(0.0f, 0.0f, -1.0f, 0.0f), spotExponent(0.0f),
        spotCutoff(180.0f), attenuation(1.0f, 0.0f, 0.0f, 1.0f) {}
  bool IsActive() const { return active; }
  void SetActive(bool withValue) {
    if (active != withValue)
      dirty = true;
    active = withValue;
  }
  EmuLightType GetType() const {
    if (position.w == 0.0f)
      return ELT_DIRECTIONAL;
    if (spotCutoff < 180.0f)
      return ELT_SPOT;
    return ELT_POINT;
  }
  bool IsDirty() { return dirty; }
  void SetDirty(bool value) { dirty = value; }
};

// defined in EmuLighting.cpp
EmuLight *GetLight(unsigned int index);
