/* Arena de 32 bits, heap del juego, reservador de objetos, tiempo y utilidades comunes del port de Android.
   - arm64-v8a (64 bits): se reservan 4 GiB con mmap(PROT_NONE, MAP_NORESERVE). Cada pagina se compromete
     cuando el juego la pide con MAP_FIXED encima: la RAM real es solo la memoria viva del juego.
     P(a) = g_mem_base + a es una instruccion (add x0, x_base, w_addr, uxtw).
   - armeabi-v7a (32 bits): los punteros invitados ya son punteros reales; solo hay que dejar el heap.
   El heap del juego usa el mismo diseno que la Vita (pool.c): bloques con cabecera/pie de 16 bytes, listas
   por potencia de dos y fusion inmediata, pero dentro de la arena para que las direcciones sigan siendo de
   32 bits. Las reservas >= 8 MiB van a su propio bloque mmap dentro de la arena (data.win entero, paginas
   de textura), asi no fragmentan el pool. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/mman.h>
#include <unistd.h>
#include "ar.h"

#define ARENA_SIZE 0x100000000ull   /* 4 GiB */

/* --- arena --- */
static uint8_t *arena;         /* solo 32 bits: mismo valor que (uint8_t *)g_mem_base */
static size_t arena_next;      /* siguiente direccion libre para ar_arena_mmap (alineada a 64 KiB) */
static size_t arena_lowest;    /* primera direccion ya entregada (el sistema no mapea nada por debajo) */
static pthread_mutex_t arena_mu = PTHREAD_MUTEX_INITIALIZER;

int ar_arena_init(void) {
#if defined(__LP64__) || defined(_LP64)
    if (arena) return 0;
    void *p = mmap(NULL, (size_t)ARENA_SIZE, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (p == MAP_FAILED) { ar_log("arena: no se pudieron reservar 4 GiB (%s)\n", strerror(errno)); return -1; }
    g_mem_base = (uintptr_t)p;
    arena = (uint8_t *)p;
    /* las direcciones bajas de Windows (0x10000..) se dejan libres: el juego nunca mapea ahi y asi un
       puntero NULL+offset (0x10, 0x100) sigue siendo invalido */
    arena_next = 0x00010000u;
    arena_lowest = 0x00010000u;
    ar_log("arena de 32 bits en %p (4 GiB reservados, sin comprometer, pagina %zu KiB)\n", p,
           ar_arena_page() >> 10);
    return 0;
#else
    arena = NULL;  /* los punteros reales ya son de 32 bits */
    ar_log("sin arena virtual: armeabi-v7a usa direcciones reales de 32 bits\n");
    return 0;
#endif
}

/* Tamano de pagina real del sistema. En arm64 puede ser 4, 16 (Android 15+ en algunos SoC) o 64 KiB
   (algunos dispositivos de 64 bits). mmap exige que las direcciones esten alineadas a la pagina: usar
   una constante de 4096 en un dispositivo de 16 KiB deja MAP_FIXED cayendo en una direccion no alineada
   y el mapeo falla (o peor, pisa memoria ajena). Se consulta una vez. */
size_t ar_arena_page(void) {
    static size_t pg;
    if (!pg) {
#if defined(__LP64__) || defined(_LP64)
        long v = sysconf(_SC_PAGESIZE);
        pg = (v > 0) ? (size_t)v : 4096u;
        if (pg < 4096u) pg = 4096u;
        if (pg & (pg - 1)) pg = 65536u;   /* no es potencia de dos: no puede pasar, pero no arriesgamos */
#else
        pg = 4096u;
#endif
    }
    return pg;
}

size_t ar_arena_align(size_t n, size_t a) { return a ? (n + a - 1u) & ~(a - 1u) : n; }

/* Compromete [base+off, base+off+size) dentro de la arena. Devuelve el puntero del host o NULL. */
#if defined(__LP64__) || defined(_LP64)
static void *commit(uint32_t off, uint32_t size, int prot) {
    void *a = mmap(arena + off, size, prot, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED | MAP_NORESERVE, -1, 0);
    return a == MAP_FAILED ? NULL : a;
}
#endif

void *ar_arena_mmap(uint32_t size) {
    if (!size) return NULL;
#if defined(__LP64__) || defined(_LP64)
    /* 64 KiB es multiplo de 4, 16 y 64 KiB: vale para cualquier telefono actual. La pagina real se
       consulta igualmente (ar_arena_page) porque si algun dia hay paginas mayores esto no basta. */
    size_t pg = ar_arena_page() > 0x10000u ? ar_arena_page() : 0x10000u;
    if (size > 0xFFFFFFFFu - (uint32_t)pg) return NULL;   /* desbordaria un uint32_t */
    uint32_t sz = (uint32_t)ar_arena_align((size_t)size, pg);
    if (!arena && ar_arena_init()) return NULL;
    pthread_mutex_lock(&arena_mu);
    uint32_t off = (uint32_t)ar_arena_align(arena_next, pg);
    if ((uint64_t)off + sz >= ARENA_SIZE) { pthread_mutex_unlock(&arena_mu); ar_log("arena: llena (pedia %u KiB)\n", (unsigned)(sz >> 10)); return NULL; }
    if (!commit(off, sz, PROT_READ | PROT_WRITE)) { pthread_mutex_unlock(&arena_mu); ar_log("arena: mmap fallo en %08x+%u\n", (unsigned)off, (unsigned)sz); return NULL; }
    arena_next = (size_t)off + sz;
    pthread_mutex_unlock(&arena_mu);
    return arena + off;
#else
    size_t sz = ar_arena_align((size_t)size, 4096u);
    void *p = mmap(NULL, sz, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    return p == MAP_FAILED ? NULL : p;
#endif
}

void ar_arena_munmap(void *p, uint32_t size) {
    if (!p) return;
#if defined(__LP64__) || defined(_LP64)
    (void)size;
    /* las direcciones no se reutilizan (una direccion vieja nunca apunta a memoria nueva), asi que basta
       con devolver las paginas fisicas al sistema */
    munmap(p, ((size_t)size + 0xFFFFu) & ~0xFFFFu);
#else
    munmap(p, ((size_t)size + 0xFFFFu) & ~0xFFFFu);
#endif
}

/* --- pool del heap del juego (mismo diseno que tools/vita_run/pool.c) --- */
#define NBIN 64
#define PREV_USED 1u
#define USED 2u
#define SZ(h) ((h) & ~15u)
typedef struct fb { uint32_t head; struct fb *prev, *next; } fb;
static fb *bins[NBIN];
static uint32_t used_bytes, peak;
static pthread_mutex_t heap_mu = PTHREAD_MUTEX_INITIALIZER;

static int bin_of(uint32_t s) { int k = 31 - __builtin_clz(s | 16u) - 4 + (s >> ((31 - __builtin_clz(s | 16u)) - 4) & 1); return k < 0 ? 0 : k >= NBIN ? NBIN - 1 : k; }
static void put_foot(uint8_t *b, uint32_t s) { memcpy(b + s - 4, &s, 4); }
static void unlink_(fb *f) {
    if (f->prev) f->prev->next = f->next; else bins[bin_of(SZ(f->head))] = f->next;
    if (f->next) f->next->prev = f->prev;
}
static void link_(fb *f) {
    int k = bin_of(SZ(f->head));
    f->prev = NULL; f->next = bins[k]; if (bins[k]) bins[k]->prev = f; bins[k] = f;
}
static void set_prev_used(uint8_t *b, int u) {  /* en el bloque siguiente (como mucho, el centinela) */
    uint32_t h; memcpy(&h, b, 4); h = u ? (h | PREV_USED) : (h & ~PREV_USED); memcpy(b, &h, 4);
}
static int pool_add(void *a, void *b) {
    uint8_t *l = (uint8_t *)(((uintptr_t)a + 15) & ~(uintptr_t)15);
    uint8_t *h = (uint8_t *)((uintptr_t)b & ~(uintptr_t)15);
    if (h - l < 64) return 0;
    uint32_t s = (uint32_t)(h - l) - 16, sent = 16u | USED;  /* centinela usado; su anterior esta libre */
    memcpy(h - 16, &sent, 4);
    fb *f = (fb *)l; f->head = s | PREV_USED; put_foot(l, s); link_(f);
    return 1;
}
void ar_heap_add_region(void *lo, void *hi);   /* mods/arena: anadir zonas propias */
void ar_heap_add_region(void *lo, void *hi) { pthread_mutex_lock(&heap_mu); pool_add(lo, hi); pthread_mutex_unlock(&heap_mu); }

#define BIG (8u << 20)
static void *pool_alloc(uint32_t n) {
    uint32_t s = (n + 16 + 15) & ~15u; if (s < 32) s = 32;
    int k0 = bin_of(s);
    for (int pass = 0; pass < 2; pass++)
    for (int k = k0; k < (pass ? k0 + 1 : NBIN); k++) {
        int left = !pass && k == k0 && k < NBIN - 1 ? 8 : 0x7FFFFFFF;
        for (fb *f = bins[k]; f && left--; f = f->next) {
            uint32_t fs = SZ(f->head);
            if (fs < s) continue;
            unlink_(f);
            uint8_t *b = (uint8_t *)f;
            uint32_t pu = f->head & PREV_USED;
            if (fs - s >= 32) {  /* partir: el resto sigue libre */
                fb *r = (fb *)(b + s); r->head = (fs - s) | PREV_USED; put_foot((uint8_t *)r, fs - s); link_(r);
                f->head = s | USED | pu;
            } else { s = fs; f->head = s | USED | pu; set_prev_used(b + s, 1); }
            used_bytes += s; if (used_bytes > peak) peak = used_bytes;
            return b + 16;
        }
    }
    return NULL;
}
static void pool_free(void *p) {
    uint8_t *b = (uint8_t *)p - 16;
    uint32_t h; memcpy(&h, b, 4);
    uint32_t s = SZ(h);
    used_bytes -= s;
    {  /* unir con el siguiente si esta libre (el centinela siempre esta usado) */
        uint8_t *nx = b + s; uint32_t nh; memcpy(&nh, nx, 4);
        if (!(nh & USED)) { unlink_((fb *)nx); s += SZ(nh); }
    }
    if (!(h & PREV_USED)) {  /* unir con el anterior si esta libre (su pie da su tamano) */
        uint32_t ps; memcpy(&ps, b - 4, 4);
        b -= ps; uint32_t ph; memcpy(&ph, b, 4); unlink_((fb *)b); s += ps; h = ph;
    }
    fb *f = (fb *)b; f->head = s | (h & PREV_USED); put_foot(b, s); link_(f);
    set_prev_used(b + s, 0);
}

/* cabecera de 16 bytes de ar_heap_alloc: [-16] tipo (0 pool, 1 bloque mmap grande),
   [-12] tamano del bloque, [-8] tamano pedido (HeapSize lo devuelve exacto) */
static uint32_t heap_live;
static uint32_t heap_alloc(uint32_t n, int zero) {
    if (!n) n = 1;
    uint8_t *p = NULL;
    uint32_t t = 0;
    if (n >= BIG || !arena) {  /* bloque propio; con 32 bits directos el heap del sistema va sobrado */
        if (!arena) {
            p = zero ? calloc(1, (size_t)n + 16) : malloc((size_t)n + 16);
            if (!p) return 0;
            t = 2;
        } else {
            p = ar_arena_mmap(n + 16);
            if (!p) return 0;
            if (zero) memset(p, 0, (size_t)n + 16);
            t = 1;
        }
    } else {
        pthread_mutex_lock(&heap_mu);
        p = pool_alloc(n + 16);
        if (!p) {  /* sin hueco: zona nueva de 16 MiB (o lo que haga falta) */
            uint32_t z = n + 16 < (16u << 20) ? (16u << 20) : n + 16;
            void *blk = ar_arena_mmap(z);
            if (blk && pool_add(blk, (uint8_t *)blk + z)) { ar_log("  heap: +%u KiB\n", (unsigned)(z >> 10)); p = pool_alloc(n + 16); }
        }
        pthread_mutex_unlock(&heap_mu);
        if (!p) return 0;
        if (zero) memset(p, 0, (size_t)n + 16);
    }
    memcpy(p, &t, 4); memcpy(p + 4, &n, 4); memcpy(p + 12, &n, 4);
    heap_live += n;
    return W32(p + 16);
}
uint32_t ar_heap_alloc(uint32_t n, int zero) { return heap_alloc(n, zero); }
void ar_heap_free(uint32_t a) {
    if (!a) return;
    uint8_t *p = (uint8_t *)P(a) - 16; uint32_t t; memcpy(&t, p, 4);
    uint32_t n; memcpy(&n, p + 12, 4);
    heap_live -= n;
    if (t == 1) ar_arena_munmap(p, n + 16);
    else if (t == 2) free(p);
    else { pthread_mutex_lock(&heap_mu); pool_free(p); pthread_mutex_unlock(&heap_mu); }
}
uint32_t ar_heap_size(uint32_t a) { uint32_t n; memcpy(&n, (uint8_t *)P(a) - 4, 4); return n; }
uint32_t ar_heap_live_bytes(void) { return heap_live; }
uint32_t ar_heap_peak_bytes(void) { return peak; }

/* Reservador de objetos pequenos (COM y cadenas): mismas funciones, con nombre propio para poder cambiar
   la politica sin tocar las llamadas */
uint32_t ar_obj_alloc(uint32_t n) { return ar_heap_alloc(n, 0); }
void ar_obj_free(uint32_t a, uint32_t n) { (void)n; ar_heap_free(a); }

/* --- identificadores de Windows --- */
#define NH 512
static ar_handle handles[NH];
uint32_t ar_handle_new(int type) {
    for (int i = 1; i < NH; i++)
        if (handles[i].type == AH_FREE) { memset(&handles[i], 0, sizeof handles[i]); handles[i].type = type; return 0x1000u + 4u * (uint32_t)i; }
    ar_log("tabla de identificadores llena\n");
    return 0;
}
ar_handle *ar_handle_get(uint32_t h, int type) {
    uint32_t i = (h - 0x1000u) >> 2;
    if (h < 0x1000u || (h & 3) || i >= NH || handles[i].type == AH_FREE) return NULL;
    if (type && handles[i].type != type) return NULL;
    return &handles[i];
}
void ar_handle_free(uint32_t h) { ar_handle *v = ar_handle_get(h, 0); if (v) v->type = AH_FREE; }

/* --- texto UTF-16LE <-> UTF-8 (con cp1252 para los bytes de Windows-1252) --- */
static const uint16_t CP1252[32] = {0x20AC, 0x81, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030,
    0x0160, 0x2039, 0x0152, 0x8D, 0x017D, 0x8F, 0x90, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
    0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x9D, 0x017E, 0x0178};
void ar_w2u8(uint32_t w, char *out, int max) {
    int i = 0;
    if (!w) { if (max > 0) out[0] = 0; return; }
    for (const uint16_t *s = P(w); *s && i < max - 4; s++) {
        uint32_t c = *s;
        if (c >= 0xD800 && c < 0xDC00) {  /* par subrogado */
            uint32_t d = s[1];
            if (d >= 0xDC00 && d < 0xE000) {
                c = 0x10000u + ((c - 0xD800) << 10) + (d - 0xDC00); s++;
                out[i++] = (char)(0xF0 | (c >> 18)); out[i++] = (char)(0x80 | ((c >> 12) & 63));
                out[i++] = (char)(0x80 | ((c >> 6) & 63)); out[i++] = (char)(0x80 | (c & 63));
            } else out[i++] = '?';
        } else if (c < 0x80) out[i++] = (char)c;
        else if (c < 0x800) { out[i++] = (char)(0xC0 | (c >> 6)); out[i++] = (char)(0x80 | (c & 63)); }
        else if (c >= 0x80 && c < 0xA0) { uint32_t u = CP1252[c - 0x80];  /* el byte venia de cp1252 */
            out[i++] = (char)(0xC0 | (u >> 6)); out[i++] = (char)(0x80 | (u & 63)); }
        else { out[i++] = (char)(0xE0 | (c >> 12)); out[i++] = (char)(0x80 | ((c >> 6) & 63)); out[i++] = (char)(0x80 | (c & 63)); }
    }
    out[i] = 0;
}
void ar_u82w(const char *u8, uint32_t w, int max) {
    int i = 0;
    const unsigned char *s = (const unsigned char *)u8;
    while (*s && i < max - 2) {
        uint32_t c = *s;
        if (c < 0x80) s++;
        else if ((c & 0xE0) == 0xC0 && (s[1] & 0xC0) == 0x80) { c = ((c & 31) << 6) | (s[1] & 63); s += 2; }
        else if ((c & 0xF0) == 0xE0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80) { c = ((c & 15) << 12) | ((s[1] & 63) << 6) | (s[2] & 63); s += 3; }
        else if ((c & 0xF8) == 0xF0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80 && (s[3] & 0xC0) == 0x80) {
            c = ((c & 7) << 18) | ((s[1] & 63) << 12) | ((s[2] & 63) << 6) | (s[3] & 63); s += 4;
            if (c >= 0x10000) { c -= 0x10000; ((uint16_t *)P(w))[i++] = (uint16_t)(0xD800 + (c >> 10)); c = 0xDC00 + (c & 1023); }
        } else { s++; c = '?'; }
        ((uint16_t *)P(w))[i++] = (uint16_t)c;
    }
    ((uint16_t *)P(w))[i] = 0;
}
