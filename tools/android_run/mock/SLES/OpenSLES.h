/* Mock de OpenSL ES (NDK) para compilar en el host: solo lo que usa audio_sles.c. */
#pragma once
#include <stdint.h>
typedef int32_t SLresult;
typedef uint32_t SLuint32; typedef int32_t SLint32; typedef uint16_t SLuint16; typedef int16_t SLint16;
typedef uint8_t SLuint8; typedef int8_t SLint8; typedef int64_t SLint64; typedef uint64_t SLuint64;
typedef SLuint32 SLboolean; typedef SLint32 SLmillibel;
typedef struct SLInterfaceID_ *SLInterfaceID;
struct SLInterfaceID_ { int dummy; };
struct SLObjectItf_;
typedef const struct SLObjectItf_ * const *SLObjectItf;
#define SL_RESULT_SUCCESS 0
#define SL_BOOLEAN_FALSE 0
#define SL_BOOLEAN_TRUE 1
#define SL_PLAYSTATE_PAUSED 2
#define SL_PLAYSTATE_PLAYING 3
#define SL_PLAYSTATE_STOPPED 1
#define SL_SPEAKER_FRONT_LEFT 1
#define SL_SPEAKER_FRONT_RIGHT 2
#define SL_SAMPLINGRATE_48 48000000
#define SL_DATAFORMAT_PCM 1
#define SL_BYTEORDER_LITTLEENDIAN 2
#define SL_PCMSAMPLEFORMAT_FIXED_16 16
#define SL_DATALOCATOR_ANDROIDSIMPLEBUFFERQUEUE 0x800007BD
#define SL_DATALOCATOR_OUTPUTMIX 4
typedef struct SLDataFormat_PCM {
    SLuint32 formatType; SLuint32 numChannels; SLuint32 samplesPerSec; SLuint32 bitsPerSample;
    SLuint32 containerSize; SLuint32 channelMask; SLuint32 endianness;
} SLDataFormat_PCM;
typedef struct SLDataLocator_AndroidSimpleBufferQueue { SLuint32 locatorType; SLuint32 numBuffers; } SLDataLocator_AndroidSimpleBufferQueue;
typedef struct SLDataLocator_OutputMix { SLuint32 locatorType; SLObjectItf outputMix; } SLDataLocator_OutputMix;
typedef struct SLDataSource { void *pLocator; void *pFormat; } SLDataSource;
typedef struct SLDataSink { void *pLocator; void *pFormat; } SLDataSink;
struct SLObjectItf_ {
    SLresult (*Realize)(SLObjectItf, SLboolean);
    SLresult (*Resume)(SLObjectItf, SLboolean);
    SLresult (*GetState)(SLObjectItf, SLuint32 *);
    SLresult (*GetInterface)(SLObjectItf, SLInterfaceID, void *);
    SLresult (*Destroy)(SLObjectItf);
};
struct SLAndroidSimpleBufferQueueItf_;
typedef const struct SLAndroidSimpleBufferQueueItf_ * const *SLAndroidSimpleBufferQueueItf;
typedef void (*slBufferQueueCallback)(SLAndroidSimpleBufferQueueItf, void *);
struct SLAndroidSimpleBufferQueueItf_ {
    SLresult (*Enqueue)(SLAndroidSimpleBufferQueueItf, const void *, SLuint32);
    SLresult (*Clear)(SLAndroidSimpleBufferQueueItf);
    SLresult (*GetState)(SLAndroidSimpleBufferQueueItf, SLuint32 *);
    SLresult (*RegisterCallback)(SLAndroidSimpleBufferQueueItf, slBufferQueueCallback, void *);
};
struct SLPlayItf_;
typedef const struct SLPlayItf_ * const *SLPlayItf;
struct SLPlayItf_ {
    SLresult (*SetPlayState)(SLPlayItf, SLuint32);
    SLresult (*GetPlayState)(SLPlayItf, SLuint32 *);
    SLresult (*GetPosition)(SLPlayItf, SLuint32 *);
    SLresult (*RegisterCallback)(SLPlayItf, void (*)(SLPlayItf, void *), void *);
};
struct SLVolumeItf_;
typedef const struct SLVolumeItf_ * const *SLVolumeItf;
struct SLVolumeItf_ {
    SLresult (*SetVolumeLevel)(SLVolumeItf, SLmillibel);
    SLresult (*GetVolumeLevel)(SLVolumeItf, SLmillibel *);
    SLresult (*SetMute)(SLVolumeItf, SLboolean);
};
struct SLEngineItf_;
typedef const struct SLEngineItf_ * const *SLEngineItf;
struct SLEngineItf_ {
    SLresult (*CreateAudioPlayer)(SLEngineItf, SLObjectItf *, SLDataSource *, SLDataSink *, SLuint32, const SLInterfaceID *, const SLboolean *);
    SLresult (*CreateOutputMix)(SLEngineItf, SLObjectItf *, SLuint32, const SLInterfaceID *, const SLboolean *);
};
extern SLInterfaceID SL_IID_ENGINE;
extern SLInterfaceID SL_IID_PLAY;
extern SLInterfaceID SL_IID_VOLUME;
extern SLInterfaceID SL_IID_ANDROIDSIMPLEBUFFERQUEUE;
SLresult slCreateEngine(SLObjectItf *, SLuint32, const SLInterfaceID *, SLuint32, const SLboolean *, SLuint32);
