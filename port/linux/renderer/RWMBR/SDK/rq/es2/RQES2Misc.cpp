#include <stdlib.h>
#include <string.h>
#include "RQES2.h"
#include "../../../../OSWrapper/OS_BASE/OS/OSSystem.h"
#include "../../../../glue/renderer_glue.h"  // PC: Render Scale (#5816)

const char *rqVendor;
const char *rqRenderer;

void RQ_Command_rqInit(char *&qData)
{
    glGetError();
    glFrontFace(GL_CCW);

    const char *glVendor = (const char *)glGetString(GL_VENDOR);
    rqVendor = strdup(glVendor);

    const char *glRenderer = (const char *)glGetString(GL_RENDERER);
    rqRenderer = strdup(glRenderer);


    // PC: a desktop GPU's caps (docs/linux-port.md's Android differences, item 9): none of Android's Adreno 320,
    // Mali, slow-GPU or low-memory branches, and the 24-bit depth, packed depth-stencil and RGBA8 render targets that
    // GL ES 3.0 has in its core (the port's back buffer needs 3.0's glBlitFramebuffer anyway), as D3D9's PC device
    // has a D24S8 depth buffer and 32-bit render targets. The extensions are still read for the texture formats
    RQCaps[RQC_Depth24] = true;
    RQCaps[RQC_PackedDepthStencil] = true;

    if (GLAD_GL_NV_depth_nonlinear)
        RQCaps[RQC_NonLinearZ] = true;

    if (GLAD_GL_EXT_texture_compression_dxt1 || GLAD_GL_EXT_texture_compression_s3tc)
        RQCaps[RQC_DXT] = true;

    if (GLAD_GL_AMD_compressed_ATC_texture)
        RQCaps[RQC_ATC] = true;

    if (GLAD_GL_IMG_texture_compression_pvrtc)
        RQCaps[RQC_PVR] = true;

    RQCaps[RQC_RenderRGBA8] = true;

    if (GLAD_GL_EXT_texture_filter_anisotropic)
        RQCaps[RQC_Aniso] = true;

    RQCaps[RQC_VertexState] = false;

    GLint maxUniforms = 128;
    glGetIntegerv(GL_MAX_VERTEX_UNIFORM_VECTORS, &maxUniforms);
    // PC: 48 vectors kept for the rest (Android's 32): the shaders have up to 7 directional lights (#4602)
    RQMaxBones = (maxUniforms - 48) / 3;
    if (RQMaxBones > 128)
        RQMaxBones = 128;

    glPolygonOffset(-0.15625f, -0.015625f);

    ES2InitTextures();
}

void RQ_Command_rqShutdown(char *&qData)
{
    free((void *)rqVendor);
    free((void *)rqRenderer);
}

const char *RQGetVendor()
{
    return rqVendor;
}

const char *RQGetRenderer()
{
    return rqRenderer;
}

void RQ_Command_rqReadPixels(char *&qData)
{
    unsigned int x = RQ_PopFromQueue<unsigned int>(qData);
    unsigned int y = RQ_PopFromQueue<unsigned int>(qData);
    unsigned int width = RQ_PopFromQueue<unsigned int>(qData);
    unsigned int height = RQ_PopFromQueue<unsigned int>(qData);
    void *dst = RQ_PopFromQueue<void *>(qData);
    // PC: through the glue (glue/rwmbr_gl.cpp), which reads a multisampled back buffer resolved (PC's Antialiasing)
    void PortRendererReadPixels(int x, int y, int width, int height, void *pixels);
    PortRendererReadPixels(x, y, width, height, dst);
}

void RQ_Command_rqSwapBuffers(char *&qData)
{
    OS_ScreenSwapBuffers();
}

// PC: Render Scale (#5816): the scene drawn at the scale from here, and filtered into the video mode's back buffer at
// rqSceneEnd (glue/rwmbr_gl.cpp)
void RQ_Command_rqSceneBegin(char *&qData)
{
    float scale = RQ_PopFromQueue<float>(qData);
    PortRendererSceneBegin(scale);
}

void RQ_Command_rqSceneEnd(char *&qData) { PortRendererSceneEnd(); }

// PC: F12's screenshot (#5829): the back buffer through the swap's pass, read (glue/rwmbr_gl.cpp)
void RQ_Command_rqScreenshot(char *&qData) { PortRendererScreenshot(); }

void RQ_Command_rqDebugMarker(char *&qData)
{
    glHint(GL_GENERATE_MIPMAP_HINT, GL_DONT_CARE);
}
