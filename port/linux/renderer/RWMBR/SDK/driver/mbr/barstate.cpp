// The OpenGL driver's render states, sent to the render queue.
#include "baintogl.h"
#include "barstate.h"
#include "../common/barwtyp.h"
#include "../../gl2toes2/emuinternal.h"
#include "../../os/mbr/ostypes.h"
#include "../../rq/RQEnums.h"
#include "../../rq/RQTexture.h"
#include "../../src/baraster.h"

// New (sa_modern #5781): as d3d9rendst.c's, where linear fog is whole when not 0 (the game draws past the far clip it
// fogs to, Main.cpp's BeginFarClipBeyondFog); 0 is RenderWare's, the camera's far plane
extern "C" RwReal _rwFogEndOverride;  // Main.cpp's (the Windows exe links D3D9's driver and this one together)
#include "../../src/plcore/bacolor.h"
#include "../../src/plcore/baimmedi.h"
#include "../../src/texdb/batexdb.h"

// OpenGL constants the emulation takes (not in stubbedgl.h yet)
#define GL_ALPHA_TEST 0x0BC0
#define GL_BLEND 0x0BE2
#define GL_TEXTURE_2D 0x0DE1

#define GL_SPECULAR 0x1202
#define GL_DEPTH_TEST 0x0B71

// defined in gl2toes2/EmuRenderState.cpp
void emu_glClearStencil(GLint s);
// defined in gl2toes2/EmuRenderTarget.cpp
void emu_glClearColor(GLclampf red, GLclampf green, GLclampf blue, GLclampf alpha);
// defined in gl2toes2/EmuImmRendering.cpp
void emu_glColor4f(GLfloat red, GLfloat green, GLfloat blue, GLfloat alpha);
// defined in the gl2toes2 emulation
void emu_TexturingSetEnhancedDetail(unsigned char on);
void emu_SetCameraBasedNormals(unsigned char on);
void emu_TextureSetDetailTexture(void *texture, unsigned int tiling);
void emu_DistanceFogSetEnabled(unsigned char on);
void emu_DistanceFogSetup(float a, float b, float c, float d, float e);
// defined in baim2dgl.cpp
void _rwOpenGLIm2DSetVertexFuncs(RwBool zTestOn, RwBool zWriteOn, RwBool alphaVertexOn);
// the game's
int GetMobileEffectSetting();
bool AllowDistanceFog();

typedef struct
{
    RwShadeMode shadeMode;
    RwUInt8 activeTexUnit;
    RwRaster **texRaster;
    RwTextureFilterMode *texFilterMode;
    RwTextureAddressMode *texAddressModeU;
    RwTextureAddressMode *texAddressModeV;
    RwBool lastTextureHadAlpha;
    RwBool depthTestOn;
    RwBool depthWriteOn;
    RwBlendFunction srcBlend;
    RwBlendFunction destBlend;
    RwBool alphaBlendingOn;
    RwBool fogOn;
    RwRGBA fogColor;
    RwFogType fogType;
    RwReal fogDensity;
    RwReal fogStart;
    RwReal fogEnd;
    RwBool stencilOn;
    RwStencilFunction stencilFunction;
    RwInt32 stencilReference;
    RwUInt32 stencilMask;
    RwUInt32 stencilWriteMask;
    RwStencilOperation stencilFail;
    RwStencilOperation stencilZFail;
    RwStencilOperation stencilZPass;
    RwUInt32 stencilClearVal;
    // PC (GTA_FIXES): D3D9's colour write mask (D3DRS_COLORWRITEENABLE's red 1, green 2, blue 4 and alpha 8), which
    // RenderWare has no render state for: RwOpenGLSetColorWriteMask
    RwUInt32 colorWriteMask;
    RwCullMode cullMode;
    // PC: D3D9's alpha test function and reference (rwRENDERSTATEALPHATESTFUNCTION/REF), which Android's ignored
    RwAlphaTestFunction alphaTestFunction;
    RwUInt32 alphaTestRef;
} rwOGlRenderState;

static rwOGlRenderState RenderState;

// indexed by RwBlendFunction; -1 where ES2 has no such factor
static RQBlendFactor SrcBlendModes[12] = {
    (RQBlendFactor)-1, RBF_Zero,     RBF_One,         (RQBlendFactor)-1, (RQBlendFactor)-1, RBF_SrcAlpha,
    RBF_InvSrcAlpha,   RBF_DstAlpha, RBF_InvDstAlpha, RBF_DstColor,      RBF_InvDstColor,   RBF_SrcAlpha,
};

static RQBlendFactor DstBlendModes[12] = {
    (RQBlendFactor)-1, RBF_Zero,     RBF_One,         RBF_SrcColor,      RBF_InvSrcColor,   RBF_SrcAlpha,
    RBF_InvSrcAlpha,   RBF_DstAlpha, RBF_InvDstAlpha, (RQBlendFactor)-1, (RQBlendFactor)-1, (RQBlendFactor)-1,
};

// indexed by RwCullMode
static RQCullMode cModes[4] = {(RQCullMode)-1, RCM_None, RCM_Back, RCM_Front};

// PC: the stencil test's three-value commands (rqStencilFunc, rqStencilOp). RenderWare's RwStencilFunction (D3D9's
// D3DCMPFUNC) is RQDepthFunc's order from 1, its RwStencilOperation (D3DSTENCILOP) RQStencilOp's from 1
static void QueueStencil(RQCommand cmd, unsigned int a, unsigned int b, unsigned int c)
{
    const unsigned int data[3] = {a, b, c};
    renderQueue->QueueCommand(cmd);
    renderQueue->QueueData(data, sizeof(data));
    renderQueue->ApplyQueued();
}

bool rwIsDepthWriteOn()
{
    return RenderState.depthWriteOn;
}

bool rwIsAlphaBlendOn()
{
    return RenderState.alphaBlendingOn;
}

extern "C"
{
    int textureEnhanced;
    int textureDetail;
    int textureCameraNormals;
    int textureForceZOff;
    int textureDecalZ;
    int gNoDetailTextures;
}

inline void HandleEnhancedDetail(const RwUInt16 flags)
{
    if (flags & rwRASTERENHANCEDDETAIL)
    {
        if (!textureEnhanced)
        {
            emu_TexturingSetEnhancedDetail(1);
            textureEnhanced = 1;
        }
    }
    else if (textureEnhanced)
    {
        emu_TexturingSetEnhancedDetail(0);
        textureEnhanced = 0;
    }
}

inline void HandleCameraNormals(const RwUInt16 flags)
{
    if (flags & rwRASTERCAMERANORMALS)
    {
        if (!textureCameraNormals)
        {
            emu_SetCameraBasedNormals(1);
            textureCameraNormals = 1;
        }
    }
    else if (textureCameraNormals)
    {
        emu_SetCameraBasedNormals(0);
        textureCameraNormals = 0;
    }
}

inline void HandleForceZOff(const RwUInt16 flags)
{
    if (flags & rwRASTERFORCEZOFF)
    {
        if (!textureForceZOff)
        {
            if (RenderState.depthWriteOn)
            {
                EMU_QUEUE1(rqEnableDepthWrite, unsigned int, 0);
            }

            textureForceZOff = 1;
        }
    }
    else if (textureForceZOff)
    {
        if (RenderState.depthWriteOn)
        {
            EMU_QUEUE1(rqEnableDepthWrite, unsigned int, 1);
        }

        textureForceZOff = 0;
    }
}

inline void HandleDetailTexture(RwRaster *raster)
{
    // PC: no detail textures (they're the texture database's, which PC's RenderWare doesn't have: no
    // RwRaster::dbEntry, and rwRASTERDETAILTEXTURE is 0)
    if (textureDetail)
    {
        emu_TextureSetDetailTexture(NULL, 0);
        textureDetail = 0;
    }
}

inline void HandleDecalZ(const RwUInt16 flags)
{
    if (flags & rwRASTERDECALZ)
    {
        if (!textureDecalZ)
        {
            EMU_QUEUE1(rqSetZBias, unsigned int, 1);
            EMU_QUEUE1(rqSetCull, unsigned int, RCM_Back);
            textureDecalZ = 1;
        }
    }
    else if (textureDecalZ)
    {
        EMU_QUEUE1(rqSetZBias, unsigned int, 0);
        EMU_QUEUE1(rqSetCull, unsigned int, cModes[RenderState.cullMode]);
        textureDecalZ = 0;
    }
}

inline void HandleNoAlphaTest(const RwUInt16 flags)
{
    if (flags & rwRASTERNOALPHATEST)
        emu_glDisable(GL_ALPHA_TEST);
}

inline void HandleTextureEnhancements(RwRaster *texRaster)
{
    if (texRaster)
    {
        HandleEnhancedDetail(texRaster->privateFlags);
        HandleCameraNormals(texRaster->privateFlags);
        HandleDetailTexture(texRaster);
        HandleForceZOff(texRaster->privateFlags);
        HandleDecalZ(texRaster->privateFlags);
        HandleNoAlphaTest(texRaster->privateFlags);
    }
    else
    {
        HandleEnhancedDetail(0);
        HandleCameraNormals(0);
        HandleForceZOff(0);
        HandleDecalZ(0);
    }
}

void _rwOpenGLRenderStateClose()
{
    if (RenderState.texRaster)
    {
        RwDriverFree(RenderState.texRaster);
        RenderState.texRaster = NULL;
    }

    if (RenderState.texFilterMode)
    {
        RwDriverFree(RenderState.texFilterMode);
        RenderState.texFilterMode = NULL;
    }

    if (RenderState.texAddressModeU)
    {
        RwDriverFree(RenderState.texAddressModeU);
        RenderState.texAddressModeU = NULL;
    }

    if (RenderState.texAddressModeV)
    {
        RwDriverFree(RenderState.texAddressModeV);
        RenderState.texAddressModeV = NULL;
    }
}

void _rwOpenGLInvalidateRStateCachedTexture()
{
    RenderState.texRaster[RenderState.activeTexUnit] = NULL;
}

RwUInt8 _rwOpenGLSetActiveTextureUnit(const RwUInt8 textureUnit)
{
    RenderState.activeTexUnit = 0;

    return 0;
}

RwUInt8 _rwOpenGLGetActiveTextureUnit()
{
    return RenderState.activeTexUnit;
}

// PC: D3D9's alpha test is on while blending is (vertex alpha or a texture with alpha) and its function isn't
// rwALPHATESTFUNCTIONALWAYS (d3d9rendst.c's _RwD3D9StateCache.alphaTestEnable), at its reference: Android's was on for
// any texture with alpha, at a threshold fixed in its shader
static void HandleAlphaTest()
{
    if ((RenderState.alphaBlendingOn || RenderState.lastTextureHadAlpha) &&
        RenderState.alphaTestFunction != rwALPHATESTFUNCTIONALWAYS)
    {
        emu_glEnable(GL_ALPHA_TEST);
    }
    else
    {
        emu_glDisable(GL_ALPHA_TEST);
    }
}

static void HandleAlphaTestRef()
{
    // a pixel's alpha is a multiple of 1/255: GREATER passes from ref + 1, GREATEREQUAL from ref (the shader's test is
    // alpha >= AlphaTestRef); the others aren't used by PC's game
    RwReal ref = (RwReal)RenderState.alphaTestRef;
    if (RenderState.alphaTestFunction == rwALPHATESTFUNCTIONGREATEREQUAL)
        ref -= 0.5f;
    else
        ref += 0.5f;
    emu_SetAlphaTestRef(ref / 255.0f);
}

// PC: D3D9's linear fog from the camera's fog plane to its far plane, taken when the fog type is set
// (d3d9rendst.c's rwD3D9RenderStateFogType), in the colour the fog colour state has now (D3DRS_FOGCOLOR). Android's
// took both when the fog was switched on, so the game's fog colour, set after that, was the last frame's sky colour
static void HandleFogSetup()
{
    // red, green, blue: the fog colour state keeps the 0xAARRGGBB long, whose low byte (the RwRGBA's blue) is red
    emu_DistanceFogSetup(RenderState.fogStart, RenderState.fogEnd, RenderState.fogColor.blue / 255.0f,
                         RenderState.fogColor.green / 255.0f, RenderState.fogColor.red / 255.0f);
}

void _rwGLHandleBlend(RwRaster *raster)
{
    bool useBlend = false;

    // PC: the raster's alpha as D3D9's raster extension has it (rasExt->alpha: the TXD's alpha flag or its format,
    // an image's alpha, a created raster's format: baintogl.cpp, texcreate.cpp), which turns on D3D9's blending
    // (d3d9rendst.c's textureAlphaBlendEnable); Android's took any format but 888
    {
        useBlend = RASTEREXTFROMRASTER(raster)->alpha != 0;
    }

    if (useBlend)
    {
        if (!RenderState.alphaBlendingOn)
        {
            emu_glEnable(GL_BLEND);
        }
    }
    else
    {
        if (!RenderState.alphaBlendingOn)
        {
            emu_glDisable(GL_BLEND);
        }
    }

    RenderState.lastTextureHadAlpha = useBlend;

    HandleAlphaTest();
}

RwBool _rwOpenGLSetRenderStateNoExtras(RwRenderState state, void *param)
{
    if (state == rwRENDERSTATETEXTURERASTER)
    {
        RwRaster *texRaster = (RwRaster *)param;

        if (texRaster != NULL)
        {
            _rwGlRasterExt *rasExt;

            if (RenderState.texRaster[RenderState.activeTexUnit] == NULL)
            {
                emu_glEnable(GL_TEXTURE_2D);
            }

            if (RenderState.texRaster[RenderState.activeTexUnit] != texRaster)
            {
                rasExt = RASTEREXTFROMRASTER(texRaster);

                RenderState.texRaster[RenderState.activeTexUnit] = texRaster;

                _rwGLHandleBlend(texRaster);

                if (rasExt->tex)
                {
                    // PC: no texture database to tell a texture is in use (RwRaster::dbEntry)

                    RQWrapMode mode = (RenderState.texAddressModeU[RenderState.activeTexUnit] == rwTEXTUREADDRESSCLAMP)
                                          ? WM_Clamp
                                          : WM_Repeat;

                    rasExt->tex->Select(0);
                    rasExt->tex->SetWrap(mode, mode);
                }

                HandleTextureEnhancements(texRaster);
            }
        }
        else if (RenderState.texRaster[RenderState.activeTexUnit] != NULL)
        {
            emu_glDisable(GL_TEXTURE_2D);

            if (RenderState.lastTextureHadAlpha)
            {
                RenderState.lastTextureHadAlpha = FALSE;

                if (!RenderState.alphaBlendingOn)
                {
                    emu_glDisable(GL_BLEND);
                }
            }

            HandleAlphaTest();  // PC: on with vertex alpha (Android's was off without a texture)

            RenderState.texRaster[RenderState.activeTexUnit] = NULL;

            // the slot just cleared, not NULL: a constant argument makes HandleTextureEnhancements cheap enough to
            // inline here, which keeps it from inlining HandleForceZOff (the original does the opposite)
            HandleTextureEnhancements(RenderState.texRaster[RenderState.activeTexUnit]);
        }
    }

    return TRUE;
}

extern "C" RwTextureAddressMode curGlobalMode = rwTEXTUREADDRESSWRAP;

void ResetBlend()
{
    RenderState.srcBlend = rwBLENDZERO;
    RenderState.destBlend = rwBLENDZERO;
}

RwBool _rwOpenGLSetRenderState(RwRenderState state, void *param)
{
    switch (state)
    {
    case rwRENDERSTATEFOGENABLE:
        if (RenderState.fogOn != (RwBool)(RwInt32)(u_native)param)
        {
            RenderState.fogOn = (RwBool)(RwInt32)(u_native)param;

            if (RenderState.fogOn && AllowDistanceFog() == true)
            {
                emu_DistanceFogSetEnabled(1);  // PC: the distances and colour are the fog type's and colour's
            }
            else
            {
                emu_DistanceFogSetEnabled(0);
            }
        }
        break;

    case rwRENDERSTATEFOGCOLOR:
        *(RwUInt32 *)&RenderState.fogColor = (RwUInt32)(u_native)param;
        HandleFogSetup();  // PC: D3DRS_FOGCOLOR at once
        break;

    // PC: D3D9's (Android's refused it): linear fog takes the current camera's fog and far planes
    case rwRENDERSTATEFOGTYPE:
        RenderState.fogType = (RwFogType)(RwInt32)(u_native)param;
        if (RenderState.fogType == rwFOGTYPELINEAR)
        {
            RenderState.fogStart = dgGGlobals.curCamera->fogPlane;
            RenderState.fogEnd =
                _rwFogEndOverride > 0.0f ? _rwFogEndOverride : dgGGlobals.curCamera->farPlane;  // #5781
            HandleFogSetup();
        }
        break;

    case rwRENDERSTATETEXTUREADDRESS:
    {
        RwTextureAddressMode addressMode = (RwTextureAddressMode)(RwInt32)(u_native)param;

        RenderState.texAddressModeU[RenderState.activeTexUnit] = addressMode;
        RenderState.texAddressModeV[RenderState.activeTexUnit] = addressMode;
        break;
    }

    case rwRENDERSTATETEXTURERASTER:
    {
        RwRaster *texRaster = (RwRaster *)param;

        if (texRaster != NULL)
        {
            _rwGlRasterExt *rasExt;

            if (RenderState.texRaster[RenderState.activeTexUnit] == NULL)
            {
                emu_glEnable(GL_TEXTURE_2D);
            }

            rasExt = RASTEREXTFROMRASTER(texRaster);

            if (RenderState.texRaster[RenderState.activeTexUnit] != texRaster)
            {
                RenderState.texRaster[RenderState.activeTexUnit] = texRaster;

                _rwGLHandleBlend(texRaster);

                if (rasExt->tex)
                {
                    // PC: no texture database to tell a texture is in use (RwRaster::dbEntry)

                    RQWrapMode mode = (RenderState.texAddressModeU[RenderState.activeTexUnit] == rwTEXTUREADDRESSCLAMP)
                                          ? WM_Clamp
                                          : WM_Repeat;

                    rasExt->tex->Select(0);
                    rasExt->tex->SetWrap(mode, mode);
                }

                HandleTextureEnhancements(texRaster);
            }
        }
        else if (RenderState.texRaster[RenderState.activeTexUnit] != NULL)
        {
            emu_glDisable(GL_TEXTURE_2D);

            if (RenderState.lastTextureHadAlpha)
            {
                RenderState.lastTextureHadAlpha = FALSE;

                if (!RenderState.alphaBlendingOn)
                {
                    emu_glDisable(GL_BLEND);
                }
            }

            HandleAlphaTest();  // PC: on with vertex alpha (Android's was off without a texture)

            RenderState.texRaster[RenderState.activeTexUnit] = NULL;

            // the slot just cleared, not NULL: a constant argument makes HandleTextureEnhancements cheap enough to
            // inline here, which keeps it from inlining HandleForceZOff (the original does the opposite)
            HandleTextureEnhancements(RenderState.texRaster[RenderState.activeTexUnit]);
        }
        break;
    }

    case rwRENDERSTATEVERTEXALPHAENABLE:
        if ((RwBool)(RwInt32)(u_native)param)
        {
            if (!RenderState.alphaBlendingOn)
            {
                RenderState.alphaBlendingOn = TRUE;

                if (!RenderState.lastTextureHadAlpha)
                {
                    emu_glEnable(GL_BLEND);
                }

                HandleAlphaTest();

                _rwOpenGLIm2DSetVertexFuncs(RenderState.depthTestOn, RenderState.depthWriteOn, TRUE);
            }
        }
        else
        {
            if (RenderState.alphaBlendingOn)
            {
                emu_glColor4f(0.0f, 0.0f, 0.0f, 1.0f);

                RenderState.alphaBlendingOn = FALSE;

                if (!RenderState.lastTextureHadAlpha)
                {
                    emu_glDisable(GL_BLEND);
                }

                HandleAlphaTest();

                _rwOpenGLIm2DSetVertexFuncs(RenderState.depthTestOn, RenderState.depthWriteOn, FALSE);
            }
        }
        break;

    case rwRENDERSTATESRCBLEND:
    {
        RwBlendFunction blendFunc = (RwBlendFunction)(RwInt32)(u_native)param;

        if (blendFunc < rwBLENDZERO || blendFunc > rwBLENDSRCALPHASAT)
            return FALSE;
        if (SrcBlendModes[blendFunc] == (RQBlendFactor)-1)
            return FALSE;

        if (RenderState.srcBlend != blendFunc)
        {
            RenderState.srcBlend = blendFunc;
            EMU_QUEUE2(rqBlendFunc, unsigned int, SrcBlendModes[blendFunc], unsigned int,
                       DstBlendModes[RenderState.destBlend]);
        }
        break;
    }

    case rwRENDERSTATEDESTBLEND:
    {
        RwBlendFunction blendFunc = (RwBlendFunction)(RwInt32)(u_native)param;

        if (blendFunc < rwBLENDZERO || blendFunc > rwBLENDINVDESTALPHA)
            return FALSE;

        if (RenderState.destBlend != blendFunc)
        {
            RenderState.destBlend = blendFunc;
            EMU_QUEUE2(rqBlendFunc, unsigned int, SrcBlendModes[RenderState.srcBlend], unsigned int,
                       DstBlendModes[RenderState.destBlend]);
        }
        break;
    }

    case rwRENDERSTATEZWRITEENABLE:
        if (RenderState.depthWriteOn != (RwBool)(RwInt32)(u_native)param)
        {
            RenderState.depthWriteOn = (RwBool)(RwInt32)(u_native)param;
            EMU_QUEUE1(rqEnableDepthWrite, unsigned int, RenderState.depthWriteOn);

            _rwOpenGLIm2DSetVertexFuncs(RenderState.depthTestOn, RenderState.depthWriteOn, RenderState.alphaBlendingOn);
        }
        break;

    case rwRENDERSTATEZTESTENABLE:
        if (RenderState.depthTestOn != (RwBool)(RwInt32)(u_native)param)
        {
            RenderState.depthTestOn = (RwBool)(RwInt32)(u_native)param;

            if (param)
            {
                EMU_QUEUE1(rqDepthFunc, unsigned int, RDF_LEqual);
            }
            else
            {
                EMU_QUEUE1(rqDepthFunc, unsigned int, RDF_Always);
            }

            _rwOpenGLIm2DSetVertexFuncs(RenderState.depthTestOn, RenderState.depthWriteOn, RenderState.alphaBlendingOn);
        }
        break;

    case rwRENDERSTATETEXTUREFILTER:
    {
        RwTextureFilterMode filter = (RwTextureFilterMode)(RwInt32)(u_native)param;

        if (RenderState.texRaster[RenderState.activeTexUnit])
        {
            _rwGlRasterExt *rasExt = RASTEREXTFROMRASTER(RenderState.texRaster[RenderState.activeTexUnit]);

            if (rasExt->tex->HasMips() && rasExt->filterMode != filter)
            {
                // indexed by RwTextureFilterMode
                static RQMipMode filters[7] = {MM_None,          MM_None,         MM_None,        MM_NearestLinear,
                                               MM_NearestLinear, MM_LinearLinear, MM_LinearLinear};
                RwRasterFormat format =
                    (RwRasterFormat)RwRasterGetFormat(RenderState.texRaster[RenderState.activeTexUnit]);

                if (!(format & rwRASTERFORMATMIPMAP))
                {
                    if (filter == rwFILTERMIPNEAREST || filter == rwFILTERMIPLINEAR)
                        filter = rwFILTERNEAREST;
                    else if (filter == rwFILTERLINEARMIPNEAREST || filter == rwFILTERLINEARMIPLINEAR)
                        filter = rwFILTERLINEAR;
                }

                if (filter < rwFILTERNEAREST || filter > rwFILTERLINEARMIPLINEAR)
                    return FALSE;

                rasExt->tex->SetMipMode(filters[filter]);

                rasExt->filterMode = filter;
                RenderState.texFilterMode[RenderState.activeTexUnit] = filter;
            }
        }
        break;
    }

    case rwRENDERSTATETEXTUREPERSPECTIVE:
        return (param != NULL);

    case rwRENDERSTATECULLMODE:
    {
        const RwCullMode cParam = (RwCullMode)(RwInt32)(u_native)param;

        if (RenderState.cullMode != cParam)
        {
            RenderState.cullMode = cParam;
            EMU_QUEUE1(rqSetCull, unsigned int, cModes[cParam]);
        }
        break;
    }

    // PC: the stencil states, which PC's stencil shadows set (D3D9's D3DRS_STENCIL*); Android's kept them and sent
    // none to GL. They go to the render queue's stencil commands (rq/RenderQueue.h)
    case rwRENDERSTATESTENCILENABLE:
        if (RenderState.stencilOn != (RwBool)(RwInt32)(u_native)param)
        {
            RenderState.stencilOn = (RwBool)(RwInt32)(u_native)param;
            EMU_QUEUE1(rqEnableStencil, unsigned int, RenderState.stencilOn ? 1 : 0);
        }
        break;

    case rwRENDERSTATESTENCILFAIL:
    case rwRENDERSTATESTENCILZFAIL:
    case rwRENDERSTATESTENCILPASS:
    {
        const RwStencilOperation op = (RwStencilOperation)(RwInt32)(u_native)param;

        if (op < rwSTENCILOPERATIONKEEP || op > rwSTENCILOPERATIONDECR)
            return FALSE;
        RwStencilOperation *slot = state == rwRENDERSTATESTENCILFAIL    ? &RenderState.stencilFail
                                   : state == rwRENDERSTATESTENCILZFAIL ? &RenderState.stencilZFail
                                                                        : &RenderState.stencilZPass;
        if (*slot != op)
        {
            *slot = op;
            QueueStencil(rqStencilOp, RenderState.stencilFail - rwSTENCILOPERATIONKEEP + RSO_Keep,
                         RenderState.stencilZFail - rwSTENCILOPERATIONKEEP + RSO_Keep,
                         RenderState.stencilZPass - rwSTENCILOPERATIONKEEP + RSO_Keep);
        }
        break;
    }

    case rwRENDERSTATESTENCILFUNCTION:
    case rwRENDERSTATESTENCILFUNCTIONREF:
    case rwRENDERSTATESTENCILFUNCTIONMASK:
    {
        RwStencilFunction function = RenderState.stencilFunction;
        RwInt32 reference = RenderState.stencilReference;
        RwUInt32 mask = RenderState.stencilMask;

        if (state == rwRENDERSTATESTENCILFUNCTION)
        {
            function = (RwStencilFunction)(RwInt32)(u_native)param;
            if (function < rwSTENCILFUNCTIONNEVER || function > rwSTENCILFUNCTIONALWAYS)
                return FALSE;
        }
        else if (state == rwRENDERSTATESTENCILFUNCTIONREF)
            reference = (RwInt32)(u_native)param;
        else
            mask = (RwUInt32)(u_native)param;

        if (function != RenderState.stencilFunction || reference != RenderState.stencilReference ||
            mask != RenderState.stencilMask)
        {
            RenderState.stencilFunction = function;
            RenderState.stencilReference = reference;
            RenderState.stencilMask = mask;
            QueueStencil(rqStencilFunc, function - rwSTENCILFUNCTIONNEVER + RDF_Never, (unsigned int)reference, mask);
        }
        break;
    }

    case rwRENDERSTATESTENCILFUNCTIONWRITEMASK:
        if (RenderState.stencilWriteMask != (RwUInt32)(u_native)param)
        {
            RenderState.stencilWriteMask = (RwUInt32)(u_native)param;
            EMU_QUEUE1(rqStencilWriteMask, unsigned int, RenderState.stencilWriteMask);
        }
        break;

    case rwRENDERSTATESHADEMODE:
        break;

    // PC: D3D9's alpha test function and reference (Android's ignored them)
    case rwRENDERSTATEALPHATESTFUNCTION:
        if (RenderState.alphaTestFunction != (RwAlphaTestFunction)(RwInt32)(u_native)param)
        {
            RenderState.alphaTestFunction = (RwAlphaTestFunction)(RwInt32)(u_native)param;
            HandleAlphaTestRef();
            HandleAlphaTest();
        }
        break;

    case rwRENDERSTATEALPHATESTFUNCTIONREF:
        RenderState.alphaTestRef = (RwUInt32)(u_native)param;
        HandleAlphaTestRef();
        break;

    default:
        return FALSE;
    }

    return TRUE;
}

RwBool _rwOpenGLGetRenderState(RwRenderState state, void *param)
{
    switch (state)
    {
    case rwRENDERSTATEFOGENABLE:
        *(RwBool *)param = RenderState.fogOn;
        break;

    case rwRENDERSTATEFOGCOLOR:
        *(RwRGBA *)param = RenderState.fogColor;
        break;

    case rwRENDERSTATEFOGTYPE:
        *(RwFogType *)param = RenderState.fogType;
        break;

    case rwRENDERSTATETEXTUREADDRESS:
        if (RenderState.texAddressModeU[RenderState.activeTexUnit] ==
            RenderState.texAddressModeV[RenderState.activeTexUnit])
        {
            *(RwTextureAddressMode *)param = RenderState.texAddressModeU[RenderState.activeTexUnit];
        }
        else
        {
            *(RwTextureAddressMode *)param = rwTEXTUREADDRESSNATEXTUREADDRESS;
        }
        break;

    case rwRENDERSTATETEXTURERASTER:
        *(RwRaster **)param = RenderState.texRaster[RenderState.activeTexUnit];
        break;

    case rwRENDERSTATESHADEMODE:
        *(RwShadeMode *)param = RenderState.shadeMode;
        break;

    case rwRENDERSTATEVERTEXALPHAENABLE:
        *(RwBool *)param = RenderState.alphaBlendingOn;
        break;

    case rwRENDERSTATESRCBLEND:
        *(RwBlendFunction *)param = RenderState.srcBlend;
        break;

    case rwRENDERSTATEDESTBLEND:
        *(RwBlendFunction *)param = RenderState.destBlend;
        break;

    case rwRENDERSTATEZWRITEENABLE:
        *(RwBool *)param = RenderState.depthWriteOn;
        break;

    case rwRENDERSTATEZTESTENABLE:
        *(RwBool *)param = RenderState.depthTestOn;
        break;

    case rwRENDERSTATETEXTUREFILTER:
        *(RwTextureFilterMode *)param = RenderState.texFilterMode[RenderState.activeTexUnit];
        break;

    case rwRENDERSTATETEXTUREPERSPECTIVE:
        *(RwBool *)param = TRUE;
        break;

    case rwRENDERSTATECULLMODE:
        *(RwCullMode *)param = RenderState.cullMode;
        break;

    // PC: the stencil states (PC's stencil shadows)
    case rwRENDERSTATESTENCILENABLE:
        *(RwBool *)param = RenderState.stencilOn;
        break;

    case rwRENDERSTATESTENCILFAIL:
        *(RwStencilOperation *)param = RenderState.stencilFail;
        break;

    case rwRENDERSTATESTENCILZFAIL:
        *(RwStencilOperation *)param = RenderState.stencilZFail;
        break;

    case rwRENDERSTATESTENCILPASS:
        *(RwStencilOperation *)param = RenderState.stencilZPass;
        break;

    case rwRENDERSTATESTENCILFUNCTION:
        *(RwStencilFunction *)param = RenderState.stencilFunction;
        break;

    case rwRENDERSTATESTENCILFUNCTIONREF:
        *(RwInt32 *)param = RenderState.stencilReference;
        break;

    case rwRENDERSTATESTENCILFUNCTIONMASK:
        *(RwUInt32 *)param = RenderState.stencilMask;
        break;

    case rwRENDERSTATESTENCILFUNCTIONWRITEMASK:
        *(RwUInt32 *)param = RenderState.stencilWriteMask;
        break;

    // PC: D3D9's alpha test function and reference
    case rwRENDERSTATEALPHATESTFUNCTION:
        *(RwAlphaTestFunction *)param = RenderState.alphaTestFunction;
        break;

    case rwRENDERSTATEALPHATESTFUNCTIONREF:
        *(RwUInt32 *)param = RenderState.alphaTestRef;
        break;

    default:
        return FALSE;
    }

    return TRUE;
}

void _rwOpenGLSetInitialRenderState()
{
    RwUInt8 idx;

    RenderState.depthTestOn = TRUE;
    RenderState.depthWriteOn = TRUE;
    RenderState.srcBlend = rwBLENDSRCALPHA;
    RenderState.destBlend = rwBLENDINVSRCALPHA;
    RenderState.alphaBlendingOn = FALSE;

    RenderState.texRaster = (RwRaster **)RwDriverMalloc(sizeof(RwRaster *));
    RenderState.texFilterMode = (RwTextureFilterMode *)RwDriverMalloc(sizeof(RwTextureFilterMode));
    RenderState.texAddressModeU = (RwTextureAddressMode *)RwDriverMalloc(sizeof(RwTextureAddressMode));
    RenderState.texAddressModeV = (RwTextureAddressMode *)RwDriverMalloc(sizeof(RwTextureAddressMode));

    // one texture unit (_rwOpenGLSetActiveTextureUnit always selects unit 0)
    for (idx = 0; idx < 1; idx++)
    {
        RenderState.texRaster[idx] = NULL;
        RenderState.texAddressModeU[idx] = rwTEXTUREADDRESSWRAP;
        RenderState.texAddressModeV[idx] = rwTEXTUREADDRESSWRAP;
        RenderState.texFilterMode[idx] = rwFILTERLINEAR;
    }

    RenderState.activeTexUnit = 0;
    RenderState.lastTextureHadAlpha = FALSE;
    RenderState.shadeMode = rwSHADEMODEGOURAUD;

    RenderState.stencilOn = FALSE;
    RenderState.stencilFunction = rwSTENCILFUNCTIONALWAYS;
    RenderState.stencilReference = 0;
    // PC: D3D9's (and GL's) masks, all ones; Android's 1 was never sent
    RenderState.stencilMask = 0xffffffff;
    RenderState.stencilWriteMask = 0xffffffff;
    RenderState.stencilFail = rwSTENCILOPERATIONKEEP;
    RenderState.stencilZFail = rwSTENCILOPERATIONKEEP;
    RenderState.stencilZPass = rwSTENCILOPERATIONKEEP;
    RenderState.stencilClearVal = 0;
    RenderState.colorWriteMask = 0xf;

    RenderState.fogStart = -1.0f;
    RenderState.fogEnd = -1.0f;
    RenderState.fogType = rwFOGTYPELINEAR;

    // PC: D3D9's start (_rwD3D9RenderStateOpen: D3DCMP_GREATER, reference 0)
    RenderState.alphaTestFunction = rwALPHATESTFUNCTIONGREATER;
    RenderState.alphaTestRef = 0;
    HandleAlphaTestRef();

    emu_glClearColor(0.0f, 0.0f, 0.0f, 1.0f);

    emu_glEnable(GL_DEPTH_TEST);
    EMU_QUEUE1(rqEnableDepthWrite, unsigned int, 1);
    EMU_QUEUE1(rqDepthFunc, unsigned int, RDF_LEqual);

    EMU_QUEUE2(rqBlendFunc, unsigned int, RBF_SrcAlpha, unsigned int, RBF_InvSrcAlpha);
    EMU_QUEUE1(rqEnableBlend, unsigned int, 0);

    emu_glDisable(GL_ALPHA_TEST);

    {
        RwInt32 i;
        GLfloat zerocol[4] = {0.0f, 0.0f, 0.0f, 1.0f};

        emu_glLightModelfv(GL_LIGHT_MODEL_AMBIENT, zerocol);

        // the emulator's eight lights
        for (i = 0; i < 8; i++)
        {
            emu_glLightfv(GL_LIGHT0 + i, GL_AMBIENT, zerocol);
            emu_glLightfv(GL_LIGHT0 + i, GL_DIFFUSE, zerocol);
            emu_glLightfv(GL_LIGHT0 + i, GL_SPECULAR, zerocol);
            emu_glDisable(GL_LIGHT0 + i);
        }

        emu_glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, zerocol);
        emu_glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, zerocol);
        emu_glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, zerocol);
    }

    emu_glDisable(GL_LIGHTING);

    RenderState.cullMode = rwCULLMODECULLBACK;
    EMU_QUEUE1(rqSetCull, unsigned int, cModes[RenderState.cullMode]);

    emu_glMatrixMode(GL_PROJECTION);
    emu_glLoadIdentity();

    emu_glMatrixMode(EMU_MATRIXMODE_VIEW);
    emu_glLoadIdentity();

    emu_glMatrixMode(GL_MODELVIEW);
    emu_glLoadIdentity();
}

void RwOpenGLSetStencilClear(RwUInt32 stencilValue)
{
    if (RenderState.stencilClearVal != stencilValue)
    {
        RenderState.stencilClearVal = stencilValue;
        emu_glClearStencil(stencilValue);
    }
}

RwUInt32 RwOpenGLGetStencilClear()
{
    return RenderState.stencilClearVal;
}

// #5749: the depth test's function, D3D9's D3DRS_ZFUNC (render_null.cpp's RwD3D9SetRenderState): a D3DCMPFUNC, which is
// RQDepthFunc's order from 1. Renderer.cpp's translucent edges set D3DCMP_LESS for their draws and D3DCMP_LESSEQUAL,
// RenderWare's, back. With the test off it's kept for when it's on again (rwRENDERSTATEZTESTENABLE sets LEqual)
void RwOpenGLSetDepthFunction(RwUInt32 d3dCmpFunc)
{
    if (d3dCmpFunc >= 1 && d3dCmpFunc <= 8 && RenderState.depthTestOn)
        EMU_QUEUE1(rqDepthFunc, unsigned int, (RQDepthFunc)(d3dCmpFunc - 1));
}

// #5749: alpha to coverage (render_null.cpp's RwD3D9SetRenderState, NVIDIA's D3D9 switch for it): the render queue's
// backends turn it on only where the target has more than one sample
void RwOpenGLSetAlphaToCoverage(RwBool on)
{
    EMU_QUEUE1(rqAlphaToCoverage, unsigned int, on ? 1u : 0u);
}

// PC (GTA_FIXES): the channels draws write, D3D9's D3DRS_COLORWRITEENABLE (render_null.cpp's RwD3D9SetRenderState):
// the moon's phases write only alpha (clouds.cpp)
void RwOpenGLSetColorWriteMask(RwUInt32 mask)
{
    mask &= 0xf;
    if (RenderState.colorWriteMask != mask)
    {
        RenderState.colorWriteMask = mask;
        EMU_QUEUE1(rqColorWriteMask, unsigned int, mask);
    }
}
