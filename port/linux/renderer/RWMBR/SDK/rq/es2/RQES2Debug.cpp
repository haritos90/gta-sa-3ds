#include "../../../../OSWrapper/OS_BASE/OS/OSDebug.h"
#include "RQES2.h"
#include <stdlib.h>

const char *GetGLErrorString(GLenum errorCode) {
  switch (errorCode) {
  case GL_NO_ERROR:
    return "GL_NO_ERROR";
  case GL_INVALID_ENUM:
    return "GL_INVALID_ENUM";
  case GL_INVALID_VALUE:
    return "GL_INVALID_VALUE";
  case GL_INVALID_OPERATION:
    return "GL_INVALID_OPERATION";
  case GL_OUT_OF_MEMORY:
    return "GL_OUT_OF_MEMORY";
  }
  return "UNKNOWN";
}

void RQ_CheckError(const char *functionName, const char *file, int line) {
  GLenum errorCode = glGetError();
  if (errorCode != GL_NO_ERROR) {
    OS_DebugBreak();
    // crash on purpose
    abort();
  }
}
