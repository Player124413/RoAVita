#pragma once
#include <stddef.h>
#ifndef GL_FLOAT
#define GL_FLOAT 0x1406
#define GL_INT 0x1404
#define GL_UNSIGNED_INT 0x1405
#define GL_BYTE 0x1400
#define GL_UNSIGNED_SHORT 0x1403
#define GL_SHORT 0x1402
#define GL_TRUE_ 1
#endif
#include <stdint.h>
typedef unsigned int GLuint; typedef int GLint; typedef unsigned int GLenum; typedef unsigned char GLboolean; typedef unsigned char GLubyte;
typedef float GLfloat; typedef int GLsizei; typedef char GLchar; typedef long GLsizeiptr; typedef long GLintptr; typedef long long GLint64; typedef unsigned long long GLuint64;
typedef unsigned int GLbitfield; typedef struct __GLsync *GLsync;
#define GL_TRUE 1
#define GL_FALSE 0
#define GL_NO_ERROR 0
#define GL_POINTS 0x0000
#define GL_LINES 0x0001
#define GL_LINE_STRIP 0x0003
#define GL_TRIANGLES 0x0004
#define GL_TRIANGLE_STRIP 0x0005
#define GL_TRIANGLE_FAN 0x0006
#define GL_DEPTH_TEST 0x0B71
#define GL_STENCIL_TEST 0x0B90
#define GL_BLEND 0x0BE2
#define GL_SCISSOR_TEST 0x0C11
#define GL_CULL_FACE 0x0B44
#define GL_TEXTURE_2D 0x0DE1
#define GL_TEXTURE0 0x84C0
#define GL_TEXTURE1 0x84C1
#define GL_TEXTURE2 0x84C2
#define GL_TEXTURE3 0x84C3
#define GL_RGBA 0x1908
#define GL_RGB 0x1907
/* GL_BGRA no existe en GLES3 (el NDK no la define): usar 0x80E1 a mano o GL_BGRA_EXT */
#define GL_UNSIGNED_BYTE 0x1401
#define GL_UNSIGNED_SHORT_5_6_5 0x8363
#define GL_UNSIGNED_SHORT_4_4_4_4 0x8033
#define GL_UNSIGNED_SHORT_5_5_5_1 0x8034
#define GL_NEAREST 0x2600
#define GL_LINEAR 0x2601
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_CLAMP_TO_EDGE 0x812F
#define GL_REPEAT 0x2901
#define GL_VERTEX_SHADER 0x8B31
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#define GL_INFO_LOG_LENGTH 0x8B84
#define GL_ARRAY_BUFFER 0x8892
#define GL_ELEMENT_ARRAY_BUFFER 0x8893
#define GL_STATIC_DRAW 0x88E4
#define GL_DYNAMIC_DRAW 0x88E8
#define GL_STREAM_DRAW 0x88E0
#define GL_FRAMEBUFFER 0x8D40
#define GL_RENDERBUFFER 0x8D41
#define GL_COLOR_ATTACHMENT0 0x8CE0
#define GL_DEPTH_ATTACHMENT 0x8D00
#define GL_DEPTH_STENCIL_ATTACHMENT 0x821A
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#define GL_DEPTH_COMPONENT16 0x81A5
#define GL_DEPTH24_STENCIL8 0x88F0
#define GL_COLOR_BUFFER_BIT 0x00004000
#define GL_DEPTH_BUFFER_BIT 0x00000100
#define GL_ONE 1
#define GL_SRC_ALPHA 0x0302
#define GL_ONE_MINUS_SRC_ALPHA 0x0303
#define GL_DST_ALPHA 0x0304
#define GL_ONE_MINUS_DST_ALPHA 0x0305
#define GL_SRC_COLOR 0x0300
#define GL_ONE_MINUS_SRC_COLOR 0x0301
#define GL_DST_COLOR 0x0306
#define GL_ONE_MINUS_DST_COLOR 0x0307
#define GL_ZERO 0
#define GL_FUNC_ADD 0x8006
#define GL_FUNC_SUBTRACT 0x800A
#define GL_FUNC_REVERSE_SUBTRACT 0x800B
#define GL_MIN 0x8007
#define GL_MAX 0x8008
#define GL_UNPACK_ALIGNMENT 0x0CF5
#define GL_PACK_ALIGNMENT 0x0D05
#define GL_MAX_TEXTURE_SIZE 0x0D33
#define GL_MAX_VERTEX_ATTRIBS 0x8869
#define GL_MAX_TEXTURE_IMAGE_UNITS 0x8872
#define GL_VENDOR 0x1F00
#define GL_RENDERER 0x1F01
#define GL_VERSION 0x1F02
#define GL_EXTENSIONS 0x1F03
#define GL_MAJOR_VERSION 0x821B
#define GL_MINOR_VERSION 0x821C
#define GL_COLOR_ATTACHMENT1 0x8CE1
#define GL_READ_FRAMEBUFFER 0x8CA8
#define GL_DRAW_FRAMEBUFFER 0x8CA9
#define GL_FRAMEBUFFER_BINDING 0x8CA6
#define GL_TEXTURE_BINDING_2D 0x8069
#define GL_ACTIVE_TEXTURE 0x84E0
#define GL_CURRENT_PROGRAM 0x8B8D
#define GL_VERTEX_ARRAY_BINDING 0x85B5
#define GL_VIEWPORT 0x0BA2
#define GL_SCISSOR_BOX 0x0C10
#define GL_PIXEL_PACK_BUFFER 0x88EB
#define GL_PIXEL_UNPACK_BUFFER 0x88EC
#define GL_NUM_EXTENSIONS 0x821D
#define GL_R8 0x8229
#define GL_RG 0x8227
#define GL_RED 0x1903
GLuint glCreateShader(GLenum); void glShaderSource(GLuint, GLsizei, const GLchar *const *, const GLint *);
void glCompileShader(GLuint); void glGetShaderiv(GLuint, GLenum, GLint *); void glGetShaderInfoLog(GLuint, GLsizei, GLsizei *, GLchar *);
void glDeleteShader(GLuint); GLuint glCreateProgram(void); void glAttachShader(GLuint, GLuint); void glBindAttribLocation(GLuint, GLuint, const GLchar *);
void glLinkProgram(GLuint); void glGetProgramiv(GLuint, GLenum, GLint *); void glGetProgramInfoLog(GLuint, GLsizei, GLsizei *, GLchar *);
void glUseProgram(GLuint); void glDeleteProgram(GLuint); GLint glGetUniformLocation(GLuint, const GLchar *); GLint glGetAttribLocation(GLuint, const GLchar *);
void glUniform1i(GLint, GLint); void glUniform1f(GLint, GLfloat); void glUniform2f(GLint, GLfloat, GLfloat); void glUniform3f(GLint, GLfloat, GLfloat, GLfloat);
void glUniform4f(GLint, GLfloat, GLfloat, GLfloat, GLfloat); void glUniform1fv(GLint, GLsizei, const GLfloat *); void glUniform2fv(GLint, GLsizei, const GLfloat *);
void glUniform3fv(GLint, GLsizei, const GLfloat *); void glUniform4fv(GLint, GLsizei, const GLfloat *);
void glUniformMatrix4fv(GLint, GLsizei, GLboolean, const GLfloat *);
void glGenTextures(GLsizei, GLuint *); void glDeleteTextures(GLsizei, const GLuint *); void glBindTexture(GLenum, GLuint);
void glActiveTexture(GLenum); void glTexImage2D(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *);
void glTexSubImage2D(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *);
void glTexParameteri(GLenum, GLenum, GLint); void glTexParameterf(GLenum, GLenum, GLfloat); void glGetTexParameteriv(GLenum, GLenum, GLint *);
void glPixelStorei(GLenum, GLint); void glGetIntegerv(GLenum, GLint *); const GLubyte *glGetString(GLenum);
void glGenFramebuffers(GLsizei, GLuint *); void glDeleteFramebuffers(GLsizei, const GLuint *); void glBindFramebuffer(GLenum, GLuint);
void glFramebufferTexture2D(GLenum, GLenum, GLenum, GLuint, GLint); GLenum glCheckFramebufferStatus(GLenum);
void glGenRenderbuffers(GLsizei, GLuint *); void glDeleteRenderbuffers(GLsizei, const GLuint *); void glBindRenderbuffer(GLenum, GLuint);
void glRenderbufferStorage(GLenum, GLenum, GLsizei, GLsizei); void glFramebufferRenderbuffer(GLenum, GLenum, GLenum, GLuint);
void glGenBuffers(GLsizei, GLuint *); void glDeleteBuffers(GLsizei, const GLuint *); void glBindBuffer(GLenum, GLuint);
void glBufferData(GLenum, GLsizeiptr, const void *, GLenum); void glBufferSubData(GLenum, GLintptr, GLsizeiptr, const void *);
void glEnableVertexAttribArray(GLuint); void glDisableVertexAttribArray(GLuint);
void glVertexAttribPointer(GLuint, GLint, GLenum, GLboolean, GLsizei, const void *);
void glVertexAttrib4f(GLuint, GLfloat, GLfloat, GLfloat, GLfloat); void glVertexAttrib2f(GLuint, GLfloat, GLfloat);
void glDrawArrays(GLenum, GLint, GLsizei); void glDrawElements(GLenum, GLsizei, GLenum, const void *);
void glViewport(GLint, GLint, GLsizei, GLsizei); void glScissor(GLint, GLint, GLsizei, GLsizei);
void glEnable(GLenum); void glDisable(GLenum); void glClearColor(GLfloat, GLfloat, GLfloat, GLfloat); void glClear(GLbitfield);
void glColorMask(GLboolean, GLboolean, GLboolean, GLboolean); void glBlendFunc(GLenum, GLenum); void glBlendFuncSeparate(GLenum, GLenum, GLenum, GLenum);
void glBlendEquation(GLenum); void glBlendEquationSeparate(GLenum, GLenum); void glDepthMask(GLboolean); void glDepthFunc(GLenum);
GLenum glGetError(void); void glFinish(void); void glFlush(void); void glReadPixels(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *);
void glCullFace(GLenum); void glFrontFace(GLenum); void glLineWidth(GLfloat); void glPolygonOffset(GLfloat, GLfloat);
void glGetShaderSource(GLuint, GLsizei, GLsizei*, GLchar*); void glMemoryBarrier(GLbitfield); void glHint(GLenum, GLenum);
typedef void (*GLDEBUGPROCKHR)(GLenum, GLenum, GLuint, GLenum, GLsizei, const GLchar *, const void *);
void glDebugMessageCallback(GLDEBUGPROCKHR, const void *);
/* constantes que algunos modulos usan y no estaban en este mock */
#ifndef GL_LUMINANCE
#define GL_LUMINANCE 0x1909
#define GL_LUMINANCE_ALPHA 0x190A
#define GL_RGB 0x1907
#define GL_UNSIGNED_SHORT_5_6_5 0x8363
#define GL_ALPHA 0x1906
#endif
