// Partial: from the DWARF; declarations are added as decompiled units need
// them.
#pragma once

#include "../../gl2toes2/stubbedgl.h"
#include "../../rq/RQTexture.h"

enum SwizzledTextureFormat {
  STF_DXT,
  STF_ATC,
  STF_PVR,
  STF_UNC,
  STF_UNKNOWN,
};

// OpenGL's S3TC formats (GL_EXT_texture_compression_s3tc)
#define GL_COMPRESSED_RGB_S3TC_DXT1_EXT 0x83F0
#define GL_COMPRESSED_RGBA_S3TC_DXT1_EXT 0x83F1
#define GL_COMPRESSED_RGBA_S3TC_DXT3_EXT 0x83F2
#define GL_COMPRESSED_RGBA_S3TC_DXT5_EXT 0x83F3

// defined in DXTTextureSwizzler.cpp
void wrapped_glCompressedTexImage2D(RQTexture *&target, GLint level,
                                    GLenum internalformat, GLsizei width,
                                    GLsizei height, GLsizei imageSize,
                                    const void *data, bool hasMips);
void wrapped_glCompressedTexImage2D(GLenum target, GLint level,
                                    GLenum internalformat, GLsizei width,
                                    GLsizei height, GLsizei imageSize,
                                    const void *data);
