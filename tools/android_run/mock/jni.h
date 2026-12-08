/* Mock de jni.h: solo los tipos y funciones que usa main_jni.c (sustituye al del NDK en el PC). */
#pragma once
#include <stdint.h>
typedef int8_t jboolean; typedef int8_t jbyte; typedef int16_t jshort; typedef int32_t jint; typedef int64_t jlong;
typedef float jfloat; typedef double jdouble; typedef void *jobject; typedef void *jclass; typedef void *jstring; typedef void *jarray;
struct JavaVM_;
typedef const struct JNINativeInterface_ *JNIEnv;
typedef struct JNINativeInterface_ {
    const char *(*GetStringUTFChars)(JNIEnv *, jstring, jboolean *);
    void (*ReleaseStringUTFChars)(JNIEnv *, jstring, const char *);
    jstring (*NewStringUTF)(JNIEnv *, const char *);
    int (*GetJavaVM)(JNIEnv *, struct JavaVM_ **);
} JNINativeInterface;
typedef struct JavaVM_ { int (*DestroyJavaVM)(struct JavaVM_ *); } JavaVM;
#define JNIEXPORT
#define JNICALL
#define JNI_VERSION_1_6 0x00010006
#define JNI_TRUE 1
#define JNI_FALSE 0
JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM *, void *);
