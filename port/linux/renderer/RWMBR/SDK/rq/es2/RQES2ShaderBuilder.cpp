#include "../../../../OSWrapper/OS_BASE/OS/OSSystem.h"
#include "../RQShader.h"
#include "RQES2.h"
#include <stdio.h>
#include <string.h>

struct ShaderCreator {
  char shaderSrc[16385]; // PC: twice Android's 8193, for the PC pipelines'
                         // lines (SHADERFLAG_PC*)

  void Reset() { shaderSrc[0] = '\0'; }
  void AppendLine(const char *line) { strcat(shaderSrc, line); }
};

static ShaderCreator pixelSrc;
static ShaderCreator vertexSrc;

#define PXL(...)                                                               \
  {                                                                            \
    char buffer[512];                                                          \
    snprintf(buffer, 512, __VA_ARGS__);                                        \
    pixelSrc.AppendLine(buffer);                                               \
  }
#define VTX(...)                                                               \
  {                                                                            \
    char buffer[512];                                                          \
    snprintf(buffer, 512, __VA_ARGS__);                                        \
    vertexSrc.AppendLine(buffer);                                              \
  }

void BuildPixelSource(unsigned int flags) {
  PXL("precision mediump float;");
  if (flags & SHADERFLAG_TEXTURE) {
    PXL("uniform sampler2D Diffuse;");
    PXL("varying mediump vec2 Out_Tex0;");
  }
  if (flags & (SHADERFLAG_ENVMAP | SHADERFLAG_REFLECTION)) {
    PXL("uniform sampler2D EnvMap;");
    PXL("uniform lowp float EnvMapCoefficient;");
    if (flags & SHADERFLAG_ENVMAP)
      PXL("varying mediump vec2 Out_Tex1;")
    else
      PXL("varying mediump vec3 Out_Refl;")
  }
  // PC: no detail textures (docs/linux-port.md's Android differences, item 8):
  // they're the texture database's, which PC's RenderWare doesn't have
  // (driver/mbr/barstate.cpp), and SHADERFLAG_DETAILTEXTURE is never set PC:
  // PC's custom pipelines' texture stage 1 and specular light
  // (gl2toes2/ImplPCPipes.cpp), in EnvMap's slot
  if (flags & SHADERFLAG_PCENVMAPS) {
    if (!(flags & (SHADERFLAG_ENVMAP | SHADERFLAG_REFLECTION)))
      PXL("uniform sampler2D EnvMap;");
    PXL("varying mediump vec3 Out_PCEnv;");
    PXL("uniform lowp vec4 PCEnvCombine;");
  }
  if (flags & SHADERFLAG_PCSPECULAR)
    PXL("varying lowp vec3 Out_PCSpec;");
  if (flags & SHADERFLAG_FOG) {
    PXL("varying mediump float Out_FogAmt;");
    PXL("uniform lowp vec3 FogColor;");
  }
  // Two tests, as the line table has them: the compare is on the `||` (column
  // 45 here, 46 a level deeper, 39 characters into the condition: longer than
  // `(flags & 0x10) `, a name of 28 characters in `(flags & NAME) `), and
  // BuildVertexSource reuses the first test's `flags & SHADERFLAG_VERTEXCOLOR`
  // (column 13). EarlyCSE merges only the single-compare spellings, so with one
  // `flags & (SHADERFLAG_VERTEXCOLOR | SHADERFLAG_LIGHTING)` the else arm's
  // branch below keeps its successor order and the literal pool its entries'
  // order the other way round.
  if ((flags & SHADERFLAG_VERTEXCOLOR) || (flags & SHADERFLAG_LIGHTING))
    PXL("varying lowp vec4 Out_Color;");
  // PC: no Out_Spec, Android's mobile specular on env-mapped and skinned meshes
  // (docs/linux-port.md's Android differences, item 3): PC's D3D9 matfx and
  // skin pipelines leave D3DRS_SPECULARENABLE off
  if (flags & SHADERFLAG_ALPHAMODULATE)
    PXL("uniform lowp float AlphaModulate;");
  // PC: D3D9's TFACTOR, the material's colour on an unlit mesh
  // (SHADERFLAG_PCMATERIALCOLOR), and the alpha test's reference
  // (D3DRS_ALPHAREF and D3DRS_ALPHAFUNC as a threshold,
  // driver/mbr/barstate.cpp)
  if (flags & SHADERFLAG_PCMATERIALCOLOR)
    PXL("uniform lowp vec4 PCMaterialColor;");
  if (flags & SHADERFLAG_ALPHATEST)
    PXL("uniform mediump float AlphaTestRef;");
  // PC: no water detail shader (item 8): PC's CWaterLevel draws its water
  // through RenderWare's Im3D, with no emu_SetWater (Android's WaterLevel.cpp
  // calls it), so SHADERFLAG_WATER is never set

  PXL("void main()");
  PXL("{");
  PXL("lowp vec4 fcolor;");
  if (flags & SHADERFLAG_TEXTURE) {
    // PC: no mip LOD bias (item 6): D3D9's D3DSAMP_MIPMAPLODBIAS stays 0 on PC,
    // which neither RenderWare nor the game sets. Android's sampled with -0.5
    // (-1.5 with its enhanced detail, none on a slow GPU)
    PXL("lowp vec4 diffuseColor = texture2D(Diffuse, Out_Tex0);")
    PXL("fcolor = diffuseColor;");
    // PC: D3D9's texture times the diffuse colour (D3DTOP_MODULATE), with no
    // detail texture or water detail
    if ((flags & SHADERFLAG_VERTEXCOLOR) || (flags & SHADERFLAG_LIGHTING))
      PXL("fcolor *= Out_Color;")
    if (flags & SHADERFLAG_ENVMAP)
      // PC: added, as PC's D3D9 matfx environment map (D3DTOP_MULTIPLYADD:
      // what's drawn plus the map times the shinyness, effectPipesD3D9.c), not
      // Android's mix (also in the untextured arm below)
      PXL("fcolor.xyz += texture2D(EnvMap, Out_Tex1).xyz * EnvMapCoefficient;");
  } else {
    if ((flags & SHADERFLAG_VERTEXCOLOR) || (flags & SHADERFLAG_LIGHTING))
      PXL("fcolor = Out_Color;")
    else
      PXL("fcolor = 0.0;")
    if (flags & SHADERFLAG_ENVMAP)
      PXL("fcolor.xyz += texture2D(EnvMap, Out_Tex1).xyz * EnvMapCoefficient;");
  }
  // PS2 Visuals (#5791): the PS2's building colour comes halved (it goes to 2,
  // the GS's 255 over its 128)
  if (flags & SHADERFLAG_PS2BUILDING)
    PXL("fcolor.xyz *= 2.0;");
  // PC: D3D9pipe.c's unlit path modulates by D3DTA_TFACTOR after the texture
  // and the diffuse colour (stage 0 without a texture, stage 1 with one)
  if (flags & SHADERFLAG_PCMATERIALCOLOR)
    PXL("fcolor *= PCMaterialColor;");
  if (flags & SHADERFLAG_REFLECTION) {
    PXL("vec2 ReflPos = normalize(Out_Refl.xy) * (Out_Refl.z * 0.5 + 0.5);");
    PXL("ReflPos = (ReflPos * vec2(0.5,0.5)) + vec2(0.5,0.5);");
    PXL("lowp vec4 ReflTexture =  texture2D(EnvMap, ReflPos);");
    PXL("fcolor.xyz = mix(fcolor.xyz,ReflTexture.xyz, EnvMapCoefficient);");
    PXL("fcolor.w += ReflTexture.b * 0.125;");
  }
  // PC: D3D9's texture stage 1 of PC's custom pipelines: the map (its texture
  // coordinates divided by the third when the transform is projected,
  // D3DTTFF_PROJECTED) blended in by PCEnvCombine.z (D3DTOP_BLENDFACTORALPHA)
  // and added times PCEnvCombine.x plus the diffuse colour times PCEnvCombine.y
  // (D3DTOP_MULTIPLYADD with D3DTA_TFACTOR or D3DTA_DIFFUSE), saturated as a
  // stage's result is; then D3D9's specular, added after the stages PC: or, by
  // PCEnvCombine.w (gl2toes2/emuinternal.h's EmuPCStageOp), as PC's matfx
  // pipeline's other stage forms and ps_1_1 pixel shaders combine the map
  // (effectPipesD3D9.c, plugin/matfx/mbr/effectPipesMBR.cpp): a uniform's
  // branches, not shader flags, which are all taken
  // PS2 Visuals (#5791): one of the PS2's car effect passes
  // (SHADERFLAG_PS2SHINE): the texture times the pass's colour, PCEnvCombine.x,
  // and the vertex's, Out_PCEnv.z (the specular map's black where the light
  // reflects away from the camera), in place of whatever the draw had
  if ((flags & SHADERFLAG_PS2SHINE) == SHADERFLAG_PS2SHINE) {
    PXL("lowp vec4 pcEnv = texture2D(EnvMap, Out_PCEnv.xy);");
    PXL("fcolor = vec4(pcEnv.xyz * (PCEnvCombine.x * Out_PCEnv.z), 1.0);");
  } else if (flags & SHADERFLAG_PCENVMAPS) {
    const char *diffuse =
        ((flags & SHADERFLAG_VERTEXCOLOR) || (flags & SHADERFLAG_LIGHTING))
            ? "Out_Color"
            : "vec4(1.0)";
    const char *base =
        (flags & SHADERFLAG_TEXTURE) ? "diffuseColor" : "vec4(1.0)";
    PXL("lowp vec4 pcEnv = texture2D(EnvMap, Out_PCEnv.xy / Out_PCEnv.z);");
    PXL("if (PCEnvCombine.w < 0.5) ");
    PXL("fcolor.xyz = clamp(mix(fcolor.xyz, pcEnv.xyz, PCEnvCombine.z) + "
        "pcEnv.xyz * (PCEnvCombine.x + "
        "PCEnvCombine.y * %s.xyz), 0.0, 1.0);",
        diffuse);
    PXL("else if (PCEnvCombine.w < 1.5) ");
    PXL("fcolor.xyz = clamp(fcolor.xyz + pcEnv.xyz * pcEnv.w * PCEnvCombine.x, "
        "0.0, 1.0);");
    PXL("else if (PCEnvCombine.w < 2.5) ");
    PXL("fcolor = vec4(pcEnv.xyz * PCEnvCombine.x, pcEnv.w);");
    PXL("else if (PCEnvCombine.w < 3.5) ");
    PXL("fcolor.xyz *= pcEnv.xyz;");
    PXL("else if (PCEnvCombine.w < 4.5) ");
    PXL("fcolor.xyz = clamp(fcolor.xyz * pcEnv.xyz * 2.0, 0.0, 1.0);");
    PXL("else if (PCEnvCombine.w < 5.5) ");
    PXL("fcolor.xyz *= pcEnv.w;");
    PXL("else if (PCEnvCombine.w < 6.5) ");
    PXL("fcolor = mix(%s, pcEnv, pcEnv.w) * %s;", base, diffuse);
    PXL("else if (PCEnvCombine.w < 7.5) ");
    PXL("fcolor = pcEnv * %s;", diffuse);
    PXL("else ");
    PXL("fcolor = clamp((%s * (1.0 - %s.w) + pcEnv * pcEnv.w) * %s, 0.0, 1.0);",
        base, base, diffuse);
  }
  if (flags & SHADERFLAG_PCSPECULAR)
    PXL("fcolor.xyz += Out_PCSpec;");
  if (!RQHasCap(RQC_LowMemory) && (flags & SHADERFLAG_FOG))
    // PC: table fog is per pixel (D3DRS_FOGTABLEMODE): the factor is clamped
    // here, on the interpolated depth
    PXL("fcolor.xyz = mix(fcolor.xyz, FogColor, clamp(Out_FogAmt, 0.0, 1.0));");
  // PC: no 2D "gamma" boost (item 1): Android's game brightened the HUD, fonts
  // and messages by half (emu_GammaSet around them in its Main.cpp and
  // hud.cpp); PC's draws them as they are, and SHADERFLAG_GAMMA is never set
  // (its bit is PS2 Visuals' SHADERFLAG_PS2BUILDING, #5791)
  PXL("gl_FragColor = fcolor;");

  if (flags & SHADERFLAG_ALPHATEST) {
    PXL("/*ATBEGIN*/");
    // PC: D3D9's alpha test, at the reference and function RenderWare's states
    // set (AlphaTestRef, ImplShader.cpp), not Android's fixed 0.2, 0.5 or 0.8
    // (docs/linux-port.md's Android differences, item 5)
    PXL("if (gl_FragColor.a < AlphaTestRef) { discard; }");
    PXL("/*ATEND*/");
  }
  if (flags & SHADERFLAG_ALPHAMODULATE)
    PXL("gl_FragColor.a *= AlphaModulate;");
  PXL("}");
}

// PC: the uniform names of directional light i (0 is Android's DirLight..., 1
// and up DirLight2... and on)
static const char *DirLightName(unsigned int i, const char *what) {
  static char name[32];
  if (i == 0)
    snprintf(name, sizeof(name), "DirLight%s", what);
  else
    snprintf(name, sizeof(name), "DirLight%u%s", i + 1, what);
  return name;
}

void BuildVertexSource(unsigned int flags) {
  VTX("#version 100\n");
  VTX("precision highp float;");
  VTX("uniform mat4 ProjMatrix;");
  VTX("uniform mat4 ViewMatrix;");
  VTX("uniform mat4 ObjMatrix;");
  if (flags & SHADERFLAG_LIGHTING) {
    VTX("uniform lowp vec3 AmbientLightColor;");
    VTX("uniform lowp vec4 MaterialEmissive;");
    VTX("uniform lowp vec4 MaterialAmbient;");
    VTX("uniform lowp vec4 MaterialDiffuse;");
    // PC: as many directional lights as are on (SHADERFLAG_DIRLIGHTCOUNT), with
    // no back light (Android's at its mobile effect setting 3:
    // docs/linux-port.md's Android differences, item 4)
    for (unsigned int i = 0; i < SHADERFLAG_DIRLIGHTCOUNT(flags); i++) {
      VTX("uniform lowp vec3 %s;", DirLightName(i, "DiffuseColor"));
      VTX("uniform vec3 %s;", DirLightName(i, "Direction"));
    }
  }
  VTX("attribute vec3 Position;");
  VTX("attribute vec3 Normal;");
  if (flags & SHADERFLAG_TEXTURE) {
    if (flags & SHADERFLAG_TEXCOORDPROJECTED)
      VTX("attribute vec4 TexCoord0;")
    else
      VTX("attribute vec2 TexCoord0;")
  }
  VTX("attribute vec4 GlobalColor;");
  if (flags & SHADERFLAG_SKIN) {
    VTX("attribute vec4 BoneWeight;");
    VTX("attribute vec4 BoneIndices;");
    VTX("uniform highp vec4 Bones[%d];", RQMaxBones * 3);
  }
  if (flags & SHADERFLAG_TEXTURE)
    VTX("varying mediump vec2 Out_Tex0;");
  if (flags & SHADERFLAG_TEXMATRIX)
    VTX("uniform mat3 NormalMatrix;");
  if (flags & (SHADERFLAG_ENVMAP | SHADERFLAG_REFLECTION)) {
    if (flags & SHADERFLAG_ENVMAP)
      VTX("varying mediump vec2 Out_Tex1;")
    else
      VTX("varying mediump vec3 Out_Refl;")
    VTX("uniform lowp float EnvMapCoefficient;");
  }
  if (flags & (SHADERFLAG_ENVMAP | SHADERFLAG_SKIN | SHADERFLAG_CAMERANORMALS |
               SHADERFLAG_FOG | SHADERFLAG_WATER | SHADERFLAG_RENDERSPHERE |
               SHADERFLAG_REFLECTION))
    VTX("uniform vec3 CameraPosition;");
  if (flags & SHADERFLAG_FOG) {
    VTX("varying mediump float Out_FogAmt;");
    VTX("uniform vec3 FogDistances;");
  }
  // PC: no water detail shader (item 8, BuildPixelSource)
  if (flags & SHADERFLAG_COLOR2) {
    VTX("attribute vec4 Color2;");
    VTX("uniform lowp float ColorInterp;");
  }
  // two tests as in BuildPixelSource: the original's line 509 test reuses this
  // one's `flags & SHADERFLAG_VERTEXCOLOR`
  if ((flags & SHADERFLAG_VERTEXCOLOR) || (flags & SHADERFLAG_LIGHTING))
    VTX("varying lowp vec4 Out_Color;");
  // PC: PC's custom pipelines' (gl2toes2/ImplPCPipes.cpp): the env map's
  // texture transform as three rows (u, v and the projection's divisor) and the
  // specular light (its direction to the light, the material's specular times
  // the light's, and the light's ambient, diffuse and the material's power)
  if (flags & SHADERFLAG_PCENVMAPS) {
    VTX("uniform vec4 PCEnvU;");
    VTX("uniform vec4 PCEnvV;");
    VTX("uniform vec4 PCEnvW;");
    VTX("varying mediump vec3 Out_PCEnv;");
    if (flags & SHADERFLAG_PCENVMAP2)
      VTX("attribute vec2 TexCoord1;");
    // PS2 Visuals (#5791): the pass's colour (x) and kind (y: 1 the specular
    // map), the pixel shader's uniform too
    if ((flags & SHADERFLAG_PS2SHINE) == SHADERFLAG_PS2SHINE)
      VTX("uniform lowp vec4 PCEnvCombine;");
  }
  // PS2 Visuals (#5791): the building colour's ambient term and largest value
  // (PCEnvU) and the material's colour (PCEnvV), never with an env map
  if ((flags & SHADERFLAG_PS2BUILDING) && !(flags & SHADERFLAG_PCENVMAPS)) {
    VTX("uniform vec4 PCEnvU;");
    VTX("uniform vec4 PCEnvV;");
  }
  if (flags & SHADERFLAG_PCSPECULAR) {
    VTX("uniform vec3 PCSpecDirection;");
    VTX("uniform vec3 PCSpecColor;");
    VTX("uniform vec3 PCSpecLight;");
    VTX("varying lowp vec3 Out_PCSpec;");
  }

  VTX("void main() {");
  {
    if (flags & SHADERFLAG_SKIN) {
      VTX("\tivec4 BlendIndexArray = ivec4(BoneIndices);");
      VTX("\tmat4 BoneToLocal;");
      VTX("\tBoneToLocal[0] = Bones[BlendIndexArray.x*3] * BoneWeight.x;");
      VTX("\tBoneToLocal[1] = Bones[BlendIndexArray.x*3+1] * BoneWeight.x;");
      VTX("\tBoneToLocal[2] = Bones[BlendIndexArray.x*3+2] * BoneWeight.x;");
      VTX("\tBoneToLocal[3] = vec4(0.0,0.0,0.0,1.0);");
      VTX("\tBoneToLocal[0] += Bones[BlendIndexArray.y*3] * BoneWeight.y;");
      VTX("\tBoneToLocal[1] += Bones[BlendIndexArray.y*3+1] * BoneWeight.y;");
      VTX("\tBoneToLocal[2] += Bones[BlendIndexArray.y*3+2] * BoneWeight.y;");
      VTX("\tBoneToLocal[0] += Bones[BlendIndexArray.z*3] * BoneWeight.z;");
      VTX("\tBoneToLocal[1] += Bones[BlendIndexArray.z*3+1] * BoneWeight.z;");
      VTX("\tBoneToLocal[2] += Bones[BlendIndexArray.z*3+2] * BoneWeight.z;");
      if (flags & SHADERFLAG_SKIN4WEIGHTS) {
        VTX("\tBoneToLocal[0] += Bones[BlendIndexArray.w*3] * BoneWeight.w;");
        VTX("\tBoneToLocal[1] += Bones[BlendIndexArray.w*3+1] * BoneWeight.w;");
        VTX("\tBoneToLocal[2] += Bones[BlendIndexArray.w*3+2] * BoneWeight.w;");
      }
      VTX("\tvec4 WorldPos = ObjMatrix * (vec4(Position,1.0) * BoneToLocal);");
    } else
      VTX("\tvec4 WorldPos = ObjMatrix * vec4(Position,1.0);")

    if (flags & SHADERFLAG_RENDERSPHERE) {
      VTX("    vec3 ReflVector = WorldPos.xyz - CameraPosition.xyz;");
      VTX("\tvec3 ReflPos = normalize(ReflVector);");
      VTX("    ReflPos.xy = normalize(ReflPos.xy) * (ReflPos.z * 0.5 + 0.5);");
      VTX("\tgl_Position = vec4(ReflPos.xy, length(ReflVector) * 0.002, 1.0);");
    } else {
      VTX("\tvec4 ViewPos = ViewMatrix * WorldPos;");
      VTX("\tgl_Position = ProjMatrix * ViewPos;");
    }

    if (flags & SHADERFLAG_LIGHTING) {
      if ((flags & (SHADERFLAG_ALPHATEST | SHADERFLAG_CAMERANORMALS)) ==
              (SHADERFLAG_ALPHATEST | SHADERFLAG_CAMERANORMALS) &&
          (flags & SHADERFLAG_DIRLIGHTS))
        VTX("vec3 WorldNormal = normalize(vec3(WorldPos.xy - "
            "CameraPosition.xy, 0.0001)) * 0.85;")
      else if (flags & SHADERFLAG_SKIN)
        VTX("vec3 WorldNormal = mat3(ObjMatrix) * (Normal * "
            "mat3(BoneToLocal));")
      else
        VTX("vec3 WorldNormal = (ObjMatrix * vec4(Normal,0.0)).xyz;")
    } else if (flags & (SHADERFLAG_PCENVMAP | SHADERFLAG_PCSPECULAR))
      // PC: D3D9's camera-space normal is there unlit too (PC's buildings are
      // prelit and unlit)
      VTX("vec3 WorldNormal = (ObjMatrix * vec4(Normal,0.0)).xyz;")
    else if (flags & (SHADERFLAG_ENVMAP | SHADERFLAG_REFLECTION))
      VTX("vec3 WorldNormal = vec3(0.0, 0.0, 0.0);")

    // PC: the env map's texture coordinates (gl2toes2/ImplPCPipes.cpp): D3D9's
    // camera-space normal is the view space's with z the other way
    // (D3DTSS_TCI_CAMERASPACENORMAL, as _rwD3D9CameraBeginUpdate's view
    // matrix), or the second texture coordinates as (u, v, 1), through the
    // transform's rows
    // PS2 Visuals (#5791): the PS2's VU1 program's texture coordinates
    // (VehicleShinePS2Pass): an environment map's from the object-space normal
    // through PCEnvU and PCEnvV plus the second texture coordinates through
    // PCEnvW; the specular map's from the normal taken into the camera's space
    // by the three rows' xyz and the light's direction there (their w),
    // reflected, with Out_PCEnv.z 0 where the reflection goes away from the
    // camera
    if ((flags & SHADERFLAG_PS2SHINE) == SHADERFLAG_PS2SHINE) {
      VTX("if (PCEnvCombine.y < 0.5) {");
      VTX("vec4 ps2In = vec4(Normal, 1.0);");
      VTX("Out_PCEnv = vec3(dot(ps2In, PCEnvU) + dot(TexCoord1, PCEnvW.xy), "
          "dot(ps2In, PCEnvV) + dot(TexCoord1, PCEnvW.zw), 1.0);");
      VTX("} else {");
      VTX("vec3 ps2N = vec3(dot(Normal, PCEnvU.xyz), dot(Normal, PCEnvV.xyz), "
          "dot(Normal, PCEnvW.xyz));");
      VTX("vec3 ps2L = vec3(PCEnvU.w, PCEnvV.w, PCEnvW.w);");
      VTX("vec3 ps2R = ps2L - 2.0 * dot(ps2N, ps2L) * ps2N;");
      VTX("Out_PCEnv = vec3(ps2R.xy * 0.5 + 0.5, ps2R.z < 0.0 ? 1.0 : 0.0);");
      VTX("}");
    } else if (flags & SHADERFLAG_PCENVMAPS) {
      if (flags & SHADERFLAG_PCENVMAP2)
        VTX("vec4 pcEnvIn = vec4(TexCoord1, 1.0, 1.0);")
      else
        VTX("vec4 pcEnvIn = vec4((ViewMatrix * vec4(WorldNormal, 0.0)).xyz * "
            "vec3(1.0, 1.0, -1.0), 1.0);")
      VTX("Out_PCEnv = vec3(dot(pcEnvIn, PCEnvU), dot(pcEnvIn, PCEnvV), "
          "dot(pcEnvIn, PCEnvW));");
    }

    // PC: D3D9's specular from one directional light with a viewer at infinity
    // (D3DRS_LOCALVIEWER FALSE): the half vector of the direction to the light
    // and to the viewer in view space, where nothing faces away from it
    if (flags & SHADERFLAG_PCSPECULAR) {
      VTX("vec3 pcN = normalize((ViewMatrix * vec4(WorldNormal, 0.0)).xyz);");
      VTX("vec3 pcL = normalize((ViewMatrix * vec4(PCSpecDirection, "
          "0.0)).xyz);");
      VTX("vec3 pcH = normalize(pcL + vec3(0.0, 0.0, 1.0));");
      VTX("Out_PCSpec = dot(pcN, pcL) > 0.0 ? PCSpecColor * pow(max(dot(pcN, "
          "pcH), 0.0), PCSpecLight.z) : "
          "vec3(0.0);");
    }

    if (!RQHasCap(RQC_LowMemory) && (flags & SHADERFLAG_FOG))
      // PC: D3D9's linear table fog over the depth (D3DRS_FOGTABLEMODE with
      // W-based fog, the eye-space z that gl_Position.w is), from the camera's
      // fog plane to its far plane, to full fog (Android's was the distance
      // from the camera, clamped to 0.90: docs/linux-port.md's Android
      // differences, item 7). Table fog is computed per pixel, so the vertex
      // passes the unclamped ratio, linear in eye z and so exact when
      // interpolated, and the pixel clamps it: clamped here, a triangle
      // reaching nearer than the fog plane (the ground under clear weather's
      // fog plane of hundreds of units) was fogged across its whole width
      VTX("Out_FogAmt = (gl_Position.w - FogDistances.x) * FogDistances.z;");

    if (flags & SHADERFLAG_TEXTURE) {
      char texSrcBuffer[256];
      if (flags & SHADERFLAG_TEXCOORDPROJECTED)
        snprintf(texSrcBuffer, 256, "TexCoord0.xy / TexCoord0.w");
      else if (flags & SHADERFLAG_TEXCOORDFIXED)
        snprintf(texSrcBuffer, 256, "TexCoord0 / 512.0");
      else
        snprintf(texSrcBuffer, 256, "TexCoord0");
      if (flags & SHADERFLAG_TEXMATRIX)
        VTX("Out_Tex0 = (NormalMatrix * vec3(%s, 1.0)).xy;", texSrcBuffer)
      else
        VTX("Out_Tex0 = %s;", texSrcBuffer)
    }

    if (flags & (SHADERFLAG_ENVMAP | SHADERFLAG_REFLECTION)) {
      VTX("vec3 reflVector = normalize(WorldPos.xyz - CameraPosition.xyz);");
      VTX("reflVector = reflVector - 2.0 * dot(reflVector, WorldNormal) * "
          "WorldNormal;");
      if (flags & SHADERFLAG_REFLECTION)
        VTX("Out_Refl = reflVector;")
      else
        // PC: matfx's environment map (the only SHADERFLAG_ENVMAP user in the
        // port) as PC's D3D9 one (effectPipesD3D9.c's
        // ApplyEnvMapTextureMatrix): the camera-space normal through its
        // texture matrix, x * 0.5 + 0.5, y * -0.5 + 0.5 (was Android's
        // vec2(length(reflVector.xy), reflVector.z * 0.5 + 0.25))
        VTX("Out_Tex1 = (ViewMatrix * vec4(WorldNormal, 0.0)).xy * vec2(0.5, "
            "-0.5) + vec2(0.5, 0.5);")
    }

    char colorSource[512];
    if (flags & SHADERFLAG_COLOR2) {
      VTX("lowp vec4 InterpColor = mix(GlobalColor, Color2, ColorInterp);");
      strcpy(colorSource, "InterpColor");
    } else
      strcpy(colorSource, "GlobalColor");

    // PC: D3D9's fixed-function lighting (the D3DMATERIAL9 that
    // RwD3D9SetSurfaceProperties sets, D3D9lights.c's lights): the emissive and
    // ambient terms, each the material's or the vertex colour
    // (D3DRS_COLORVERTEX with D3DMCS_COLOR1: COLORMATERIAL, as ambient with
    // COLORMATERIALAMBIENT), the ambient times D3DRS_AMBIENT
    // (AmbientLightColor), each light's diffuse times the material's,
    // saturated, and the material's diffuse alpha (D3DRS_DIFFUSEMATERIALSOURCE
    // is D3DMCS_MATERIAL). Android's added the vertex colour ×1.5, multiplied
    // the ambient by the material's diffuse and kept the vertex alpha
    // (docs/linux-port.md's Android differences, item 2)
    if (flags & SHADERFLAG_LIGHTING) {
      const bool colorAmbient = (flags & SHADERFLAG_COLORMATERIAL) &&
                                (flags & SHADERFLAG_COLORMATERIALAMBIENT);
      const bool colorEmissive = (flags & SHADERFLAG_COLORMATERIAL) &&
                                 !(flags & SHADERFLAG_COLORMATERIALAMBIENT);
      VTX("vec3 matAmbient = %s%s;",
          colorAmbient ? colorSource : "MaterialAmbient", ".xyz");
      VTX("vec3 Out_LightingColor = %s%s + AmbientLightColor * matAmbient;",
          colorEmissive ? colorSource : "MaterialEmissive", ".xyz");
      if (SHADERFLAG_DIRLIGHTCOUNT(flags)) {
        VTX("vec3 lightDiffuse = vec3(0.0);");
        for (unsigned int i = 0; i < SHADERFLAG_DIRLIGHTCOUNT(flags); i++) {
          char direction[32];
          strcpy(direction, DirLightName(i, "Direction"));
          VTX("lightDiffuse += max(dot(%s, WorldNormal), 0.0) * %s;", direction,
              DirLightName(i, "DiffuseColor"));
        }
        VTX("Out_LightingColor += lightDiffuse * MaterialDiffuse.xyz;");
      }
      // PC: the specular light's own ambient and diffuse (PC's car pipeline
      // enables it as light 1, a D3DLIGHT9 with all three colours)
      if (flags & SHADERFLAG_PCSPECULAR)
        VTX("Out_LightingColor += PCSpecLight.x * matAmbient + "
            "max(dot(PCSpecDirection, WorldNormal), 0.0) * "
            "PCSpecLight.y * MaterialDiffuse.xyz;");
      VTX("Out_Color = vec4(clamp(Out_LightingColor, 0.0, 1.0), "
          "MaterialDiffuse.w);");
    } else if ((flags & SHADERFLAG_PS2BUILDING) &&
               (flags & SHADERFLAG_VERTEXCOLOR)) {
      // PS2 Visuals (#5791): the PS2's building colour
      // (src/Game/Pipes/BuildingLightingPS2.h): the prelit colour kept under
      // 230/255, times the material's, plus the ambient term, at most
      // PCEnvU.w, halved for the varying (the pixel doubles it)
      VTX("vec3 ps2Colour = min(%s.xyz, vec3(%.6f)) * PCEnvV.xyz + PCEnvU.xyz;",
          colorSource, 230.0 / 255.0);
      VTX("Out_Color = vec4(min(ps2Colour, vec3(PCEnvU.w)) * 0.5, %s.w * "
          "PCEnvV.w);",
          colorSource);
    } else if (flags & SHADERFLAG_VERTEXCOLOR)
      VTX("Out_Color = %s;", colorSource)
  }
  VTX("}");
}

const char *contrastVShader = "precision highp float;"
                              "attribute vec3 Position;"
                              "attribute vec2 TexCoord0;"
                              "varying mediump vec2 Out_Tex0;"
                              "varying mediump float Out_Z;"
                              "void main() {"
                              "\tgl_Position = vec4(Position.xy, 0.0, 1.0);"
                              "\tOut_Z = Position.z;"
                              "\tOut_Tex0 = TexCoord0;"
                              "}";

const char *contrastPShader =
    "precision mediump float;"
    "uniform sampler2D Diffuse;"
    "varying mediump vec2 Out_Tex0;"
    "uniform mediump vec3 ContrastMult;"
    "uniform mediump vec3 ContrastAdd;"
    "void main(){"
    "\tgl_FragColor = texture2D(Diffuse, Out_Tex0);"
    "\tgl_FragColor.xyz = gl_FragColor.xyz * ContrastMult + ContrastAdd;"
    "}";

const char *gradingPShader = "precision mediump float;"
                             "uniform sampler2D Diffuse;"
                             "varying mediump vec2 Out_Tex0;"
                             "uniform mediump vec4 RedGrade;"
                             "uniform mediump vec4 GreenGrade;"
                             "uniform mediump vec4 BlueGrade;"
                             "void main(){"
                             "\tvec4 color = texture2D(Diffuse, Out_Tex0);"
                             "\tgl_FragColor.x = dot(color, RedGrade);"
                             "\tgl_FragColor.y = dot(color, GreenGrade);"
                             "\tgl_FragColor.z = dot(color, BlueGrade);"
                             "}";

const char *blurPShader =
    "precision mediump float;"
    "uniform sampler2D Diffuse;"
    "varying mediump vec2 Out_Tex0;"
    "varying mediump float Out_Z;"
    "uniform mediump vec4 RedGrade;"
    "uniform mediump vec4 GreenGrade;"
    "uniform mediump vec4 BlueGrade;"
    "void main(){"
    "\tvec4 color = texture2D(Diffuse, Out_Tex0) * 0.25;"
    "   mediump vec2 dist = vec2(0.001, 0.001) * Out_Z;"
    "\tcolor += texture2D(Diffuse, Out_Tex0 + dist) * 0.175;"
    "\tcolor += texture2D(Diffuse, Out_Tex0 - dist) * 0.175;"
    "\tcolor += texture2D(Diffuse, Out_Tex0 + vec2(dist.x, -dist.y)) * 0.2;"
    "\tcolor += texture2D(Diffuse, Out_Tex0 + vec2(-dist.x, dist.y)) * 0.2;"
    "\tgl_FragColor.x = dot(color, RedGrade);"
    "\tgl_FragColor.y = dot(color, GreenGrade);"
    "\tgl_FragColor.z = dot(color, BlueGrade);"
    "}";

const char *shadowResolvePShader =
    "precision mediump float;"
    "uniform sampler2D Diffuse;"
    "varying mediump vec2 Out_Tex0;"
    "uniform mediump vec4 RedGrade;"
    "void main(){"
    "\tvec4 color = texture2D(Diffuse, Out_Tex0);"
    "\tgl_FragColor = vec4(0, 0, 0, (1.0 - color.x) * RedGrade.a);"
    "}";

bool RQShader::BuildSource(unsigned int flags, const char **pixelSource,
                           const char **vertexSource) {
  pixelSrc.Reset();
  vertexSrc.Reset();
  BuildPixelSource(flags);
  BuildVertexSource(flags);
  *pixelSource = pixelSrc.shaderSrc;
  *vertexSource = vertexSrc.shaderSrc;
  return true;
}
