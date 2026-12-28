#include "RQES2.h"

GLenum GLFactorFromRQFactor(RQBlendFactor factor)
{
    switch (factor)
    {
    case RBF_Zero:
        return GL_ZERO;
    case RBF_One:
        return GL_ONE;
    case RBF_SrcColor:
        return GL_SRC_COLOR;
    case RBF_InvSrcColor:
        return GL_ONE_MINUS_SRC_COLOR;
    case RBF_SrcAlpha:
        return GL_SRC_ALPHA;
    case RBF_InvSrcAlpha:
        return GL_ONE_MINUS_SRC_ALPHA;
    case RBF_DstAlpha:
        return GL_DST_ALPHA;
    case RBF_InvDstAlpha:
        return GL_ONE_MINUS_DST_ALPHA;
    case RBF_DstColor:
        return GL_DST_COLOR;
    case RBF_InvDstColor:
        return GL_ONE_MINUS_DST_COLOR;
    }
    return GL_ZERO;
}

GLenum GLDepthFuncFromRQ(RQDepthFunc func)
{
    switch (func)
    {
    case RDF_Never:
        return GL_NEVER;
    case RDF_Less:
        return GL_LESS;
    case RDF_Equal:
        return GL_EQUAL;
    case RDF_LEqual:
        return GL_LEQUAL;
    case RDF_Greater:
        return GL_GREATER;
    case RDF_NEqual:
        return GL_NOTEQUAL;
    case RDF_GEqual:
        return GL_GEQUAL;
    case RDF_Always:
        return GL_ALWAYS;
    }
    return GL_ALWAYS;
}

GLenum GLWOFromRQ(RQWindingOrder order)
{
    switch (order)
    {
    case WO_CCW:
        return GL_CCW;
    case WO_CW:
        return GL_CW;
    }
    return GL_CCW;
}

void RQ_Command_rqSetWindingOrder(char *&qData)
{
    const GLenum glOrder = GLWOFromRQ((RQWindingOrder)RQ_PopFromQueue<unsigned int>(qData));
    glFrontFace(glOrder);
}

void RQ_Command_rqEnableBlend(char *&qData)
{
    if (RQ_PopFromQueue<unsigned int>(qData))
        glEnable(GL_BLEND);
    else
        glDisable(GL_BLEND);
}

void RQ_Command_rqEnableDepthRead(char *&qData)
{
    if (RQ_PopFromQueue<unsigned int>(qData))
        glEnable(GL_DEPTH_TEST);
    else
        glDisable(GL_DEPTH_TEST);
}

void RQ_Command_rqEnableDepthWrite(char *&qData)
{
    if (RQ_PopFromQueue<unsigned int>(qData))
        glDepthMask(GL_TRUE);
    else
        glDepthMask(GL_FALSE);
}

void RQ_Command_rqSetZBias(char *&qData)
{
    if (RQ_PopFromQueue<unsigned int>(qData))
        glEnable(GL_POLYGON_OFFSET_FILL);
    else
        glDisable(GL_POLYGON_OFFSET_FILL);
}

void RQ_Command_rqBlendFunc(char *&qData)
{
    const GLenum srcFactor = GLFactorFromRQFactor((RQBlendFactor)RQ_PopFromQueue<unsigned int>(qData));
    const GLenum dstFactor = GLFactorFromRQFactor((RQBlendFactor)RQ_PopFromQueue<unsigned int>(qData));
    // the multiplicative blend (zero, 1 - source colour) blends alpha with (one, one) instead
    if (srcFactor == GL_ZERO && dstFactor == GL_ONE_MINUS_SRC_COLOR)
        glBlendFuncSeparate(GL_ZERO, GL_ONE_MINUS_SRC_COLOR, GL_ONE, GL_ONE);
    else
        glBlendFunc(srcFactor, dstFactor);
}

void RQ_Command_rqDepthFunc(char *&qData)
{
    const GLenum func = GLDepthFuncFromRQ((RQDepthFunc)RQ_PopFromQueue<unsigned int>(qData));
    glDepthFunc(func);
}

// PC: the stencil test (rqEnableStencil ... rqStencilWriteMask), for PC's stencil shadows

GLenum GLStencilOpFromRQ(RQStencilOp op)
{
    switch (op)
    {
    case RSO_Keep:
        return GL_KEEP;
    case RSO_Zero:
        return GL_ZERO;
    case RSO_Replace:
        return GL_REPLACE;
    case RSO_IncrSat:
        return GL_INCR;
    case RSO_DecrSat:
        return GL_DECR;
    case RSO_Invert:
        return GL_INVERT;
    case RSO_Incr:
        return GL_INCR_WRAP;
    case RSO_Decr:
        return GL_DECR_WRAP;
    }
    return GL_KEEP;
}

void RQ_Command_rqEnableStencil(char *&qData)
{
    if (RQ_PopFromQueue<unsigned int>(qData))
        glEnable(GL_STENCIL_TEST);
    else
        glDisable(GL_STENCIL_TEST);
}

void RQ_Command_rqStencilFunc(char *&qData)
{
    // the comparisons are the depth test's; both compare the masked reference with the masked stencil value
    const GLenum func = GLDepthFuncFromRQ((RQDepthFunc)RQ_PopFromQueue<unsigned int>(qData));
    const GLint ref = (GLint)RQ_PopFromQueue<unsigned int>(qData);
    const GLuint mask = RQ_PopFromQueue<unsigned int>(qData);
    glStencilFunc(func, ref, mask);
}

void RQ_Command_rqStencilOp(char *&qData)
{
    const GLenum fail = GLStencilOpFromRQ((RQStencilOp)RQ_PopFromQueue<unsigned int>(qData));
    const GLenum zFail = GLStencilOpFromRQ((RQStencilOp)RQ_PopFromQueue<unsigned int>(qData));
    const GLenum zPass = GLStencilOpFromRQ((RQStencilOp)RQ_PopFromQueue<unsigned int>(qData));
    glStencilOp(fail, zFail, zPass);
}

void RQ_Command_rqStencilWriteMask(char *&qData) { glStencilMask(RQ_PopFromQueue<unsigned int>(qData)); }

// PC: the channels draws write (RenderQueue.h's rqColorWriteMask: red 1, green 2, blue 4, alpha 8)
void RQ_Command_rqColorWriteMask(char *&qData)
{
    const unsigned int mask = RQ_PopFromQueue<unsigned int>(qData);
    glColorMask((mask & 1) != 0, (mask & 2) != 0, (mask & 4) != 0, (mask & 8) != 0);
}

// #5749: alpha to coverage (RenderQueue.h's rqAlphaToCoverage): GL ES 2's own, with the multisampled back buffer
void RQ_Command_rqAlphaToCoverage(char *&qData)
{
    if (RQ_PopFromQueue<unsigned int>(qData))
        glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    else
        glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
}

bool cullEnabled;
RQCullMode curMode;
bool cullDisabled;

// Face culling is on while the mode isn't RCM_None and rqDisableCull hasn't turned it off (RQRenderTarget::Select
// does for square targets); the mode is kept so culling comes back when it's allowed again
void es2SetCull(RQCullMode mode)
{
    if (cullEnabled != (mode != RCM_None && !cullDisabled))
    {
        if (cullEnabled)
        {
            glDisable(GL_CULL_FACE);
            cullEnabled = false;
        }
        else
        {
            glEnable(GL_CULL_FACE);
            cullEnabled = true;
        }
    }
    if (cullEnabled)
    {
        switch (mode)
        {
        case RCM_Front:
            glCullFace(GL_FRONT);
            break;
        case RCM_Back:
            glCullFace(GL_BACK);
            break;
        case RCM_All:
            glCullFace(GL_FRONT_AND_BACK);
            break;
        }
    }
    curMode = mode;
}

void RQ_Command_rqSetCull(char *&qData)
{
    const RQCullMode mode = (RQCullMode)RQ_PopFromQueue<unsigned int>(qData);
    es2SetCull(mode);
}

void RQ_Command_rqDisableCull(char *&qData)
{
    const bool doDisable = RQ_PopFromQueue<unsigned int>(qData) != 0;
    if (cullDisabled == doDisable)
        return;
    cullDisabled = doDisable;
    if (curMode != RCM_None)
        es2SetCull(curMode);
}

void RQ_Command_rqSetAlphaTest(char *&qData)
{
    const RQDepthFunc func = (RQDepthFunc)RQ_PopFromQueue<unsigned int>(qData);
    const float val = RQ_PopFromQueue<float>(qData);

    if (!GLAD_GL_QCOM_alpha_test || !glAlphaFuncQCOM)
        return;

    GLenum glFunc = GLDepthFuncFromRQ(func);

    // GL_NEVER stands for no alpha test (Qualcomm's extension; the ES2 shaders do theirs in the shader)
    static GLenum curFunc = GL_NEVER;
    static float curVal = -1.0f;

    if (glFunc != curFunc || (glFunc != GL_NEVER && curVal != val))
    {
        if (glFunc == GL_NEVER)
        {
            glDisable(GL_ALPHA_TEST_QCOM);
            curVal = -1.0f;
        }
        else
        {
            glEnable(GL_ALPHA_TEST_QCOM);
            glAlphaFuncQCOM(glFunc, val);
            curVal = val;
        }
        curFunc = glFunc;
    }
}
