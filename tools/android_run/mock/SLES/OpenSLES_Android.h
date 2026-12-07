/* Mock de SLES/OpenSLES_Android.h del NDK: en el NDK real, la cola de buffers Android y sus constantes
   NO estan en SLES/OpenSLES.h, sino aqui (por eso audio_sles.c incluye los dos). */
#pragma once
#include <SLES/OpenSLES.h>
#define SL_DATALOCATOR_ANDROIDSIMPLEBUFFERQUEUE 0x800007BD
typedef struct SLDataLocator_AndroidSimpleBufferQueue { SLuint32 locatorType; SLuint32 numBuffers; } SLDataLocator_AndroidSimpleBufferQueue;
struct SLAndroidSimpleBufferQueueItf_;
typedef const struct SLAndroidSimpleBufferQueueItf_ * const *SLAndroidSimpleBufferQueueItf;
typedef void (*slBufferQueueCallback)(SLAndroidSimpleBufferQueueItf, void *);
struct SLAndroidSimpleBufferQueueItf_ {
    SLresult (*Enqueue)(SLAndroidSimpleBufferQueueItf, const void *, SLuint32);
    SLresult (*Clear)(SLAndroidSimpleBufferQueueItf);
    SLresult (*GetState)(SLAndroidSimpleBufferQueueItf, SLuint32 *);
    SLresult (*RegisterCallback)(SLAndroidSimpleBufferQueueItf, slBufferQueueCallback, void *);
};
