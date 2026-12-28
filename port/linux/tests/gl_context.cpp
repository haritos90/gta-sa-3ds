// #5726: optional real-driver check. Run with SDL_VIDEODRIVER=offscreen (and
// --desktop for Windows' API).
#include "../platform/gl_loader.h"
#include <SDL.h>
#include <stdio.h>
#include <string.h>

static bool Shader(GLenum type, const char *source) {
  GLuint shader = glCreateShader(type);
  PortGLShaderSource(shader, 1, &source, nullptr);
  glCompileShader(shader);
  GLint compiled = 0;
  glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
  if (!compiled) {
    char log[2048];
    glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
    fprintf(stderr, "shader: %s\n", log);
  }
  glDeleteShader(shader);
  return compiled != 0;
}

int main(int argc, char **argv) {
  bool desktop = argc > 1 && !strcmp(argv[1], "--desktop");
  if (SDL_Init(SDL_INIT_VIDEO) != 0) {
    fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
    return 1;
  }
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
                      desktop ? SDL_GL_CONTEXT_PROFILE_COMPATIBILITY
                              : SDL_GL_CONTEXT_PROFILE_ES);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, desktop ? 4 : 2);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, desktop ? 1 : 0);
  bool ok = true;
  // Repeat creation/loading/destruction, as renderer restarts and SDL's
  // fallback context paths do.
  for (int attempt = 0; attempt < 2; ++attempt) {
    SDL_Window *window = SDL_CreateWindow(
        "GLAD test", 0, 0, 64, 64, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    SDL_GLContext context = window ? SDL_GL_CreateContext(window) : nullptr;
    if (!context || !PortLoadGL(SDL_GL_GetProcAddress, desktop)) {
      fprintf(stderr, "context/GLAD load failed: %s\n", SDL_GetError());
      if (context)
        SDL_GL_DeleteContext(context);
      if (window)
        SDL_DestroyWindow(window);
      ok = false;
      break;
    }
    printf("%s / %s\n", glGetString(GL_VERSION), glGetString(GL_RENDERER));
    ok = ok && (desktop ? (GLAD_GL_VERSION_4_1 && !GLAD_GL_ES_VERSION_2_0)
                        : (GLAD_GL_ES_VERSION_2_0 && !GLAD_GL_VERSION_4_1));
    ok = Shader(GL_VERTEX_SHADER, "attribute vec4 position; void main() { "
                                  "gl_Position = position; }") &&
         ok;
    ok = Shader(GL_FRAGMENT_SHADER, "precision mediump float; void main() { "
                                    "gl_FragColor = vec4(0.,1.,0.,1.); }") &&
         ok;
    GLuint framebuffer, colour;
    glGenFramebuffers(1, &framebuffer);
    glGenRenderbuffers(1, &colour);
    glBindRenderbuffer(GL_RENDERBUFFER, colour);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA4, 4, 4);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                              GL_RENDERBUFFER, colour);
    ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE &&
         ok;
    glClearColor(0, 1, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    unsigned char pixel[4] = {};
    glReadPixels(1, 1, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    ok = pixel[0] == 0 && pixel[1] == 255 && pixel[2] == 0 && pixel[3] == 255 &&
         ok;
    glDeleteFramebuffers(1, &framebuffer);
    glDeleteRenderbuffers(1, &colour);
    ok = glGetError() == GL_NO_ERROR && ok;
    SDL_GL_DeleteContext(context);
    SDL_DestroyWindow(window);
  }
  SDL_Quit();
  puts(ok ? "GL context: passed" : "GL context: FAILED");
  return ok ? 0 : 1;
}
