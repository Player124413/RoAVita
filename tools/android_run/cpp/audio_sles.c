/* Audio de baja latencia del port de Android: OpenSL ES (Android Simple Buffer Queue) mezclando en un
   hilo propio. El runtime de GameMaker trae su capa tipo OpenAL; aqui hay un mezclador ligero de voces
   PCM (16 bits estereo) que la capa de audio usa cuando el juego pide reproducir un sonido.
   Latencia: dos colas de 384 fotogramas (8 ms a 48 kHz) mas el bufer de salida; el hilo duerme en la
   cola de devolucion, no hace sondeo.
   Si el dispositivo no da audio (OpenSL no arranca), todo responde "no hay" y el juego sigue sin sonido. */
#include <SLES/OpenSLES.h>
#include <SLES/OpenSLES_Android.h>   /* SLAndroidSimpleBufferQueueItf, SLDataLocator_AndroidSimpleBufferQueue */
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <pthread.h>
#include "ar.h"

#define RATE 48000
#define CH 2
#define BUF_FRAMES 384             /* 8 ms */
#define NBUF 3
#define NVOC 32

typedef struct {
    const int16_t *pcm;            /* muestras entrelazadas (no se copian: apuntan al audio del juego) */
    uint32_t frames, pos;
    float gain, pan;
    int channels, loop, used, id;
} voice;

static SLObjectItf eng, mix, player;
static SLEngineItf engine;
static SLPlayItf play;
static SLAndroidSimpleBufferQueueItf queue;
static int ok, paused, running;
static int16_t bufs[NBUF][BUF_FRAMES * CH];
static volatile int cur_buf;
static voice voc[NVOC];
static float master = 1.0f;
static pthread_mutex_t vmu = PTHREAD_MUTEX_INITIALIZER;
static int voice_ids;

static void mix_block(int16_t *o, uint32_t frames) {
    memset(o, 0, frames * CH * sizeof(int16_t));
    pthread_mutex_lock(&vmu);
    for (int i = 0; i < NVOC; i++) {
        voice *v = &voc[i];
        if (!v->used || !v->pcm) continue;
        for (uint32_t f = 0; f < frames; f++) {
            if (v->pos >= v->frames) {
                if (!v->loop) { v->used = 0; break; }
                v->pos = 0;
            }
            float g = v->gain * master;
            if (v->channels == 1) {
                float l = v->pcm[v->pos] * g * (1.0f - (v->pan > 0 ? v->pan : 0));
                float r = v->pcm[v->pos] * g * (1.0f + (v->pan < 0 ? v->pan : 0));
                o[2 * f] = (int16_t)(o[2 * f] + (int)l);
                o[2 * f + 1] = (int16_t)(o[2 * f + 1] + (int)r);
            } else {
                o[2 * f] = (int16_t)(o[2 * f] + (int)(v->pcm[2 * v->pos] * g));
                o[2 * f + 1] = (int16_t)(o[2 * f + 1] + (int)(v->pcm[2 * v->pos + 1] * g));
            }
            v->pos++;
        }
    }
    pthread_mutex_unlock(&vmu);
}
static void bq_cb(SLAndroidSimpleBufferQueueItf bq, void *ctx) {
    (void)ctx;
    if (!running) return;
    int b = cur_buf;
    mix_block(bufs[b], BUF_FRAMES);
    cur_buf = (b + 1) % NBUF;
    (*bq)->Enqueue(bq, bufs[b], BUF_FRAMES * CH * sizeof(int16_t));
}
void ar_audio_init(void) {
    if (ok || !g_cfg.audio_enabled) return;
    if (slCreateEngine(&eng, 0, NULL, 0, NULL, 0) != SL_RESULT_SUCCESS) { ar_log("audio: sin motor OpenSL\n"); return; }
    (*eng)->Realize(eng, SL_BOOLEAN_FALSE);
    (*eng)->GetInterface(eng, SL_IID_ENGINE, &engine);
    (*engine)->CreateOutputMix(engine, &mix, 0, NULL, NULL);
    (*mix)->Realize(mix, SL_BOOLEAN_FALSE);
    SLDataLocator_AndroidSimpleBufferQueue lq = {SL_DATALOCATOR_ANDROIDSIMPLEBUFFERQUEUE, NBUF};
    SLDataFormat_PCM fmt = {SL_DATAFORMAT_PCM, CH, SL_SAMPLINGRATE_48, SL_PCMSAMPLEFORMAT_FIXED_16,
                            SL_PCMSAMPLEFORMAT_FIXED_16, SL_SPEAKER_FRONT_LEFT | SL_SPEAKER_FRONT_RIGHT, SL_BYTEORDER_LITTLEENDIAN};
    SLDataSource src = {&lq, &fmt};
    SLDataLocator_OutputMix lo = {SL_DATALOCATOR_OUTPUTMIX, mix};
    SLDataSink sink = {&lo, NULL};
    const SLInterfaceID ids[] = {SL_IID_PLAY, SL_IID_VOLUME, SL_IID_ANDROIDSIMPLEBUFFERQUEUE};
    const SLboolean req[] = {SL_BOOLEAN_TRUE, SL_BOOLEAN_FALSE, SL_BOOLEAN_TRUE};
    if ((*engine)->CreateAudioPlayer(engine, &player, &src, &sink, 3, ids, req) != SL_RESULT_SUCCESS) { ar_log("audio: sin reproductor\n"); return; }
    (*player)->Realize(player, SL_BOOLEAN_FALSE);
    (*player)->GetInterface(player, SL_IID_PLAY, &play);
    (*player)->GetInterface(player, SL_IID_ANDROIDSIMPLEBUFFERQUEUE, &queue);
    (*queue)->RegisterCallback(queue, bq_cb, NULL);
    for (int i = 0; i < NBUF; i++) mix_block(bufs[i], BUF_FRAMES);
    (*play)->SetPlayState(play, SL_PLAYSTATE_PLAYING);
    for (int i = 0; i < NBUF; i++) (*queue)->Enqueue(queue, bufs[i], BUF_FRAMES * CH * sizeof(int16_t));
    ok = 1; running = 1;
    ar_log("audio OpenSL: %d Hz, %d fotogramas por bufer (%d ms)\n", RATE, BUF_FRAMES, (BUF_FRAMES * 1000) / RATE);
}
void ar_audio_shutdown(void) {
    if (!ok) return;
    running = 0;
    (*play)->SetPlayState(play, SL_PLAYSTATE_STOPPED);
    (*player)->Destroy(player); (*mix)->Destroy(mix); (*eng)->Destroy(eng);
    ok = 0; player = mix = eng = NULL; play = 0;
}
void ar_audio_pause(int pause) {
    if (!ok) return;
    paused = pause;
    (*play)->SetPlayState(play, pause ? SL_PLAYSTATE_PAUSED : SL_PLAYSTATE_PLAYING);
}
int ar_audio_ok(void) { return ok; }

int ar_audio_play(const int16_t *pcm, uint32_t frames, int channels, int rate, int loop, float gain) {
    if (!ok || !pcm || !frames) return -1;
    (void)rate;  /* el mezclador trabaja a 48 kHz: el runtime resamplea si hace falta */
    pthread_mutex_lock(&vmu);
    int slot = -1;
    for (int i = 0; i < NVOC; i++) if (!voc[i].used) { slot = i; break; }
    if (slot < 0) {  /* voz mas vieja / mas avanzada */
        float worst = -1; for (int i = 0; i < NVOC; i++) {
            float k = (float)voc[i].pos / (float)(voc[i].frames ? voc[i].frames : 1);
            if (k > worst) { worst = k; slot = i; }
        }
    }
    voice *v = &voc[slot];
    v->pcm = pcm; v->frames = frames; v->pos = 0; v->gain = gain; v->pan = 0;
    v->channels = channels; v->loop = loop; v->used = 1; v->id = ++voice_ids;
    pthread_mutex_unlock(&vmu);
    return slot >= 0 ? slot : -1;
}
void ar_audio_voice_stop(int v) { if (v < 0 || v >= NVOC) return; pthread_mutex_lock(&vmu); voc[v].used = 0; pthread_mutex_unlock(&vmu); }
void ar_audio_voice_gain(int v, float g) { if (v < 0 || v >= NVOC) return; voc[v].gain = g; }
void ar_audio_voice_pan(int v, float p) { if (v < 0 || v >= NVOC) return; voc[v].pan = p < -1 ? -1 : p > 1 ? 1 : p; }
int ar_audio_voice_playing(int v) { return v >= 0 && v < NVOC && voc[v].used; }
void ar_audio_master(float g) { master = g < 0 ? 0 : g > 1 ? 1 : g; }
