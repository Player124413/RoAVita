#pragma once
#include <EGL/egl.h>
#define EGL_PLATFORM_ANDROID_KHR 0x3141
#define EGL_OPENGL_ES3_BIT_KHR 0x0040
#define EGL_IMAGE_PRESERVED_KHR 0x30D2
typedef void *EGLImageKHR;
EGLImageKHR eglCreateImageKHR(EGLDisplay, EGLContext, EGLenum, EGLClientBuffer, const EGLint *);
EGLBoolean eglDestroyImageKHR(EGLDisplay, EGLImageKHR);
typedef EGLDisplay (*PFNEGLGETPLATFORMDISPLAYEXTPROC)(EGLenum, void *, const EGLint *);
#endif
