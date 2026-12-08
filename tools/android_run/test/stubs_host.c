/* Stubs del host para las pruebas: GL, OpenSL y las 12 funciones de efectos que sustituye port_opts.c.
/* GL/SLES/compartido: todo lo que la capa nativa espera del exterior en este enlace de prueba */
#include <stdint.h>
#include <android/log.h>
#include <GLES3/gl3.h>
#include <SLES/OpenSLES.h>
#include "x86rt.h"
uint64_t orig_560d1f0(uint32_t a, uint32_t b, uint32_t c) { (void)a;(void)b;(void)c; return 0; }
#define F(a) uint64_t f_##a(uint32_t a1, uint32_t b, uint32_t c) { (void)a1;(void)b;(void)c; return 0; }
F(46c8250) F(46d0780) F(46d81f0) F(46d9ee0) F(38a6f80) F(3fec310) F(3ffe270) F(3d27d20) F(3d323b0) F(3cc65f0) F(3cc6ee0) F(38aa1e0)
void glBlendFunc(GLenum a, GLenum b) { (void)a; (void)b; }
void glBlendEquation(GLenum a) { (void)a; }
static struct SLInterfaceID_ IID_ENGINE_V, IID_PLAY_V, IID_VOLUME_V, IID_BQ_V;
SLInterfaceID SL_IID_ENGINE = &IID_ENGINE_V, SL_IID_PLAY = &IID_PLAY_V, SL_IID_VOLUME = &IID_VOLUME_V, SL_IID_ANDROIDSIMPLEBUFFERQUEUE = &IID_BQ_V;
SLresult slCreateEngine(SLObjectItf *a, SLuint32 b, const SLInterfaceID *c, SLuint32 d, const SLboolean *e, SLuint32 f) {
    (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; return 1;
}
/* GL: sin contexto, todo es inerte */
void glGenTextures(GLsizei n, GLuint *t) { static GLuint id = 1; for (GLsizei i = 0; i < n; i++) t[i] = id++; }
void glDeleteTextures(GLsizei n, const GLuint *t) { (void)n; (void)t; }
void glBindTexture(GLenum a, GLuint b) { (void)a; (void)b; }
void glTexImage2D(GLenum a, GLint b, GLint c, GLsizei d, GLsizei e, GLint f, GLenum g, GLenum h, const void *i) { (void)a;(void)b;(void)c;(void)d;(void)e;(void)f;(void)g;(void)h;(void)i; }
void glTexSubImage2D(GLenum a, GLint b, GLint c, GLint d, GLsizei e, GLsizei f, GLenum g, GLenum h, const void *i) { (void)a;(void)b;(void)c;(void)d;(void)e;(void)f;(void)g;(void)h;(void)i; }
void glTexParameteri(GLenum a, GLenum b, GLint c) { (void)a;(void)b;(void)c; }
void glPixelStorei(GLenum a, GLint b) { (void)a;(void)b; }
const GLubyte *glGetString(GLenum n) { (void)n; return (const GLubyte *)"mock"; }
GLuint glCreateShader(GLenum k) { return k; } void glShaderSource(GLuint a, GLsizei b, const GLchar *const *c, const GLint *d) { (void)a;(void)b;(void)c;(void)d; }
void glCompileShader(GLuint a) { (void)a; } void glGetShaderiv(GLuint a, GLenum b, GLint *c) { (void)a;(void)b; *c = 1; }
void glGetShaderInfoLog(GLuint a, GLsizei b, GLsizei *c, GLchar *d) { (void)a;(void)b;(void)c;(void)d; }
GLuint glCreateProgram(void) { return 1; } void glAttachShader(GLuint a, GLuint b) { (void)a;(void)b; }
void glBindAttribLocation(GLuint a, GLuint b, const GLchar *c) { (void)a;(void)b;(void)c; }
void glLinkProgram(GLuint a) { (void)a; } void glGetProgramiv(GLuint a, GLenum b, GLint *c) { (void)a;(void)b; *c = 1; }
void glUseProgram(GLuint a) { (void)a; } GLint glGetUniformLocation(GLuint a, const GLchar *b) { (void)a;(void)b; return 0; }
void glUniform1i(GLint a, GLint b) { (void)a;(void)b; } void glUniform1f(GLint a, GLfloat b) { (void)a;(void)b; }
void glUniform2f(GLint a, GLfloat b, GLfloat c) { (void)a;(void)b;(void)c; }
void glUniform4f(GLint a, GLfloat b, GLfloat c, GLfloat d, GLfloat e) { (void)a;(void)b;(void)c;(void)d;(void)e; }
void glUniform1fv(GLint a, GLsizei b, const GLfloat *c) { (void)a;(void)b;(void)c; }
void glUniform2fv(GLint a, GLsizei b, const GLfloat *c) { (void)a;(void)b;(void)c; }
void glUniform3fv(GLint a, GLsizei b, const GLfloat *c) { (void)a;(void)b;(void)c; }
void glUniform4fv(GLint a, GLsizei b, const GLfloat *c) { (void)a;(void)b;(void)c; }
void glUniformMatrix4fv(GLint a, GLsizei b, GLboolean c, const GLfloat *d) { (void)a;(void)b;(void)c;(void)d; }
void glActiveTexture(GLenum a) { (void)a; } void glGenFramebuffers(GLsizei a, GLuint *b) { static GLuint f = 100; for (GLsizei i = 0; i < a; i++) b[i] = f++; }
void glBindFramebuffer(GLenum a, GLuint b) { (void)a;(void)b; } void glFramebufferTexture2D(GLenum a, GLenum b, GLenum c, GLuint d, GLint e) { (void)a;(void)b;(void)c;(void)d;(void)e; }
GLenum glCheckFramebufferStatus(GLenum a) { (void)a; return GL_FRAMEBUFFER_COMPLETE; }
void glDeleteFramebuffers(GLsizei a, const GLuint *b) { (void)a;(void)b; }
void glDisable(GLenum a) { (void)a; } void glEnable(GLenum a) { (void)a; } void glClearColor(GLfloat a, GLfloat b, GLfloat c, GLfloat d) { (void)a;(void)b;(void)c;(void)d; }
void glClear(GLbitfield a) { (void)a; } void glViewport(GLint a, GLint b, GLsizei c, GLsizei d) { (void)a;(void)b;(void)c;(void)d; }
void glScissor(GLint a, GLint b, GLsizei c, GLsizei d) { (void)a;(void)b;(void)c;(void)d; }
void glBlendFuncSeparate(GLenum a, GLenum b, GLenum c, GLenum d) { (void)a;(void)b;(void)c;(void)d; }
void glBlendEquationSeparate(GLenum a, GLenum b) { (void)a;(void)b; }
void glColorMask(GLboolean a, GLboolean b, GLboolean c, GLboolean d) { (void)a;(void)b;(void)c;(void)d; }
void glDrawArrays(GLenum a, GLint b, GLsizei c) { (void)a;(void)b;(void)c; }
void glEnableVertexAttribArray(GLuint a) { (void)a; } void glDisableVertexAttribArray(GLuint a) { (void)a; }
void glVertexAttribPointer(GLuint a, GLint b, GLenum c, GLboolean d, GLsizei e, const void *f) { (void)a;(void)b;(void)c;(void)d;(void)e;(void)f; }
void glVertexAttrib4f(GLuint a, GLfloat b, GLfloat c, GLfloat d, GLfloat e) { (void)a;(void)b;(void)c;(void)d;(void)e; }
void glVertexAttrib2f(GLuint a, GLfloat b, GLfloat c) { (void)a;(void)b;(void)c; }
