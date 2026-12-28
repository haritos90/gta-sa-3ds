#include "RQBuffer.h"
#include "RenderQueue.h"

RQVertexBuffer *RQVertexBuffer::curBuffer;
RQVertexState *RQVertexState::curState;
RQIndexBuffer *RQIndexBuffer::curBuffer;
RQVertexBufferDescription cachedDescription;
bool bufferChanged = true;

void RQVertexBuffer::Update(const void *data, unsigned int size) {
  Set(this);
  renderQueue->PrepareFor(size + 64);
  renderQueue->QueueCommand(rqVertexBufferUpdate);
  {
    const RQVertexBuffer *send = this;
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->QueueData(&size, sizeof(size));
  if (size)
    renderQueue->QueueDataAligned(data, size);
  renderQueue->ApplyQueued();
}

void RQVertexBuffer::Set(RQVertexBuffer *buffer) {
  if (RQVertexState::curState)
    RQVertexState::Apply(nullptr);
  if (curBuffer != buffer) {
    bufferChanged = true;
    curBuffer = buffer;
    renderQueue->QueueCommand(rqVertexBufferSelect);
    {
      const RQVertexBuffer *send = buffer;
      renderQueue->QueueData(&send, sizeof(send));
    }
    renderQueue->ApplyQueued();
  }
}

void RQVertexBuffer::Set(const void *data, unsigned int size,
                         void (*QueueCPUData)()) {
  if (RQVertexState::curState)
    RQVertexState::Apply(nullptr);
  if (curBuffer) {
    curBuffer = nullptr;
    renderQueue->QueueCommand(rqVertexBufferSelect);
    {
      const RQVertexBuffer *send = nullptr;
      renderQueue->QueueData(&send, sizeof(send));
    }
    renderQueue->ApplyQueued();
  }
  renderQueue->PrepareFor(size + 24);
  renderQueue->QueueCommand(rqVertexBufferCPU);
  renderQueue->QueueData(&size, sizeof(size));
  if (QueueCPUData)
    QueueCPUData();
  else
    renderQueue->QueueDataAligned(data, size);
  renderQueue->ApplyQueued();
  bufferChanged = true;
}

void RQVertexBuffer::Delete(RQVertexBuffer *toDelete) {
  if (curBuffer == toDelete) {
    curBuffer = nullptr;
    renderQueue->QueueCommand(rqVertexBufferSelect);
    {
      const RQVertexBuffer *send = nullptr;
      renderQueue->QueueData(&send, sizeof(send));
    }
    renderQueue->ApplyQueued();
  }
  renderQueue->QueueCommand(rqVertexBufferDelete);
  {
    const RQVertexBuffer *send = toDelete;
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->ApplyQueued();
}

void RQIndexBuffer::Update(const void *data, unsigned int size) {
  // the rounding comes first: line 109 against Set's 111 (armv7 schedules it
  // after the call)
  if (size & 3)
    size = (size + 3) & ~3;
  Set(this);
  renderQueue->PrepareFor(size + 64);
  renderQueue->QueueCommand(rqIndexBufferUpdate);
  {
    const RQIndexBuffer *send = this;
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->QueueData(&size, sizeof(size));
  if (size)
    renderQueue->QueueDataAligned(data, size);
  renderQueue->ApplyQueued();
}

void RQIndexBuffer::Set(RQIndexBuffer *buffer) {
  if (RQVertexState::curState)
    RQVertexState::Apply(nullptr);
  if (curBuffer != buffer) {
    curBuffer = buffer;
    renderQueue->QueueCommand(rqIndexBufferSelect);
    {
      const RQIndexBuffer *send = buffer;
      renderQueue->QueueData(&send, sizeof(send));
    }
    renderQueue->ApplyQueued();
  }
}

void RQIndexBuffer::Set(const void *data, unsigned int size) {
  int newSize = size;
  if (size & 3)
    newSize = (size + 3) & ~3;
  if (RQVertexState::curState)
    RQVertexState::Apply(nullptr);
  if (curBuffer) {
    curBuffer = nullptr;
    renderQueue->QueueCommand(rqIndexBufferSelect);
    {
      const RQIndexBuffer *send = nullptr;
      renderQueue->QueueData(&send, sizeof(send));
    }
    renderQueue->ApplyQueued();
  }
  renderQueue->PrepareFor(newSize + 12);
  renderQueue->QueueCommand(rqIndexBufferCPU);
  renderQueue->QueueData(&newSize, sizeof(newSize));
  renderQueue->QueueDataAligned(data, size);
  renderQueue->ApplyQueued();
}

void RQIndexBuffer::Delete(RQIndexBuffer *toDelete) {
  if (curBuffer == toDelete) {
    curBuffer = nullptr;
    renderQueue->QueueCommand(rqIndexBufferSelect);
    {
      const RQIndexBuffer *send = nullptr;
      renderQueue->QueueData(&send, sizeof(send));
    }
    renderQueue->ApplyQueued();
  }
  renderQueue->QueueCommand(rqIndexBufferDelete);
  {
    const RQIndexBuffer *send = toDelete;
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->ApplyQueued();
}

void RQSetDescription(const RQVertexBufferDescription &desc) {
  if (RQVertexState::curState)
    RQVertexState::Apply(nullptr);
  if (desc != cachedDescription || bufferChanged) {
    cachedDescription = desc;
    renderQueue->QueueCommand(rqSetVertexDescription);
    {
      const unsigned int send = bufferChanged;
      renderQueue->QueueData(&send, sizeof(send));
    }
    renderQueue->QueueData(&desc, sizeof(desc));
    renderQueue->ApplyQueued();
    bufferChanged = false;
  }
}

void RQVertexState::Delete(RQVertexState *state) {
  if (curState == state)
    Apply(nullptr);
  renderQueue->QueueCommand(rqVertexStateDelete);
  {
    const RQVertexState *send = state;
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->ApplyQueued();
}

void RQVertexState::Apply(RQVertexState *state) {
  if (curState != state) {
    renderQueue->QueueCommand(rqVertexStateApply);
    {
      const RQVertexState *send = state;
      renderQueue->QueueData(&send, sizeof(send));
    }
    renderQueue->ApplyQueued();
    curState = state;
    // a vertex state sets its own buffers and attributes: forget the cached
    // ones, so the next Set and RQSetDescription queue theirs again (no
    // description or buffer matches these)
    if (state) {
      cachedDescription.attributes[VAT_Position].count = 0xffff;
      RQVertexBuffer::curBuffer =
          (RQVertexBuffer
               *)0xFFFFFFFF; // 32 bits wide: arm64 stores 0x00000000ffffffff
      RQIndexBuffer::curBuffer = (RQIndexBuffer *)0xFFFFFFFF;
    }
  }
}
