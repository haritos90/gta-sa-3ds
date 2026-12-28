// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../../../OSWrapper/arch64define.h"
#include "../rq/RQShader.h"
#include "../rq/RenderQueue.h"
#include "glinterface.h"
#include "stubbedgl.h"

class EmuShader;
class RQMatrix;

// Which headers declared these isn't in the DWARF (this one, unconfirmed);
// defined in the files named
extern unsigned int curShaderStateFlags; // ImplState.cpp; its bits are
                                         // SHADERFLAG_* (../rq/RQShader.h)
extern EmuShader *curAssignedShader;     // ImplShader.cpp
RQMatrix *GetCurrentTextureMatrix();     // EmuMatrices.cpp
int emu_IsAltRenderTarget();             // EmuRenderTarget.cpp
GLboolean emu_IsAltDrawing();            // EmuRenderTarget.cpp
void emu_FlushAltRenderTarget();         // EmuRenderTarget.cpp
void emu_ArraysReset();                  // ImplArrays.cpp
void emu_ArraysVertex(GLvoid *vertexData, GLuint bufferSize, GLuint vertexCount,
                      GLuint vertexStride); // ImplArrays.cpp
void emu_ArraysVertexAttrib(GLuint attributeIndex, GLint numComponents,
                            GLenum type, GLboolean normalize,
                            GLsizei offset); // ImplArrays.cpp
void emu_ArraysIndices(GLvoid *indexData, GLenum type,
                       GLuint count); // ImplArrays.cpp
u_native emu_ArraysStore(GLboolean cpuSide,
                         GLboolean claimCPUPtr); // ImplArrays.cpp
void emu_ArraysDelete(u_native arrayRef);        // ImplArrays.cpp
void *emu_ArraysLock(u_native arrayRef);         // ImplArrays.cpp
void emu_ArraysUnlock(u_native arrayRef);        // ImplArrays.cpp
void emu_SkinSetMatrices(float *matrices,
                         int count); // EmuSkinning.cpp, unconfirmed
void emu_ArraysDrawStored(u_native arrayRef, GLenum mode); // ImplArrays.cpp
void emu_ArraysDrawStoredSeparate(u_native indexRef, u_native vertexRef,
                                  GLenum mode, GLuint indexOffset,
                                  GLuint indexCount); // ImplArrays.cpp
void emu_DisableAlphaModulate();                      // EmuLighting.cpp
void emu_EnableAlphaModulate(float modValue);         // EmuLighting.cpp
void emu_glDisable(GLenum cap);                       // EmuRenderState.cpp
void emu_glEnable(GLenum cap);                        // EmuRenderState.cpp
void emu_glPushAndLoadMatrix(float *m);               // EmuMatrices.cpp
void emu_glPopMatrix();                               // EmuMatrices.cpp
void emu_glMatrixMode(GLenum mode);                   // EmuMatrices.cpp
// emu_glMatrixMode's own mode for the view matrix, kept apart from the model
// matrix (not an OpenGL value; the name is ours, not the original's
// (unconfirmed))
#define EMU_MATRIXMODE_VIEW 0x1703
void emu_glPushMatrix();                                   // EmuMatrices.cpp
void emu_glLoadIdentity();                                 // EmuMatrices.cpp
void emu_glScalef(GLfloat x, GLfloat y, GLfloat z);        // EmuMatrices.cpp
void emu_glScaled(GLdouble x, GLdouble y, GLdouble z);     // EmuMatrices.cpp
void emu_glTranslated(GLdouble x, GLdouble y, GLdouble z); // EmuMatrices.cpp
void emu_glMultMatrixf(const GLfloat *m);                  // EmuMatrices.cpp
void emu_glRotatef(GLfloat angle, GLfloat x, GLfloat y,
                   GLfloat z);                          // EmuMatrices.cpp
void emu_glTranslatef(GLfloat x, GLfloat y, GLfloat z); // EmuMatrices.cpp
void emu_ArraysDrawCurrent(GLenum mode);                // ImplArrays.cpp
void emu_SetSecondVertexColor(GLboolean enabled,
                              GLfloat interpAmt); // EmuCustomShader.cpp
void emu_SetEnvMap(void *texture, float coefficient,
                   int mode); // ImplEnvMap.cpp
void emu_ResetEnvMap();       // ImplEnvMap.cpp
// PC: PC's custom pipelines' texture stage 1 and specular light
// (ImplPCPipes.cpp, #4451)
void emu_PCSetEnvMap(void *texture, GLboolean fromTexCoord1, const float *u,
                     const float *v, const float *w, float coefficient,
                     float diffuseWeight, float blend);
void emu_PCResetEnvMap();
// PC: what texture stage 1 does with its map, as D3D9's stages and ps_1_1
// shaders of PC's matfx pipeline (plugin/matfx/mbr/effectPipesMBR.cpp, from
// effectPipesD3D9.c) combine it: the shader's PCEnvCombine.w. emu_PCSetEnvMap
// sets EMU_PCSTAGE_ENVMAP; set another after it. Names ours (not Android's)
enum EmuPCStageOp {
  EMU_PCSTAGE_ENVMAP,      // the custom pipelines' sum (and matfx's
                           // D3DTOP_MULTIPLYADD/ADD): PCEnvCombine.x, .y, .z
  EMU_PCSTAGE_ENVMAPALPHA, // dwEnvMapPixelShader/dwEnvMapNoBaseTexturePixelShader:
                           // + the map times its alpha times .x
  EMU_PCSTAGE_ENVMAPPASS,    // the env map's blended pass: the map times .x
                             // (D3DTOP_MODULATE with TFACTOR), its alpha
  EMU_PCSTAGE_MODULATE,      // D3DTOP_MODULATE (TEXTURE, CURRENT), the alpha
                             // CURRENT's
  EMU_PCSTAGE_MODULATE2X,    // D3DTOP_MODULATE2X (TEXTURE, CURRENT), the alpha
                             // CURRENT's
  EMU_PCSTAGE_MODULATEALPHA, // D3DTOP_MODULATE (TEXTURE | D3DTA_ALPHAREPLICATE,
                             // CURRENT), the alpha CURRENT's
  EMU_PCSTAGE_BLENDTEXTUREALPHA, // stage 0 the texture alone,
                                 // D3DTOP_BLENDTEXTUREALPHA, then times the
                                 // diffuse
  EMU_PCSTAGE_MODULATEPASS,      // a blended pass's texture: the map times the
                                 // diffuse colour, alpha too
  EMU_PCSTAGE_BUMPMAP, // dwBumpMapPixelShader: (t0 * (1 - t0.a) + t1 * t1.a) *
                       // the diffuse colour
};
void emu_PCSetStageOp(int op);
// PC: one more attribute of a stored array (emu_ArraysStore's), at its
// vertices' stride
void emu_ArraysStoredAttrib(u_native arrayRef, GLuint attributeIndex,
                            GLint numComponents, GLenum type,
                            GLboolean normalize, GLsizei offset);
// PS2 Visuals (#5791): one of the PS2's car effect passes for the next draws
// (SHADERFLAG_PS2SHINE: the texture on unit 1, the pass's rows u, v and w,
// its colour, specular for the specular map's kind), until
// emu_PS2ResetShinePass (ImplPCPipes.cpp)
void emu_PS2SetShinePass(void *texture, GLboolean specular, const float *u,
                         const float *v, const float *w, float colour);
void emu_PS2ResetShinePass();
// PS2 Visuals (#5791): the PS2's building colour for the next draws
// (SHADERFLAG_PS2BUILDING: the ambient term, the material's colour and the
// colour's largest value), until emu_PS2ResetBuilding (ImplPCPipes.cpp)
void emu_PS2SetBuilding(const float *ambient, const float *matColour,
                        float limit);
void emu_PS2ResetBuilding();
void emu_PCSetSpecular(const float *directionToLight, const float *color,
                       float lightAmbient, float lightDiffuse, float power);
void emu_PCResetSpecular();
void emu_PCApplyShaderConstants(RQShader *shader, unsigned int programFlags);
// PC: D3D9's TFACTOR for an unlit mesh's material colour (NULL: none) and the
// alpha test's reference (EmuLighting.cpp)
void emu_PCSetMaterialColor(const float *color);
void emu_SetAlphaTestRef(float ref);
void emu_glColorMaterial(GLenum face, GLenum mode); // EmuImmRendering.cpp
void emu_glLightModelfv(GLenum pname, const GLfloat *params); // EmuLighting.cpp
void emu_glLightf(GLenum light, GLenum pname, GLfloat param); // EmuLighting.cpp
void emu_glLightfv(GLenum lightId, GLenum pname,
                   const GLfloat *params); // EmuLighting.cpp
void emu_glMaterialfv(GLenum face, GLenum pname,
                      const GLfloat *params);         // EmuLighting.cpp
GLboolean emu_glIsEnabled(GLenum cap);                // EmuRenderState.cpp
void emu_glColor4fv(const GLfloat *v);                // EmuImmRendering.cpp
void emu_glBegin(GLenum mode);                        // EmuImmRendering.cpp
void emu_glEnd();                                     // EmuImmRendering.cpp
void emu_glColor4ubv(const GLubyte *v);               // EmuImmRendering.cpp
void emu_glTexCoord2fv(const GLfloat *v);             // EmuImmRendering.cpp
void emu_glVertex3fv(const GLfloat *v);               // EmuImmRendering.cpp
void emu_glVertex3f(GLfloat x, GLfloat y, GLfloat z); // EmuImmRendering.cpp
void emu_glTexCoord2f(GLfloat s, GLfloat t);          // EmuImmRendering.cpp
void emu_CustomShaderSet(GLvoid *withShader);         // EmuCustomShader.cpp
void emu_CustomShaderUniform(GLvoid *withShader, unsigned int id, int numFloats,
                             GLfloat *floatData); // EmuCustomShader.cpp
GLvoid *emu_CustomShaderCreate(const char *pixelCode,
                               const char *vertexCode); // EmuCustomShader.cpp
void emu_CustomShaderDelete(GLvoid *toDelete);          // EmuCustomShader.cpp
GLboolean emu_ArraysGetShareResource();                 // ImplArrays.cpp
void emu_SetTextureMatrixEnabled(float *values,
                                 GLboolean with); // EmuCustomShader.cpp
extern bool emu_InternalBlendEnabled;             // ImplInternal.cpp

extern unsigned int curEmulatorStateFlags; // ImplState.cpp

// Bits of curEmulatorStateFlags, the emulator's state that isn't a shader
// feature. The DWARF names none: names ours, not the original's (unconfirmed)
#define EMUFLAG_VERTEXCOLORS                                                   \
  0x800000 // the arrays have a colour per vertex (else the global colour is
           // set)
#define EMUFLAG_DEPTHTEST 0x1000000     // GL_DEPTH_TEST
#define EMUFLAG_BLEND 0x4000000         // GL_BLEND
#define EMUFLAG_COLORMATERIAL 0x8000000 // GL_COLOR_MATERIAL
#define EMUFLAG_LIGHTSCHANGED                                                  \
  0x10000000 // lighting or a light changed: AssignShader re-counts the lights
#define EMUFLAG_INBEGINEND 0x40000000 // between emu_glBegin and emu_glEnd
RQVertexAttributeFormat GLTypeToRQ(GLenum type); // EmuImmRendering.cpp
RQMatrix *GetCurrentObjectMatrix();              // EmuMatrices.cpp
RQMatrix *GetCurrentViewMatrix();                // EmuMatrices.cpp
RQMatrix *GetCurrentProjectionMatrix();          // EmuMatrices.cpp

// Queues a render queue command with one value: the DWARF has the value as a
// `const` local `send` in a block of its own wherever this is used. The macro's
// name is ours (unconfirmed)
// (a block: barstate.cpp's RwOpenGLSetDepthFunction uses it as an if's whole
// body, where only the command was conditional and its value always queued)
#define EMU_QUEUE1(cmd, type, value)                                           \
  {                                                                            \
    renderQueue->QueueCommand(cmd);                                            \
    {                                                                          \
      const type send = value;                                                 \
      renderQueue->QueueData(&send, sizeof(send));                             \
    }                                                                          \
    renderQueue->ApplyQueued();                                                \
  }

// inline (emuinternal.h lines 12 and 19 in the DWARF); the bodies are from
// their users (emu_glEnable, emu_glDisable; the DWARF has no
// emu_InternalGetBlend inlined there, so the check is inside)
inline void emu_InternalEnableBlend() {
  if (!emu_InternalBlendEnabled) {
    EMU_QUEUE1(rqEnableBlend, unsigned int, 1)
    emu_InternalBlendEnabled = true;
  }
}

inline void emu_InternalDisableBlend() {
  if (emu_InternalBlendEnabled) {
    EMU_QUEUE1(rqEnableBlend, unsigned int, 0)
    emu_InternalBlendEnabled = false;
  }
}

// inline (emuinternal.h line 26 in the DWARF); the body is from its users
// (RxOpenGLMeshInstanceData::DrawStored)
inline bool emu_InternalGetBlend() { return emu_InternalBlendEnabled; }

// Queues a render queue command with two values, each a `const` local `send` in
// a block of its own (the DWARF has both on the line of the use). The macro's
// name is ours (unconfirmed)
#define EMU_QUEUE2(cmd, type1, value1, type2, value2)                          \
  {                                                                            \
    renderQueue->QueueCommand(cmd);                                            \
    {                                                                          \
      const type1 send = value1;                                               \
      renderQueue->QueueData(&send, sizeof(send));                             \
    }                                                                          \
    {                                                                          \
      const type2 send = value2;                                               \
      renderQueue->QueueData(&send, sizeof(send));                             \
    }                                                                          \
    renderQueue->ApplyQueued();                                                \
  }
