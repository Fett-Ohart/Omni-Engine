/*
# TyraX PC target - a minimal OpenGL 3.3 core loader (docs/pc-target.md).
# Only the entry points the PC renderer uses, loaded through GLFW after the
# context exists, so the same code links on Windows, Linux and macOS without
# an extra library.
# Licensed under Apache License 2.0
*/

#pragma once

#include <cstddef>

namespace TyraPcGl {

typedef unsigned int GLenum;
typedef unsigned char GLboolean;
typedef unsigned int GLbitfield;
typedef int GLint;
typedef int GLsizei;
typedef unsigned int GLuint;
typedef float GLfloat;
typedef char GLchar;
typedef ptrdiff_t GLsizeiptr;

enum : GLenum {
  GL_DEPTH_BUFFER_BIT = 0x00000100,
  GL_COLOR_BUFFER_BIT = 0x00004000,
  GL_TRIANGLES = 0x0004,
  GL_TRIANGLE_STRIP = 0x0005,
  GL_DEPTH_TEST = 0x0B71,
  GL_BLEND = 0x0BE2,
  GL_CULL_FACE = 0x0B44,
  GL_LEQUAL = 0x0203,
  GL_LESS = 0x0201,
  GL_ALWAYS = 0x0207,
  GL_ONE = 1,
  GL_CONSTANT_ALPHA = 0x8003,
  GL_ONE_MINUS_CONSTANT_ALPHA = 0x8004,
  GL_FUNC_ADD = 0x8006,
  GL_FUNC_REVERSE_SUBTRACT = 0x800B,
  GL_SRC_COLOR = 0x0300,
  GL_DST_COLOR = 0x0306,
  GL_SRC_ALPHA = 0x0302,
  GL_ONE_MINUS_SRC_ALPHA = 0x0303,
  GL_FLOAT = 0x1406,
  GL_UNSIGNED_BYTE = 0x1401,
  GL_RGBA = 0x1908,
  GL_RGBA8 = 0x8058,
  GL_TEXTURE_2D = 0x0DE1,
  GL_TEXTURE0 = 0x84C0,
  GL_TEXTURE_MAG_FILTER = 0x2800,
  GL_TEXTURE_MIN_FILTER = 0x2801,
  GL_TEXTURE_WRAP_S = 0x2802,
  GL_TEXTURE_WRAP_T = 0x2803,
  GL_NEAREST = 0x2600,
  GL_LINEAR = 0x2601,
  GL_REPEAT = 0x2901,
  GL_CLAMP_TO_EDGE = 0x812F,
  GL_ARRAY_BUFFER = 0x8892,
  GL_STREAM_DRAW = 0x88E0,
  GL_FRAGMENT_SHADER = 0x8B30,
  GL_VERTEX_SHADER = 0x8B31,
  GL_COMPILE_STATUS = 0x8B81,
  GL_LINK_STATUS = 0x8B82,
  GL_PACK_ALIGNMENT = 0x0D05,
  GL_UNPACK_ALIGNMENT = 0x0CF5,
  GL_STENCIL_BUFFER_BIT = 0x0400,
  GL_SCISSOR_TEST = 0x0C11,
  GL_STENCIL_TEST = 0x0B90,
  GL_EQUAL = 0x0202,
  GL_NOTEQUAL = 0x0205,
  GL_KEEP = 0x1E00,
  GL_REPLACE = 0x1E01,
  GL_INCR_WRAP = 0x8507,
  GL_DECR_WRAP = 0x8508,
  GL_FRAMEBUFFER = 0x8D40,
  GL_RENDERBUFFER = 0x8D41,
  GL_COLOR_ATTACHMENT0 = 0x8CE0,
  GL_DEPTH_STENCIL_ATTACHMENT = 0x821A,
  GL_DEPTH24_STENCIL8 = 0x88F0,
  GL_FRAMEBUFFER_COMPLETE = 0x8CD5,
};

#define TYRA_PC_GL_FUNCS(X)                                                  \
  X(void, ClearColor, (GLfloat, GLfloat, GLfloat, GLfloat))                  \
  X(void, Clear, (GLbitfield))                                               \
  X(void, Scissor, (GLint, GLint, GLsizei, GLsizei))                         \
  X(void, Viewport, (GLint, GLint, GLsizei, GLsizei))                        \
  X(void, Enable, (GLenum))                                                  \
  X(void, Disable, (GLenum))                                                 \
  X(void, DepthFunc, (GLenum))                                               \
  X(void, DepthMask, (GLboolean))                                            \
  X(void, BlendFunc, (GLenum, GLenum))                                       \
  X(void, BlendColor, (GLfloat, GLfloat, GLfloat, GLfloat))                  \
  X(void, ColorMask, (GLboolean, GLboolean, GLboolean, GLboolean))          \
  X(void, StencilFunc, (GLenum, GLint, GLuint))                              \
  X(void, StencilOp, (GLenum, GLenum, GLenum))                               \
  X(void, StencilMask, (GLuint))                                             \
  X(void, ClearStencil, (GLint))                                             \
  X(void, CopyTexSubImage2D,                                                 \
    (GLenum, GLint, GLint, GLint, GLint, GLint, GLsizei, GLsizei))           \
  X(void, GetTexImage, (GLenum, GLint, GLenum, GLenum, void*))               \
  X(void, BlendEquation, (GLenum))                                           \
  X(void, GenVertexArrays, (GLsizei, GLuint*))                               \
  X(void, BindVertexArray, (GLuint))                                         \
  X(void, GenBuffers, (GLsizei, GLuint*))                                    \
  X(void, BindBuffer, (GLenum, GLuint))                                      \
  X(void, BufferData, (GLenum, GLsizeiptr, const void*, GLenum))             \
  X(void, VertexAttribPointer,                                               \
    (GLuint, GLint, GLenum, GLboolean, GLsizei, const void*))                \
  X(void, EnableVertexAttribArray, (GLuint))                                 \
  X(void, DisableVertexAttribArray, (GLuint))                                \
  X(void, VertexAttrib4f, (GLuint, GLfloat, GLfloat, GLfloat, GLfloat))      \
  X(GLuint, CreateShader, (GLenum))                                          \
  X(void, ShaderSource, (GLuint, GLsizei, const GLchar* const*, const GLint*)) \
  X(void, CompileShader, (GLuint))                                           \
  X(void, GetShaderiv, (GLuint, GLenum, GLint*))                             \
  X(void, GetShaderInfoLog, (GLuint, GLsizei, GLsizei*, GLchar*))            \
  X(GLuint, CreateProgram, ())                                               \
  X(void, AttachShader, (GLuint, GLuint))                                    \
  X(void, BindAttribLocation, (GLuint, GLuint, const GLchar*))               \
  X(void, LinkProgram, (GLuint))                                             \
  X(void, GetProgramiv, (GLuint, GLenum, GLint*))                            \
  X(void, GetProgramInfoLog, (GLuint, GLsizei, GLsizei*, GLchar*))           \
  X(void, UseProgram, (GLuint))                                              \
  X(GLint, GetUniformLocation, (GLuint, const GLchar*))                      \
  X(void, UniformMatrix4fv, (GLint, GLsizei, GLboolean, const GLfloat*))     \
  X(void, Uniform4fv, (GLint, GLsizei, const GLfloat*))                      \
  X(void, Uniform1i, (GLint, GLint))                                         \
  X(void, Uniform1f, (GLint, GLfloat))                                       \
  X(void, Uniform2fv, (GLint, GLsizei, const GLfloat*))                      \
  X(void, Uniform3fv, (GLint, GLsizei, const GLfloat*))                      \
  X(void, DrawArrays, (GLenum, GLint, GLsizei))                              \
  X(void, GenTextures, (GLsizei, GLuint*))                                   \
  X(void, DeleteTextures, (GLsizei, const GLuint*))                          \
  X(void, BindTexture, (GLenum, GLuint))                                     \
  X(void, TexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint,        \
                       GLenum, GLenum, const void*))                         \
  X(void, TexParameteri, (GLenum, GLenum, GLint))                            \
  X(void, ActiveTexture, (GLenum))                                           \
  X(void, PixelStorei, (GLenum, GLint))                                      \
  X(void, ReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*)) \
  X(void, GenFramebuffers, (GLsizei, GLuint*))                               \
  X(void, BindFramebuffer, (GLenum, GLuint))                                 \
  X(void, FramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint))     \
  X(GLenum, CheckFramebufferStatus, (GLenum))                                \
  X(void, GenRenderbuffers, (GLsizei, GLuint*))                              \
  X(void, BindRenderbuffer, (GLenum, GLuint))                                \
  X(void, RenderbufferStorage, (GLenum, GLenum, GLsizei, GLsizei))           \
  X(void, FramebufferRenderbuffer, (GLenum, GLenum, GLenum, GLuint))

#define TYRA_PC_GL_DECLARE(ret, name, args) extern ret(*gl##name) args;
TYRA_PC_GL_FUNCS(TYRA_PC_GL_DECLARE)
#undef TYRA_PC_GL_DECLARE

/** Loads every entry point above; false if one is missing. */
bool load(void* (*getProc)(const char*));

}  // namespace TyraPcGl
