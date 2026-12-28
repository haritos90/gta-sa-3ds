// #5726: loading another context must replace capabilities and pointers, and
// desktop shaders keep their ES prefix.
#include "../platform/gl_loader.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <string>

namespace {
const char *version;
const char *extension;
std::string shaderSource;
int shaderCount;

const GLubyte *GLAD_API_PTR GetString(GLenum name) {
  return (const GLubyte *)(name == GL_VERSION ? version : extension);
}
const GLubyte *GLAD_API_PTR GetStringi(GLenum, GLuint) {
  return (const GLubyte *)extension;
}
void GLAD_API_PTR GetIntegerv(GLenum name, GLint *value) {
  *value = name == GL_NUM_EXTENSIONS && *extension ? 1 : 0;
}
void GLAD_API_PTR ShaderSource(GLuint, GLsizei count,
                               const GLchar *const *strings,
                               const GLint *lengths) {
  shaderCount = count;
  shaderSource.clear();
  for (int i = 0; i < count; ++i)
    shaderSource.append(strings[i], lengths && lengths[i] >= 0
                                        ? lengths[i]
                                        : strlen(strings[i]));
}
void GLAD_API_PTR Internalformativ(GLenum, GLenum, GLenum, GLsizei, GLint *) {}
void *Lookup(const char *name) {
  if (!strcmp(name, "glGetString"))
    return (void *)GetString;
  if (!strcmp(name, "glGetStringi"))
    return (void *)GetStringi;
  if (!strcmp(name, "glGetIntegerv"))
    return (void *)GetIntegerv;
  if (!strcmp(name, "glShaderSource"))
    return (void *)ShaderSource;
  if (!strcmp(name, "glGetInternalformativ"))
    return (void *)Internalformativ;
  return nullptr;
}
void *Missing(const char *) { return nullptr; }
void Load(const char *text, const char *extensions, bool desktop) {
  version = text;
  extension = extensions;
  assert(PortLoadGL(Lookup, desktop));
}
} // namespace

int main() {
  Load("OpenGL ES 3.2 test", "GL_EXT_texture_norm16", false);
  assert(GLAD_GL_ES_VERSION_3_2 && GLAD_GL_EXT_texture_norm16 &&
         glGetInternalformativ);
  assert(!GLAD_GL_VERSION_4_1);
  const char *source = "void main() {}ignored";
  GLint length = 14;
  PortGLShaderSource(1, 1, &source, &length);
  assert(shaderSource == "void main() {}" && shaderCount == 1);

  Load("OpenGL ES 2.0 test", "", false);
  assert(GLAD_GL_ES_VERSION_2_0 && !GLAD_GL_ES_VERSION_3_0);
  assert(!GLAD_GL_EXT_texture_norm16 && !glGetInternalformativ);

  Load("4.1 test", "", true);
  assert(GLAD_GL_VERSION_4_1 && !GLAD_GL_ES_VERSION_2_0);
  PortGLShaderSource(1, 1, &source, &length);
  assert(shaderSource == "#version 100\nvoid main() {}" && shaderCount == 1);
  source = "#version 100\nvoid main() {}";
  PortGLShaderSource(1, 1, &source, nullptr);
  assert(shaderSource == source);
  const char *parts[] = {"#version 100\n", "void main() {}"};
  PortGLShaderSource(1, 2, parts, nullptr);
  assert(shaderSource == source && shaderCount == 2);

  assert(!PortLoadGL(Missing, false));
  assert(!glGetString && !glShaderSource && !GLAD_GL_VERSION_4_1);
  version = "3.3 test";
  assert(!PortLoadGL(Lookup, true));
  assert(!glGetString && !GLAD_GL_VERSION_3_3);
  Load("OpenGL ES 3.0 test", "", false);
  assert(GLAD_GL_ES_VERSION_3_0 && !GLAD_GL_VERSION_4_1);
  puts("GL loader: context replacement, failed load, API flags and shader "
       "source passed");
}
