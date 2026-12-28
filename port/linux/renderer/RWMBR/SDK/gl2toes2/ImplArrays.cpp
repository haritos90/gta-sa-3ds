#include "../rq/RQBuffer.h"
#include "../rq/RQEnums.h"
#include "emuinternal.h"
#include "emushader.h"
#include "stubbedgl.h"
#include <stdlib.h>
#include <string.h>

#define GL_UNSIGNED_INT 0x1405
#define GL_LINE_LOOP 0x0002
#define GL_QUADS 0x0007

// defined in rq/RQDraw.cpp (no header of its own is known)
void RQDrawIndexed(RQShader *withShader, RQDrawMode mode, unsigned int count,
                   void *indexOffset);
void RQDrawNonIndexed(RQShader *withShader, RQDrawMode mode,
                      unsigned int offset, unsigned int count);

struct ArrayState;

// GPU buffers created 16 at a time and handed out one vertex and one index
// buffer per SharedGPUResource; all 16 are deleted once every handed-out one is
// released
struct PreallocatedBuffers {
  RQIndexBuffer *indexBuffers[16];
  RQVertexBuffer *vertexBuffers[16];
  int curVHandout;
  int curIHandout;
  int numDeallocated;

  PreallocatedBuffers() {
    for (unsigned int i = 0; i < 16; i++) {
      indexBuffers[i] = RQIndexBuffer::Create(IBF_16bit, nullptr, 0);
      vertexBuffers[i] = RQVertexBuffer::Create(nullptr, 0);
    }
    curVHandout = 0;
    curIHandout = 0;
    numDeallocated = 0;
  }

  RQVertexBuffer *VAllocate() { return vertexBuffers[curVHandout++]; }

  RQIndexBuffer *IAllocate() { return indexBuffers[curIHandout++]; }

  bool Full() { return curVHandout == 16 || curIHandout == 16; }

  bool Deallocate() {
    numDeallocated++;
    if (numDeallocated == curVHandout) {
      for (unsigned int i = 0; i < 16; i++) {
        if (indexBuffers[i]) {
          RQIndexBuffer::Delete(indexBuffers[i]);
          indexBuffers[i] = nullptr;
        }
        if (vertexBuffers[i]) {
          RQVertexBuffer::Delete(vertexBuffers[i]);
          vertexBuffers[i] = nullptr;
        }
      }
      return true;
    }
    return false;
  }

  bool ForceDeallocate(RQIndexBuffer *iBuffer, RQVertexBuffer *vBuffer) {
    if (Deallocate())
      return true;
    for (unsigned int i = 0; i < 16; i++) {
      if (indexBuffers[i] == iBuffer) {
        RQIndexBuffer::Delete(iBuffer);
        indexBuffers[i] = nullptr;
      }
      if (vertexBuffers[i] == vBuffer) {
        RQVertexBuffer::Delete(vBuffer);
        vertexBuffers[i] = nullptr;
      }
    }
    return false;
  }
};

PreallocatedBuffers *curPreallocSource;

// One vertex and one index buffer that several stored arrays share (while
// emu_ArraysShareResource is on): the arrays are chained from firstArray until
// Construct uploads them all, each at its own offset
struct SharedGPUResource {
  int referenceCount;
  PreallocatedBuffers *bufferSource;
  RQVertexBuffer *vertexGPU;
  RQIndexBuffer *indexGPU;
  ArrayState *firstArray;

  SharedGPUResource() {
    if (!curPreallocSource)
      curPreallocSource = new PreallocatedBuffers();
    bufferSource = curPreallocSource;
    vertexGPU = bufferSource->VAllocate();
    indexGPU = bufferSource->IAllocate();
    if (bufferSource->Full())
      curPreallocSource = nullptr;
  }

  void DecRefCount() {
    referenceCount--;
    if (referenceCount == 0) {
      bool result = bufferSource->ForceDeallocate(indexGPU, vertexGPU);
      if (result) {
        delete bufferSource;
        if (bufferSource == curPreallocSource)
          curPreallocSource = nullptr;
      }
      delete this;
    }
  }

  void Construct();
  int GetCurrentSize();
};

SharedGPUResource *curGPUResource;

struct ArrayState {
  void *indexPtr;
  GLenum indexType;
  GLuint indexCount;
  GLuint indexSize;
  void *vertexPtr;
  GLuint vertexBuffSize;
  GLuint vertexCount;
  GLuint vertexStride;
  GLboolean isCopy;
  SharedGPUResource *GPUresource;
  ArrayState *nextGPUArray;
  u_native indexGPUOffset;
  RQVertexBufferDescription desc;
  RQVertexState *state;

  ArrayState() { Reset(); }
  ~ArrayState();
  ArrayState(const ArrayState &other, GLboolean isCPU, GLboolean claimCPUPtr);
  void Reset() { memset((void *)this, 0, sizeof(ArrayState)); }
  bool SetupVertexState(ArrayState *indexRef, bool separateIndices);
  void SetupDrawState();
  void Draw(GLenum mode);
  void DrawWithIndex(ArrayState *indexRef, GLenum mode, GLuint indexOffset,
                     GLuint withIndexCount);
};

ArrayState staticState;

RQDrawMode GLDrawModeToRQ(GLenum mode) {
  switch (mode) {
  case GL_LINES:
    return RDM_Lines;
  case GL_LINE_STRIP:
    return RDM_LineStrip;
  case GL_TRIANGLE_STRIP:
    return RDM_TriStrip;
  case GL_TRIANGLE_FAN:
    return RDM_TriFan;
  case GL_QUADS:
    return RDM_Quads;
  }
  return RDM_Tris;
}

void emu_ArraysProcessQueue(GLboolean flush) {}

int SharedGPUResource::GetCurrentSize() {
  int totalVertexDataSize = 0;
  int totalIndexCount = 0;
  ArrayState *curArray = firstArray;
  while (curArray) {
    totalVertexDataSize += (curArray->vertexBuffSize + 15) & ~15;
    totalIndexCount += curArray->indexCount;
    curArray = curArray->nextGPUArray;
  }
  return totalVertexDataSize + totalIndexCount * sizeof(GLushort);
}

void SharedGPUResource::Construct() {
  ArrayState *baseArray = firstArray;
  ArrayState *curArray = baseArray;

  int totalVertexDataSize = 0;
  int totalIndexCount = 0;
  while (curArray) {
    totalVertexDataSize += (curArray->vertexBuffSize + 15) & ~15;
    totalIndexCount += curArray->indexCount;
    curArray = curArray->nextGPUArray;
  }

  // each array's vertices 16-byte aligned, the index count rounded up to an
  // even one; filled from the end
  char *vertexToCreate = (char *)malloc(totalVertexDataSize);
  GLushort *indexToCreate =
      (GLushort *)malloc((totalIndexCount + (totalIndexCount & 1)) * 2);

  int curVertexSize = totalVertexDataSize;
  int curIndexSize = totalIndexCount;
  curArray = baseArray;
  while (curArray) {
    curIndexSize -= curArray->indexCount;

    if (curArray->vertexCount) {
      curVertexSize -= (curArray->vertexBuffSize + 15) & ~15;
      memcpy(vertexToCreate + curVertexSize, curArray->vertexPtr,
             curArray->vertexBuffSize);

      for (unsigned int i = 0; i < VAT_MAX; i++)
        curArray->desc.attributes[i].offset += curVertexSize;
    }

    if (curArray->indexPtr) {
      memcpy(indexToCreate + curIndexSize, curArray->indexPtr,
             curArray->indexCount * 2);
      curArray->indexGPUOffset = curIndexSize * 2;
    }

    if (curArray->desc.attributes[VAT_Position].stride == 0) {
      for (int i = 0; i < VAT_MAX; i++)
        curArray->desc.attributes[i].stride = curArray->vertexStride;
    }

    curArray->GPUresource = this;

    if (curArray->isCopy) {
      if (curArray->indexPtr) {
        free(curArray->indexPtr);
        curArray->indexPtr = nullptr;
      }
      if (curArray->vertexPtr) {
        free(curArray->vertexPtr);
        curArray->vertexPtr = nullptr;
      }
    }

    curArray = curArray->nextGPUArray;
  }

  indexGPU->Update(indexToCreate, totalIndexCount * sizeof(GLushort));
  vertexGPU->Update(vertexToCreate, totalVertexDataSize);

  free(vertexToCreate);
  free(indexToCreate);

  firstArray = nullptr;
}

void emu_ArraysReset() { staticState.Reset(); }

void emu_ArraysIndices(GLvoid *indexData, GLenum type, GLuint count) {
  staticState.indexPtr = indexData;
  staticState.indexType = type;
  staticState.indexCount = count;
  switch (type) {
  case GL_UNSIGNED_SHORT:
    staticState.indexSize = count * 2;
    break;
  case GL_UNSIGNED_INT:
    staticState.indexSize = count * 4;
    break;
  case GL_UNSIGNED_BYTE:
    staticState.indexSize = count;
    break;
  }
}

void emu_ArraysVertex(GLvoid *vertexData, GLuint bufferSize, GLuint vertexCount,
                      GLuint vertexStride) {
  // a stored array being edited (emu_ArraysLock copied it here) gets the new
  // vertices in its own copy
  if (staticState.isCopy)
    memcpy(staticState.vertexPtr, vertexData, bufferSize);
  else {
    staticState.vertexPtr = vertexData;
    staticState.vertexBuffSize = bufferSize;
    staticState.vertexCount = vertexCount;
    staticState.vertexStride = vertexStride;
  }
}

void emu_ArraysVertexAttrib(GLuint attributeIndex, GLint numComponents,
                            GLenum type, GLboolean normalize, GLsizei offset) {
  // One SetAttribute call (inlined at line 374), its arguments a line each
  // (GLTypeToRQ at 376, normalize at 377)
  staticState.desc.SetAttribute((RQVertexAttributeType)attributeIndex,
                                numComponents, GLTypeToRQ(type), normalize, 0,
                                offset);
}

u_native emu_ArraysStore(GLboolean cpuSide, GLboolean claimCPUPtr) {
  ArrayState *newState = new ArrayState(staticState, cpuSide, claimCPUPtr);
  return (u_native)newState;
}

// PC: matfx's second texture coordinates (plugin/matfx/mbr/effectPipesMBR.cpp):
// an attribute added to an array already stored, with its stride
// (emu_ArraysVertexAttrib's 0 is filled in only at the array's first draw)
void emu_ArraysStoredAttrib(u_native arrayRef, GLuint attributeIndex,
                            GLint numComponents, GLenum type,
                            GLboolean normalize, GLsizei offset) {
  ArrayState *array = (ArrayState *)arrayRef;
  array->desc.SetAttribute((RQVertexAttributeType)attributeIndex, numComponents,
                           GLTypeToRQ(type), normalize, array->vertexStride,
                           offset);
}

void *emu_ArraysLock(u_native arrayRef) {
  memcpy((void *)&staticState, (void *)arrayRef, sizeof(ArrayState));
  return staticState.vertexPtr;
}

void emu_ArraysUnlock(u_native arrayRef) {
  // ArrayState is plain data (its destructor only frees what it points to),
  // copied whole as Android does
  // NOLINTNEXTLINE(bugprone-undefined-memory-manipulation)
  memcpy((void *)arrayRef, &staticState, sizeof(ArrayState));
}

void emu_ArraysDrawStored(u_native arrayRef, GLenum mode) {
  ((ArrayState *)arrayRef)->Draw(mode);
}

void emu_ArraysDrawStoredSeparate(u_native indexRef, u_native vertexRef,
                                  GLenum mode, GLuint indexOffset,
                                  GLuint indexCount) {
  ArrayState *indexArray = (ArrayState *)indexRef;
  ArrayState *vertexArray = (ArrayState *)vertexRef;
  vertexArray->DrawWithIndex(indexArray, mode, indexOffset, indexCount);
}

void emu_ArraysDrawCurrent(GLenum mode) { staticState.Draw(mode); }

void emu_ArraysDelete(u_native arrayRef) { delete (ArrayState *)arrayRef; }

u_native emu_ArraysGetID(u_native vertexRef) {
  return (u_native)((ArrayState *)vertexRef)->GPUresource;
}

GLboolean useGPUForArrays;

void emu_ArraysSetUseGPU(GLboolean with) { useGPUForArrays = with; }

GLboolean sharingGPUResource;

void emu_ArraysShareResource(GLboolean start) {
  sharingGPUResource = start;
  if (!start && curGPUResource && curGPUResource->firstArray &&
      curGPUResource->GetCurrentSize() > 0x4000) // 16 KB
  {
    curGPUResource->Construct();
    curGPUResource = nullptr;
  }
}

GLboolean emu_ArraysGetShareResource() { return sharingGPUResource; }

ArrayState::ArrayState(const ArrayState &other, GLboolean isCPU,
                       GLboolean claimCPUPtr) {
  // ArrayState is plain data (its destructor only frees what it points to),
  // copied whole as Android does
  // NOLINTNEXTLINE(bugprone-undefined-memory-manipulation)
  memcpy((void *)this, &other, sizeof(ArrayState));

  isCopy = true;
  GPUresource = nullptr;
  nextGPUArray = nullptr;
  state = nullptr;

  if (indexPtr) {
    if (indexType == GL_UNSIGNED_INT) {
      unsigned int *oldPtr = (unsigned int *)indexPtr;
      unsigned short *newPtr = (unsigned short *)malloc(indexCount * 2);
      for (unsigned int i = 0; i < indexCount; i++)
        newPtr[i] = oldPtr[i];

      indexPtr = newPtr;
      indexSize = indexCount * 2;
    } else {
      void *newPtr = malloc(indexSize);
      memcpy(newPtr, indexPtr, indexSize);
      indexPtr = newPtr;
    }
  }

  if (!claimCPUPtr && vertexPtr) {
    void *newPtr = malloc(vertexBuffSize);
    memcpy(newPtr, vertexPtr, vertexBuffSize);
    vertexPtr = newPtr;
  }

  if (!isCPU) {
    if (sharingGPUResource) {
      if (!curGPUResource) {
        curGPUResource = new SharedGPUResource();
        curGPUResource->firstArray = this;
        curGPUResource->referenceCount = 1;
      } else {
        nextGPUArray = curGPUResource->firstArray;
        curGPUResource->firstArray = this;
        curGPUResource->referenceCount++;
      }
    } else {
      if (curGPUResource) {
        curGPUResource->Construct();
        curGPUResource = nullptr;
      }

      curGPUResource = new SharedGPUResource();
      curGPUResource->firstArray = this;
      curGPUResource->referenceCount = 1;
      curGPUResource->Construct();
      curGPUResource = nullptr;
    }
  }
}

ArrayState::~ArrayState() {
  if (isCopy) {
    if (indexPtr) {
      free(indexPtr);
      indexPtr = nullptr;
    }
    if (vertexPtr) {
      free(vertexPtr);
      vertexPtr = nullptr;
    }
    if (GPUresource) {
      GPUresource->DecRefCount();
      GPUresource = nullptr;
    }
    if (state)
      RQVertexState::Delete(state);
    if (curGPUResource) {
      // curArray is declared first (lines 632, 633)
      ArrayState *curArray = curGPUResource->firstArray;
      ArrayState *lastArray = nullptr;
      while (curArray && curArray != this) {
        lastArray = curArray;
        curArray = curArray->nextGPUArray;
      }
      if (curArray == this) {
        if (lastArray == nullptr)
          curGPUResource->firstArray = nextGPUArray;
        else
          lastArray->nextGPUArray = nextGPUArray;
      }
    }
  }
}

void ArrayState::Draw(GLenum mode) {
  // nothing is drawn while arrays are being gathered into a shared resource
  if (sharingGPUResource)
    return;
  SetupVertexState(this, indexCount != 0);
  SetupDrawState();
  if (indexCount) {
    if (GPUresource)
      RQDrawIndexed(EmuShader::curSelectedShader, GLDrawModeToRQ(mode),
                    indexCount, (void *)indexGPUOffset);
    else
      RQDrawIndexed(EmuShader::curSelectedShader, GLDrawModeToRQ(mode),
                    indexCount, nullptr);
  } else
    RQDrawNonIndexed(EmuShader::curSelectedShader, GLDrawModeToRQ(mode), 0,
                     vertexCount);
}

void ArrayState::DrawWithIndex(ArrayState *indexRef, GLenum mode,
                               GLuint indexOffset, GLuint withIndexCount) {
  if (sharingGPUResource)
    return;
  SetupVertexState(indexRef, true);

  SetupDrawState();
  if (indexRef) {
    if (indexRef->GPUresource)
      RQDrawIndexed(EmuShader::curSelectedShader, GLDrawModeToRQ(mode),
                    withIndexCount,
                    (void *)(indexRef->indexGPUOffset + indexOffset * 2));
    else
      RQDrawIndexed(EmuShader::curSelectedShader, GLDrawModeToRQ(mode),
                    withIndexCount, (void *)(uintptr_t)(indexOffset * 2));
  } else
    RQDrawNonIndexed(EmuShader::curSelectedShader, GLDrawModeToRQ(mode), 0,
                     vertexCount);
}

bool ArrayState::SetupVertexState(ArrayState *indexRef, bool separateIndices) {
  if (desc.attributes[VAT_Position].stride == 0) {
    for (int i = 0; i < VAT_MAX; i++)
      desc.attributes[i].stride = vertexStride;
  }
  if (GPUresource) {
    RQVertexBuffer::Set(GPUresource->vertexGPU);
    if (!separateIndices && indexPtr)
      RQIndexBuffer::Set(GPUresource->indexGPU);
  } else {
    RQVertexBuffer::Set(vertexPtr, vertexStride * vertexCount, nullptr);
    if (!separateIndices && indexPtr)
      RQIndexBuffer::Set(indexPtr, indexCount * 2);
  }
  if (separateIndices && indexRef) {
    if (indexRef->GPUresource)
      RQIndexBuffer::Set(indexRef->GPUresource->indexGPU);
    else
      RQIndexBuffer::Set(indexRef->indexPtr, indexRef->indexCount * 2);
  }
  RQSetDescription(desc);
  return false; // vertex states (RQVertexState) aren't used
}

void ArrayState::SetupDrawState() {
  if (desc.attributes[VAT_TexCoord].enabled &&
      desc.attributes[VAT_TexCoord].count == 4)
    curShaderStateFlags |= SHADERFLAG_TEXCOORDPROJECTED;
  else
    curShaderStateFlags &= ~SHADERFLAG_TEXCOORDPROJECTED;
  if (desc.attributes[VAT_TexCoord].enabled &&
      desc.attributes[VAT_TexCoord].format == VAF_Short)
    curShaderStateFlags |= SHADERFLAG_TEXCOORDFIXED;
  else
    curShaderStateFlags &= ~SHADERFLAG_TEXCOORDFIXED;
  if (desc.attributes[VAT_Normal].enabled &&
      desc.attributes[VAT_Normal].format == VAF_UByte)
    curShaderStateFlags |= SHADERFLAG_BYTENORMALS;
  else
    curShaderStateFlags &= ~SHADERFLAG_BYTENORMALS;
  if (desc.attributes[VAT_Color].enabled) {
    curEmulatorStateFlags |= EMUFLAG_VERTEXCOLORS;
    curShaderStateFlags &= ~SHADERFLAG_GLOBALCOLOR;
  } else {
    curEmulatorStateFlags &= ~EMUFLAG_VERTEXCOLORS;
    curShaderStateFlags |= SHADERFLAG_GLOBALCOLOR;
  }
  curShaderStateFlags &= ~SHADERFLAG_SKIN;
  if (desc.attributes[VAT_BoneIndices].enabled &&
      desc.attributes[VAT_BoneWeight].enabled)
    curShaderStateFlags |= desc.attributes[VAT_BoneWeight].count == 4
                               ? SHADERFLAG_SKIN4WEIGHTS
                               : SHADERFLAG_SKIN3WEIGHTS;
  EmuShader::AssignShader(desc.attributes[VAT_Normal].enabled);
}
