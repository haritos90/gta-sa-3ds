#include "../rq/RenderQueue.h"
#include "emuinternal.h"
#include "stubbedgl.h"

// Queues a command and its arguments (one line in the original; its name is
// unknown). The DWARF types the first four sends const unsigned int and the
// last const void *
#define RQ_QUEUE5(cmd, a, b, c, d, e)                                          \
  renderQueue->QueueCommand(cmd);                                              \
  {                                                                            \
    const unsigned int send = a;                                               \
    renderQueue->QueueData(&send, sizeof(send));                               \
  }                                                                            \
  {                                                                            \
    const unsigned int send = b;                                               \
    renderQueue->QueueData(&send, sizeof(send));                               \
  }                                                                            \
  {                                                                            \
    const unsigned int send = c;                                               \
    renderQueue->QueueData(&send, sizeof(send));                               \
  }                                                                            \
  {                                                                            \
    const unsigned int send = d;                                               \
    renderQueue->QueueData(&send, sizeof(send));                               \
  }                                                                            \
  {                                                                            \
    const void *send = e;                                                      \
    renderQueue->QueueData(&send, sizeof(send));                               \
  }                                                                            \
  renderQueue->ApplyQueued();

void emu_glReadPixels(GLint x, GLint y, GLsizei width, GLsizei height,
                      GLenum format, GLenum type, GLvoid *pixels) {
  if (emu_IsAltDrawing())
    emu_FlushAltRenderTarget();

  renderQueue->Flush();
  RQ_QUEUE5(rqReadPixels, x, y, width, height, pixels)
  renderQueue->Flush();
}
