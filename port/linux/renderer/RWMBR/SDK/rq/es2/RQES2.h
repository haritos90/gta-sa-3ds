// Partial: declarations are added as decompiled units need them.
#pragma once

// #5726: the generated loader owns the GL types, entry points and context capabilities.
#include "../../../../../platform/gl_loader.h"
#include "../RenderQueue.h"

// defined in RQES2Texture.cpp
void ES2InitTextures();

// defined in RQES2Texture.cpp
void ES2BindActiveTextures();

// defined in ../RenderQueue.cpp (PC: was RQES2Misc.cpp)
extern int RQMaxBones;

#include "../RQMatrix.h"
#include "../RQShader.h"
#include "../RQVector.h"

struct ES2RQShaderBinding
{
    GLint uniformID;
    bool isDirty;

    void Setup(GLuint forProgramID, const char *name);
    ES2RQShaderBinding()
        : uniformID(-2),
          isDirty(true)
    {
    }
};

struct ES2VectorBinding : public ES2RQShaderBinding
{
    RQVector value;
    unsigned int numVals;

    ES2VectorBinding()
        : value(1.0f, 1.0f, 1.0f, 1.0f),
          numVals(4)
    {
    }
    void Set1(float val)
    {
        numVals = 1;
        if (value.x != val)
        {
            value.x = val;
            isDirty = true;
        }
    }
    void Set2(const float *val)
    {
        numVals = 2;
        if (val[0] != value.x || val[1] != value.y)
        {
            value.x = val[0];
            value.y = val[1];
            isDirty = true;
        }
    }
    void Set3(const float *val)
    {
        numVals = 3;
        if (val[0] != value.x || val[1] != value.y || val[2] != value.z)
        {
            value.x = val[0];
            value.y = val[1];
            value.z = val[2];
            isDirty = true;
        }
    }
    void Set4(const RQVector *val)
    {
        numVals = 4;
        if (*val != value)
        {
            value = *val;
            isDirty = true;
        }
    }
    void Apply(unsigned int id)
    {
        if (isDirty && uniformID != -1)
        {
            switch (numVals)
            {
            case 1:
            {
                const unsigned int send = RQCT_Float;
                renderQueue->QueueData(&send, sizeof(send));
                renderQueue->QueueData(&id, sizeof(id));
                renderQueue->QueueDataAligned(&value, sizeof(float));
                break;
            }
            case 2:
            {
                const unsigned int send = RQCT_Vec2;
                renderQueue->QueueData(&send, sizeof(send));
                renderQueue->QueueData(&id, sizeof(id));
                renderQueue->QueueDataAligned(&value, sizeof(float) * 2);
                break;
            }
            case 3:
            {
                const unsigned int send = RQCT_Vec3;
                renderQueue->QueueData(&send, sizeof(send));
                renderQueue->QueueData(&id, sizeof(id));
                renderQueue->QueueDataAligned(&value, sizeof(float) * 3);
                break;
            }
            case 4:
            {
                const unsigned int send = RQCT_Vec4;
                renderQueue->QueueData(&send, sizeof(send));
                renderQueue->QueueData(&id, sizeof(id));
                renderQueue->QueueDataAligned(&value, sizeof(float) * 4);
                break;
            }
            }
            isDirty = false;
        }
    }
};

struct ES2AttributeVectorBinding
{
    bool isDirty;
    RQVector value;

    ES2AttributeVectorBinding()
        : isDirty(true),
          value(1.0f, 1.0f, 1.0f, 1.0f)
    {
    }
    void Set(const RQVector *val)
    {
        value = *val;
        isDirty = true;
    }
    void Apply(unsigned int id)
    {
        if (isDirty)
        {
            {
                const unsigned int send = RQCT_Attribute;
                renderQueue->QueueData(&send, sizeof(send));
            }
            renderQueue->QueueData(&id, sizeof(id));
            renderQueue->QueueDataAligned(&value, sizeof(value));
            isDirty = false;
        }
    }
};

struct ES2MatrixBinding : public ES2RQShaderBinding
{
    RQMatrix value;

    ES2MatrixBinding()
        : value(1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f)
    {
    }
    void Set(const RQMatrix *val)
    {
        if (*val != value)
        {
            value = *val;
            isDirty = true;
        }
    }
    void Apply44(unsigned int id)
    {
        if (isDirty && uniformID != -1)
        {
            {
                const unsigned int send = RQCT_Mat44;
                renderQueue->QueueData(&send, sizeof(send));
            }
            renderQueue->QueueData(&id, sizeof(id));
            renderQueue->QueueDataAligned(value.arr, sizeof(value.arr));
            isDirty = false;
        }
    }
    void Apply33(unsigned int id)
    {
        if (isDirty && uniformID != -1)
        {
            {
                const unsigned int send = RQCT_Mat33;
                renderQueue->QueueData(&send, sizeof(send));
            }
            renderQueue->QueueData(&id, sizeof(id));
            renderQueue->QueueDataAligned(value.arr, sizeof(value.arr));
            isDirty = false;
        }
    }
};

class ES2Shader : public RQShader
{
public:
    ES2VectorBinding vBindings[SCV_MAX];
    ES2MatrixBinding mBindings[SCM_MAX];
    static ES2AttributeVectorBinding aBindings[1];
    GLint bonesLocation;
    GLuint pixelShader;
    bool ownsPixelShader;
    GLuint vertexShader;
    bool ownsVertexShader;
    GLuint fullProgram;
    GLuint flags;
    static ES2Shader *activeShader;

    bool CheckCompile(GLuint shader, GLuint shaderType, const char *source);
    void InitializeAfterCompile();
    ES2Shader()
        : bonesLocation(-1),
          pixelShader(0),
          vertexShader(0),
          fullProgram(0)
    {
    }
    virtual ~ES2Shader();
    bool Build(const char *pCode, const char *vCode);
    virtual void SetVectorConstant(RQShaderVectorConstantID id, const float *val, int numVals);
    virtual void SetMatrixConstant(RQShaderMatrixConstantID id, const float *val);
    virtual void SetBonesConstant(int boneCount, const float *val);
    virtual void SetColorAttribute(const float *val);
    virtual void Select();
    void SetActive();
};
