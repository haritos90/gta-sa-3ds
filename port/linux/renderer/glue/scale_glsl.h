// Render Scale's filter (#5816, docs/linux-port.md#render-scale): not PC's,
// which draws at its video mode's size. The 3D scene is drawn at the scale
// times the video mode's size, and this pass takes it into the video mode's
// back buffer before the HUD: rwmbr_gl.cpp's (GLSL ES 1.00) and rq/vulkan's
// (GLSL 450, also Metal's through SPIRV-Cross).
//
// A scene larger than the output (a scale over 1) is averaged over each output
// pixel's area: every scene texel under the pixel, those its edges cut through
// weighted by the part of them inside, so a factor that isn't whole (1.25,
// 1.5...) is as exact as 2 or 4 (a box filter of the factor's width). A smaller
// scene (a scale under 1) is bilinear. No sharpening. A source defines
// SCALE_TEXEL(p), the scene's texel at whole coordinates p (0 to its size less
// 1, its first row first as the framebuffer's), and SCALE_BILINEAR(uv), the
// scene bilinear at uv, before it. PortScale takes gl_FragCoord.xy, the scene's
// size over the output's on each side (ratio) and the scene's size in texels
// (size); the output pixel's first row is the scene's first row, as both are
// the back buffer's. Up to 5x5 taps: the ratio is 4 at most.
#pragma once

#define PORT_SCALE_GLSL                                                        \
  "vec4 PortScale(vec2 frag, vec2 ratio, vec2 size)\n"                         \
  "{\n"                                                                        \
  "    if (ratio.x <= 1.0 && ratio.y <= 1.0)\n"                                \
  "        return SCALE_BILINEAR(frag * ratio / size);\n"                      \
  "    vec2 lo = (frag - 0.5) * ratio;\n"                                      \
  "    vec2 hi = lo + ratio;\n"                                                \
  "    vec2 first = floor(lo);\n"                                              \
  "    vec4 sum = vec4(0.0);\n"                                                \
  "    float total = 0.0;\n"                                                   \
  "    for (int j = 0; j < 5; j++)\n"                                          \
  "    {\n"                                                                    \
  "        float y = first.y + float(j);\n"                                    \
  "        float wy = min(hi.y, y + 1.0) - max(lo.y, y);\n"                    \
  "        if (wy <= 0.0)\n"                                                   \
  "            continue;\n"                                                    \
  "        for (int i = 0; i < 5; i++)\n"                                      \
  "        {\n"                                                                \
  "            float x = first.x + float(i);\n"                                \
  "            float wx = min(hi.x, x + 1.0) - max(lo.x, x);\n"                \
  "            if (wx <= 0.0)\n"                                               \
  "                continue;\n"                                                \
  "            sum += SCALE_TEXEL(clamp(vec2(x, y), vec2(0.0), size - 1.0)) "  \
  "* (wx * wy);\n"                                                             \
  "            total += wx * wy;\n"                                            \
  "        }\n"                                                                \
  "    }\n"                                                                    \
  "    return sum / total;\n"                                                  \
  "}\n"
