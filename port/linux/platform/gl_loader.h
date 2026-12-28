#pragma once

// #5726: one generated table, loaded from the current context rather than a
// linked libGLESv2.
#include <glad/loader.h>

bool PortLoadGL(void *(*getProcAddress)(const char *), bool desktop);
// Windows' desktop context needs the ES 1.00 version directive that the old
// gl_win32.cpp stub supplied.
void PortGLShaderSource(GLuint shader, GLsizei count,
                        const GLchar *const *strings, const GLint *lengths);
