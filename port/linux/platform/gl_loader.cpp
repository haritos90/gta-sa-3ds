#include "gl_loader.h"

#include <stdlib.h>
#include <string.h>

GladGLContext gtasa_gl = {};

namespace {
GLADapiproc Load(void *user, const char *name)
{
    typedef void *(*GetProcAddressFunction)(const char *);
    GetProcAddressFunction getProcAddress = *(GetProcAddressFunction *)user;
    return (GLADapiproc)getProcAddress(name);
}
}

bool PortLoadGL(void *(*getProcAddress)(const char *), bool desktop)
{
    // SDL requests ES; WGL supplies desktop GL. Loading the matching API keeps the version/extension flags honest.
    GladGLContext next = {};
    int version = desktop ? gladLoadGLContextUserPtr(&next, Load, &getProcAddress)
                          : gladLoadGLES2ContextUserPtr(&next, Load, &getProcAddress);
    bool loaded = version != 0 && (desktop ? next.VERSION_4_1 : next.ES_VERSION_2_0);
    // A retry or renderer restart must not keep pointers/flags from a previous, more capable context.
    if (!loaded)
        memset(&next, 0, sizeof(next));
    gtasa_gl = next;
    return loaded;
}

void PortGLShaderSource(GLuint shader, GLsizei count, const GLchar *const *strings, const GLint *lengths)
{
    if (GLAD_GL_VERSION_4_1 && count == 1 && strings[0] && strncmp(strings[0], "#version", 8) != 0) {
        size_t size = lengths && lengths[0] >= 0 ? (size_t)lengths[0] : strlen(strings[0]);
        char *source = (char *)malloc(size + 14);
        if (source) {
            memcpy(source, "#version 100\n", 13);
            memcpy(source + 13, strings[0], size);
            source[13 + size] = '\0';
            const GLchar *sources[] = {source};
            glShaderSource(shader, 1, sources, NULL);
            free(source);
            return;
        }
    }
    glShaderSource(shader, count, strings, lengths);
}
