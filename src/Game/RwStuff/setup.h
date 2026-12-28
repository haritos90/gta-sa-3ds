// Partial: declarations are added as decompiled units need them.
#pragma once

struct RpWorld;
struct RwCamera;

struct GlobalSceneTag {
  RpWorld *world;
  RwCamera *camera;
};

typedef struct GlobalSceneTag GlobalScene;

// defined in skeleton/skeleton.cpp
extern GlobalScene Scene;
