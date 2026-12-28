// Partial: declarations are added as decompiled units need them.
#pragma once

// Bits of the shader flags (gl2toes2's curShaderStateFlags,
// EmuShader::programFlags): the features a shader is built with, read off what
// RQShader::BuildSource (RQES2ShaderBuilder.cpp) writes for each and the
// emulator calls that set them. Macros: the DWARF names none, and no compile
// unit that uses them carries an enum for them. Names ours, not the original's
// (unconfirmed)
#define SHADERFLAG_ALPHATEST 0x1 // GL_ALPHA_TEST: discard below a threshold
#define SHADERFLAG_LIGHTING                                                    \
  0x2 // GL_LIGHTING: ambient, material and directional light uniforms
#define SHADERFLAG_ALPHAMODULATE                                               \
  0x4 // AlphaModulate scales the output alpha (emu_EnableAlphaModulate)
#define SHADERFLAG_COLORMATERIAL                                               \
  0x8 // lit, and the vertex colour is the emissive term (GL_COLOR_MATERIAL), or
      // with COLORMATERIALAMBIENT the ambient
#define SHADERFLAG_VERTEXCOLOR                                                 \
  0x10 // the vertex (or global) colour modulates the output (Out_Color)
#define SHADERFLAG_TEXTURE 0x20 // GL_TEXTURE_2D: the diffuse texture
#define SHADERFLAG_ENVMAP                                                      \
  0x40 // the environment map from reflected texture coordinates
       // (emu_SetEnvMap's mode 0)
#define SHADERFLAG_SKIN3WEIGHTS 0x80  // skinned, three bone weights
#define SHADERFLAG_SKIN4WEIGHTS 0x100 // skinned, four bone weights
#define SHADERFLAG_SKIN (SHADERFLAG_SKIN3WEIGHTS | SHADERFLAG_SKIN4WEIGHTS)
#define SHADERFLAG_CAMERANORMALS                                               \
  0x200 // normals facing the camera (emu_SetCameraBasedNormals)
#define SHADERFLAG_FOG 0x400 // distance fog (emu_DistanceFogSetEnabled)
#define SHADERFLAG_ENHANCEDDETAIL                                              \
  0x800 // sharper texture sampling (emu_TexturingSetEnhancedDetail)
#define SHADERFLAG_BACKLIGHT                                                   \
  0x1000 // a back light opposite the first directional light
         // (emu_LightingSetBackLight)
#define SHADERFLAG_DIRLIGHT1 0x2000 // the first directional light
#define SHADERFLAG_DIRLIGHT2 0x4000 // the second directional light
#define SHADERFLAG_DIRLIGHT3 0x8000 // the third directional light
#define SHADERFLAG_DIRLIGHTS                                                   \
  (SHADERFLAG_DIRLIGHT1 | SHADERFLAG_DIRLIGHT2 | SHADERFLAG_DIRLIGHT3)
// PC: the three bits are a count of directional lights, 0 to 7, not three
// lights (Android's at most three, the third behind its mobile effect setting):
// D3D9's device lights 8 of any type, and PC's game lights an atomic with up to
// 7 directionals (pDirect and the six pExtraDirectionals,
// src/Game/RwStuff/lights.cpp)
#define SHADERFLAG_DIRLIGHTSHIFT 13
#define SHADERFLAG_DIRLIGHTMAX 7
#define SHADERFLAG_DIRLIGHTCOUNT(flags)                                        \
  (((flags) & SHADERFLAG_DIRLIGHTS) >> SHADERFLAG_DIRLIGHTSHIFT)
#define SHADERFLAG_DETAILTEXTURE                                               \
  0x10000 // a detail texture in the environment map's slot
          // (emu_TextureSetDetailTexture)
#define SHADERFLAG_TEXCOORDFIXED                                               \
  0x20000 // fixed-point texture coordinates (the shader divides by 512)
#define SHADERFLAG_TEXCOORDPROJECTED                                           \
  0x40000 // four-component texture coordinates (the shader divides by w)
#define SHADERFLAG_WATER                                                       \
  0x80000 // the water's detail texture and alpha blend (WaterSpecs)
#define SHADERFLAG_COLOR2                                                      \
  0x100000 // a second vertex colour, mixed in by ColorInterp
#define SHADERFLAG_GLOBALCOLOR                                                 \
  0x200000 // no colour array: the global colour, a constant attribute
#define SHADERFLAG_BYTENORMALS 0x400000 // unsigned byte normals
#define SHADERFLAG_RENDERSPHERE                                                \
  0x800000 // render into a sphere map around the camera
           // (emu_SetRenderingSphere)
#define SHADERFLAG_REFLECTION                                                  \
  0x1000000 // the environment map from the reflection vector (emu_SetEnvMap's
            // mode 1)
#define SHADERFLAG_TEXMATRIX                                                   \
  0x2000000 // texture coordinates through the texture matrix
#define SHADERFLAG_GAMMA 0x4000000 // brighten the output by half (emu_GammaSet)
// PS2 Visuals (#5791): GAMMA's bit, which nothing on PC sets, for the PS2's
// building colour (src/Game/Pipes/BuildingLightingPS2.h,
// gl2toes2/ImplPCPipes.cpp's emu_PS2SetBuilding): unlit, the vertex colour kept
// under 230/255, times the material's colour (PCEnvV), plus the ambient term
// (PCEnvU.xyz), at most PCEnvU.w, and the texture times it (up to 2)
#define SHADERFLAG_PS2BUILDING SHADERFLAG_GAMMA
// PC: PC's custom pipelines' D3D9 texture stage 1 and their specular light
// (#4451, gl2toes2/ImplPCPipes.cpp)
#define SHADERFLAG_PCENVMAP                                                    \
  0x8000000 // an env map at the camera-space normal through a texture transform
#define SHADERFLAG_PCENVMAP2                                                   \
  0x10000000 // an env map at the second texture coordinates through a texture
             // transform
#define SHADERFLAG_PCSPECULAR                                                  \
  0x20000000 // a directional light's D3D9 specular, ambient and diffuse
#define SHADERFLAG_PCENVMAPS (SHADERFLAG_PCENVMAP | SHADERFLAG_PCENVMAP2)
// PS2 Visuals (#5791): both bits together, one of the PS2's car effect passes
// (src/Game/Pipes/VehicleShinePS2.h, gl2toes2/ImplPCPipes.cpp's
// emu_PS2SetShinePass): the texture at coordinates worked out from the
// object-space normal (and the second texture coordinates), or the specular
// map's from the light's reflection, times a colour, and nothing else (the pass
// is added to the frame)
#define SHADERFLAG_PS2SHINE SHADERFLAG_PCENVMAPS
// PC: D3D9's default render callback's rules (#4602,
// world/pipe/p2/mbr/openglpipe.cpp)
#define SHADERFLAG_PCMATERIALCOLOR                                             \
  0x40000000 // unlit: the colour times the material's colour (D3D9pipe.c's
             // D3DTA_TFACTOR, rxGEOMETRY_MODULATE)
#define SHADERFLAG_COLORMATERIALAMBIENT                                        \
  0x80000000 // with COLORMATERIAL: the vertex colour is the ambient term
             // (D3DRS_AMBIENTMATERIALSOURCE D3DMCS_COLOR1)

enum RQShaderVectorConstantID {
  SCV_AmbientLightColor,
  SCV_DirLightDiffuseColor,
  SCV_DirLightDirection,
  SCV_DirBackLightDirection,
  SCV_DirLight2DiffuseColor,
  SCV_DirLight2Direction,
  SCV_DirLight3DiffuseColor,
  SCV_DirLight3Direction,
  SCV_MaterialEmissive,
  SCV_MaterialAmbient,
  SCV_MaterialDiffuse,
  SCV_EnvMapCoefficient,
  SCV_CameraPosition,
  SCV_FogDistances,
  SCV_FogColor,
  SCV_ContrastMult,
  SCV_ContrastAdd,
  SCV_DetailTilingFactor,
  SCV_AlphaModulate,
  SCV_ColorInterp,
  SCV_RedGrade,
  SCV_GreenGrade,
  SCV_BlueGrade,
  SCV_WaterSpecs,
  // PC: SHADERFLAG_PCENVMAP/PCENVMAP2's and SHADERFLAG_PCSPECULAR's
  // (gl2toes2/ImplPCPipes.cpp)
  SCV_PCEnvU,
  SCV_PCEnvV,
  SCV_PCEnvW,
  SCV_PCEnvCombine,
  SCV_PCSpecDirection,
  SCV_PCSpecColor,
  SCV_PCSpecLight,
  // PC: the fourth to seventh directional lights (SHADERFLAG_DIRLIGHTCOUNT),
  // PC's material colour (SHADERFLAG_PCMATERIALCOLOR) and alpha test reference
  // (rwRENDERSTATEALPHATESTFUNCTION/REF)
  SCV_DirLight4DiffuseColor,
  SCV_DirLight4Direction,
  SCV_DirLight5DiffuseColor,
  SCV_DirLight5Direction,
  SCV_DirLight6DiffuseColor,
  SCV_DirLight6Direction,
  SCV_DirLight7DiffuseColor,
  SCV_DirLight7Direction,
  SCV_PCMaterialColor,
  SCV_AlphaTestRef,
  SCV_MAX,
};

enum RQShaderMatrixConstantID {
  SCM_ProjectionMatrix,
  SCM_ViewMatrix,
  SCM_ObjectMatrix,
  SCM_NormalMatrix,
  SCM_MAX,
};

enum RQConstantType {
  RQCT_Float,
  RQCT_Vec2,
  RQCT_Vec3,
  RQCT_Vec4,
  RQCT_Mat33,
  RQCT_Mat44,
  RQCT_Bones,
  RQCT_Attribute,
  RQCT_MAX,
};

class RQShader {
protected:
  RQShader() {}

public:
  virtual ~RQShader() {}
  virtual void SetVectorConstant(RQShaderVectorConstantID, const float *,
                                 int) = 0;
  virtual void SetMatrixConstant(RQShaderMatrixConstantID, const float *) = 0;
  virtual void SetBonesConstant(int, const float *) = 0;
  virtual void SetColorAttribute(const float *) = 0;
  virtual void Select() = 0;
  static bool BuildSource(unsigned int flags, const char **pixelSource,
                          const char **vertexSource);
};
