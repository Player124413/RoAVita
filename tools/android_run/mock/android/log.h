#pragma once
#include <stdarg.h>
#include <stdio.h>
enum { ANDROID_LOG_UNKNOWN=0, ANDROID_LOG_DEFAULT, ANDROID_LOG_VERBOSE, ANDROID_LOG_DEBUG, ANDROID_LOG_INFO, ANDROID_LOG_WARN, ANDROID_LOG_ERROR, ANDROID_LOG_FATAL };
static inline int __android_log_print(int p, const char *t, const char *f, ...) { (void)p; fprintf(stderr, "[%s] ", t); va_list a; va_start(a, f); vfprintf(stderr, f, a); va_end(a); return 0; }
static inline int __android_log_write(int p, const char *t, const char *s) { (void)p; fprintf(stderr, "[%s] %s", t, s); return 0; }
