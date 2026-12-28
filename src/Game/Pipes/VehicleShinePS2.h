#pragma once

#include <rpworld.h>
#include <rwcore.h>

// PS2 Visuals (#5791, GetPS2Visuals): the PlayStation 2's (PAL v1.03's) car
// shine, for PC's car pipeline (CCustomCarEnvMapPipeline::CustomPipeRenderCB:
// D3D9's in src/Game/Pipes/MBR, the ports' in port/linux/renderer/pipes). On
// the PS2, each car mesh is drawn, then drawn again for each of its effects:
// the environment map (one of two kinds) and the specular map, each an
// additive pass of its own (gtasa-ps2-matching's VehicleEnvMapPipelinePS2.dsm,
// the VU1 program, and CVehiclePipelinePS2::EnvMapBridgeCallBack, its set-up).
// The reflections are fixed to the world, not to the camera, and they're added
// at full strength whatever the paint's or the glass's alpha. PC draws its
// environment maps in the mesh's own pass, from the camera-space normal, and
// lights its specular with a D3D9 light. This works out each pass's numbers;
// the renderers draw them.

// one effect pass, drawn after the mesh as the PS2 does: its vertices' texture
// coordinates from their object-space normal n (and their second texture
// coordinates, t), the texture times colour added to the frame (the GS's
// ALPHA FIX 127/128: (Cs - 0) * 127 / 128 + Cd), fogged to black (the pass's
// FOGCOL 0), depth tested but not written
struct VehicleShinePS2Pass {
  RwTexture *texture;
  // FALSE, an environment map:
  //   s = dot((n, 1), u) + dot(t, (w[0], w[1]))
  //   t = dot((n, 1), v) + dot(t, (w[2], w[3]))
  // TRUE, the specular map: N = (dot(n, u.xyz), dot(n, v.xyz), dot(n, w.xyz)),
  // the normal in the camera's space (RenderWare's: x to the screen's left, y
  // up, z ahead),
  // L = (u[3], v[3], w[3]) the light's direction there, R = L - 2 (N.L) N its
  // reflection, then s = 0.5 + 0.5 R.x, t = 0.5 + 0.5 R.y, and a vertex whose
  // reflection doesn't come back towards the camera (R.z >= 0) black
  RwBool specular;
  // the second environment map's: w reads the second texture coordinates
  RwBool texCoords1;
  RwReal u[4];
  RwReal v[4];
  RwReal w[4];
  // the texel's multiplier: the VU's colour (0-255, the GS's 128 is 1.0) / 128
  // times ALPHA's 127/128, so up to almost 2
  RwReal colour;
};

class CVehicleShinePS2 {
public:
  // the passes the material's mesh gets after its own draw (none, or an
  // environment map and/or the specular map, in the PS2's order), filled into
  // passes[0..1]; textured2: the geometry has its second texture coordinates
  // (the second environment map's). Zero when PS2 Visuals is off
  static RwInt32 GetPasses(RpAtomic *pAtomic, RpMaterial *pMaterial,
                           RwBool textured2, VehicleShinePS2Pass *passes);
  // PS2 Visuals' car pipeline: the passes above, and no environment map or
  // specular light in the mesh's own draw
  static RwBool IsOn();
};
