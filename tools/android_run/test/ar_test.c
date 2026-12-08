/* Pruebas del port de Android en el host: arena de 4 GiB, heap, VFS de mods, entrada (mando/tactil),
   tabla COM y compatibilidad de rutas de Windows. Se compila con gcc en x86_64 Linux:
     cc -O2 -Wall -D__ANDROID__ -I tools -I tools/android_run/cpp -I <mock ndk> tools/android_run/test/ar_test.c \
        tools/android_run/cpp/runtime.c tools/android_run/cpp/arena.c tools/android_run/cpp/mods.c \
        tools/android_run/cpp/input.c tools/android_run/cpp/port_opts.c tools/android_run/cpp/com_tables.c \
        tools/android_run/cpp/com.c tools/android_run/cpp/gfx_gles.c tools/android_run/cpp/audio_sles.c \
        tools/android_run/cpp/imports_*.c -o work/ar_test
   o con: python3 tools/android_run/test/run_tests.py   (crea los mocks y compila) */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <ucontext.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include <sys/stat.h>
#include <unistd.h>
/* la prueba ESCRIBE g_delta (ver imgload.c): x86rt.h la declara const para los que solo leen */
#define X86_DELTA_RW
#include <android/log.h>
#include <GLES3/gl3.h>
#include <SLES/OpenSLES.h>
#include "ar.h"
#include "ar_internal.h"
#include "imgload.h"
int ar_workshop_count(void);
const char *ar_workshop_name(int i);
uint64_t imp_d3d11_D3D11CreateDevice(uint32_t, uint32_t, uint32_t);

extern uintptr_t g_mem_base;
extern uint32_t g_delta;
static int fails, checks;
int main(void);

#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FALLO linea %d: %s\n", __LINE__, #c); } } while (0)

/* stubs de GL: la capa nativa llama a gfx pero aqui no hay contexto */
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

/* --- imagen minima de PE para probar imgload (no deriva del juego) --- */
static uint32_t wr32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); return v; }
static void wr16(uint8_t *p, uint16_t v) { memcpy(p, &v, 2); }
static void build_pe(uint8_t *b, uint32_t *size) {
    memset(b, 0, 0x4000);
    b[0] = 'M'; b[1] = 'Z';
    wr32(b + 0x3C, 0x80);
    memcpy(b + 0x80, "PE\0\0", 4);
    wr16(b + 0x86, 3);            /* 3 secciones: .text .rdata .data */
    wr16(b + 0x94, 0xE0);         /* SizeOfOptionalHeader */
    uint32_t opt = 0x98;
    wr32(b + opt + 16, 0x1000);   /* AddressOfEntryPoint */
    wr32(b + opt + 28, 0x400000); /* ImageBase */
    wr32(b + opt + 56, 0x4000);   /* SizeOfImage */
    wr32(b + opt + 60, 0x400);    /* SizeOfHeaders */
    wr32(b + opt + 96 + 5 * 8, 0x3100);      /* .reloc RVA (DataDirectory[5]): dentro de .data, VA 0x3100 */
    wr32(b + opt + 96 + 5 * 8 + 4, 12);      /* .reloc tamano */
    struct { const char *n; uint32_t vsz, va, rsz, ro; } sec[3] = {
        {".text", 0x1000, 0x1000, 0x1000, 0x400},
        {".rdata", 0x1000, 0x2000, 0x1000, 0x1400},
        {".data", 0x1000, 0x3000, 0x1000, 0x2400},   /* ojo: .reloc cae en .data en este PE de prueba */
    };
    for (int i = 0; i < 3; i++) {
        uint8_t *s = b + opt + 0xE0 + 40 * i;
        memcpy(s, sec[i].n, strlen(sec[i].n));
        wr32(s + 8, sec[i].vsz); wr32(s + 12, sec[i].va); wr32(s + 16, sec[i].rsz); wr32(s + 20, sec[i].ro);
    }
    /* seccion .data en VMA 0x3000: aqui va el bloque de reubicacion y un puntero a 0x401000 (codigo) */
    wr32(b + 0x2410, 0x401000);  /* VA 0x3010 (.data): el puntero que se reubicara */
    wr32(b + 0x2500, 0x3000);    /* VA 0x3100: bloque .reloc -> pagina 0x3000 */
    wr32(b + 0x2504, 12);        /* 12 bytes = 1 entrada HIGHLOW (3 << 12 | 0x10) */
    wr16(b + 0x2508, 0x3010);
    *size = 0x4000;
}
static uint8_t *alloc_img_test(uint32_t n);
static void test_imgload(void) {
    uint8_t *b = malloc(0x4000);
    uint32_t n;
    build_pe(b, &n);
    static img_info img;
    img.skip_text = 1;
    int e = img_load(b, n, alloc_img_test, &img);
    CHECK(e == 0);
    CHECK(img.base0 == 0x400000 && img.size == 0x4000);
    CHECK(img.entry == 0x401000);
    CHECK(img.text_lo == 0x401000 && img.text_hi == 0x402000);
    CHECK(img.nrelocs == 1);
    /* el puntero de la seccion .data (RVA 0x3000 + 0x10) apunta ahora a la imagen cargada: delta aplicado */
    uint32_t delta = W32(img.base) - 0x400000;
    uint32_t val; memcpy(&val, img.base + 0x3010, 4);
    CHECK(val == 0x401000 + delta);
    /* .text no se ha leido: sigue a cero */
    CHECK(img.base[0x1000] == 0);
    free(b);
}
static uint8_t *alloc_img_test(uint32_t n) { return calloc(1, n); }

/* --- mods de prueba --- */
static void wr(const char *p, const char *txt) { FILE *f = fopen(p, "wb"); if (f) { fputs(txt, f); fclose(f); } }
static void mkd(const char *p) { mkdir(p, 0777); }

static void test_arena(void) {
    CHECK(ar_arena_init() == 0);
    void *a = ar_arena_mmap(0x00010000);
    CHECK(a != NULL);
    memset(a, 0x5A, 0x10000);
#if defined(__LP64__) || defined(_LP64)
    CHECK((uintptr_t)a >= g_mem_base && (uintptr_t)a < g_mem_base + 0x100000000ull);
    /* dos asignaciones distintas no se pisan */
    void *b = ar_arena_mmap(0x00010000);
    CHECK(b != NULL && b != a);
    memset(b, 0xA5, 0x10000);
    CHECK(((uint8_t *)a)[0] == 0x5A && ((uint8_t *)b)[0] == 0xA5);
#endif
    ar_arena_munmap(a, 0x00010000);
}
static void test_heap(void) {
    uint32_t a = ar_heap_alloc(64, 1), b = ar_heap_alloc(4096, 0), c = ar_heap_alloc(9u << 20, 0);
    CHECK(a && b && c);
    CHECK(((uint8_t *)P(a))[0] == 0 && ((uint8_t *)P(a))[63] == 0);  /* zero */
    CHECK(ar_heap_size(a) == 64 && ar_heap_size(b) == 4096);
    uint32_t big = ar_heap_alloc(20u << 20, 0);
    CHECK(big != 0);
    memset(P(big), 0x11, 20u << 20);
    CHECK(((uint8_t *)P(big))[10u << 20] == 0x11);
    ar_heap_free(c); ar_heap_free(big);
    uint32_t before = ar_heap_live_bytes();
    ar_heap_free(a); ar_heap_free(b);
    CHECK(ar_heap_live_bytes() < before);
    /* muchas reservas y liberaciones: sin fugas ni corrupcion */
    uint32_t v[256];
    for (int i = 0; i < 256; i++) { v[i] = ar_heap_alloc((uint32_t)(16 + i * 37), 1); CHECK(v[i] != 0); }
    for (int i = 0; i < 256; i += 2) ar_heap_free(v[i]);
    for (int i = 1; i < 256; i += 2) { CHECK(ar_heap_size(v[i]) == (uint32_t)(16 + i * 37)); }
    for (int i = 1; i < 256; i += 2) ar_heap_free(v[i]);
}
/* gdb no esta en la imagen: estas dos ayudas dicen donde se cae */
static void on_segv(int sig, siginfo_t *si, void *uc) {
    (void)sig; ucontext_t *u = uc;
    printf("\nSEGV en main+0x%llx (direccion %p)\n", (unsigned long long)((intptr_t)u->uc_mcontext.gregs[REG_RIP] - (intptr_t)(uintptr_t)main), si->si_addr);
    _exit(2);
}
static void test_text(void) {
    uint32_t w = ar_heap_alloc(512, 1);
    char u[512];
    ar_u82w("Rivals of Aether: ¡Aether!", w, 256);
    ar_w2u8(w, u, sizeof u);
    CHECK(!strcmp(u, "Rivals of Aether: ¡Aether!"));
    ar_u82w("ñandú €", w, 256);
    ar_w2u8(w, u, sizeof u);
    CHECK(!strcmp(u, "ñandú €"));
    ar_heap_free(w);
}

/* La CRT del juego pide estas al arrancar: si falta una, no arranca (ni en Windows ni aqui).
   Convenio de las importaciones: ARG(i) = LD32(esp + 4 + 4i), RET(n) deja g_esp. */
#define IMPDECL(n) uint64_t imp_KERNEL32_##n(uint32_t, uint32_t, uint32_t)
IMPDECL(GetStartupInfoW); IMPDECL(GetCommandLineW); IMPDECL(GetCommandLineA);
IMPDECL(GetStdHandle); IMPDECL(GetEnvironmentStringsW);
IMPDECL(MultiByteToWideChar); IMPDECL(WideCharToMultiByte); IMPDECL(GetStringTypeW);
IMPDECL(InitializeSListHead);
/* el "esp" y los argumentos tienen que estar en la arena: ARG(i) lee con P(), no con punteros del host */
static uint64_t impcall(uint64_t (*f)(uint32_t, uint32_t, uint32_t), int nargs, ...) {
    uint32_t stk = ar_heap_alloc(64, 1);
    va_list ap; va_start(ap, nargs);
    for (int i = 0; i < nargs; i++) ST32(stk + 4u + 4u * (uint32_t)i, va_arg(ap, uint32_t));
    va_end(ap);
    g_esp = 0;
    uint64_t r = f(stk, 0, 0);
    ar_heap_free(stk);
    return r;
}
static void test_boot_imports(void) {
    uint32_t si = ar_heap_alloc(128, 1);
    impcall(imp_KERNEL32_GetStartupInfoW, 1, si);
    CHECK(LD32(si) == 68);                              /* cb del STARTUPINFO */
    /* GetCommandLineW/A: cadenas de 32 bits dentro de la arena, no direcciones del host */
    uint32_t cw = (uint32_t)impcall(imp_KERNEL32_GetCommandLineW, 0);
    uint32_t ca = (uint32_t)impcall(imp_KERNEL32_GetCommandLineA, 0);
    CHECK(cw && LD16(cw) == '"');
    CHECK(ca && LD8(ca) == '"');
    /* GetStdHandle(-11) da un handle de consola; (-99) no */
    CHECK((uint32_t)impcall(imp_KERNEL32_GetStdHandle, 1, (uint32_t)-11) == 0x104);
    CHECK((uint32_t)impcall(imp_KERNEL32_GetStdHandle, 1, (uint32_t)-99) == 0xFFFFFFFFu);
    /* MultiByteToWideChar de cp1252 a UTF-16 */
    uint32_t src = ar_heap_alloc(16, 1), dst = ar_heap_alloc(64, 1);
    ST8(src, 'n'); ST8(src + 1, 0xF1); ST8(src + 2, 0);     /* "nñ" en cp1252 */
    CHECK((uint32_t)impcall(imp_KERNEL32_MultiByteToWideChar, 6, 1252, 0, src, (uint32_t)-1, dst, 32) == 3);
    CHECK(LD16(dst) == 'n' && LD16(dst + 2) == 0xF1);
    /* y de vuelta: a cp1252 y a UTF-8 */
    CHECK((uint32_t)impcall(imp_KERNEL32_WideCharToMultiByte, 8, 1252, 0, dst, 2, src, 16, 0, 0) > 0);
    CHECK(LD8(src) == 'n' && LD8(src + 1) == 0xF1);
    CHECK((uint32_t)impcall(imp_KERNEL32_WideCharToMultiByte, 8, 65001, 0, dst, 2, src, 16, 0, 0) > 0);
    CHECK(LD8(src) == 'n' && LD8(src + 1) == 0xC3 && LD8(src + 2) == 0xB1);   /* ñ en UTF-8 */
    /* GetStringTypeW: 'A' es mayuscula (CT_CTYPE1) */
    ST16(src, 'A');
    CHECK((uint32_t)impcall(imp_KERNEL32_GetStringTypeW, 4, 1, src, 1, dst) != 0);
    CHECK(LD16(dst) & 0x100);
    /* listas y bloque de entorno */
    impcall(imp_KERNEL32_InitializeSListHead, 1, dst);
    CHECK(LD32(dst) == 0 && LD32(dst + 4) == 0);
    CHECK((uint32_t)impcall(imp_KERNEL32_GetEnvironmentStringsW, 0) != 0);
    ar_heap_free(si); ar_heap_free(src); ar_heap_free(dst);
}

/* stubs de la parte traducida del juego (el .c completo deriva del juego y no va en el repo) */
uint32_t g_esp, g_dispatch_miss; double g_fpr[8]; uint32_t g_ftop, g_fsw;
void TRAP(uint32_t a) { (void)a; }
uint64_t orig_560d1f0(uint32_t a, uint32_t b, uint32_t c) { (void)a; (void)b; (void)c; return 0; }
#define FXSTUB(a) uint64_t f_##a(uint32_t a1, uint32_t b, uint32_t c) { (void)a1; (void)b; (void)c; return 0; }
FXSTUB(46c8250) FXSTUB(46d0780) FXSTUB(46d81f0) FXSTUB(46d9ee0) FXSTUB(38a6f80) FXSTUB(3fec310) FXSTUB(3ffe270)
FXSTUB(3d27d20) FXSTUB(3d323b0) FXSTUB(3cc65f0) FXSTUB(3cc6ee0) FXSTUB(38aa1e0)
void dispatch_override(uint32_t a, xfn f) { (void)a; (void)f; }
void glBlendFunc(GLenum a, GLenum b) { (void)a; (void)b; }
void ar_gfx_swap(void) {}  /* lo implementa main_jni.c con EGL; aqui no hay pantalla */
void glBlendEquation(GLenum a) { (void)a; }
static struct SLInterfaceID_ IID_ENGINE_V, IID_PLAY_V, IID_VOLUME_V, IID_BQ_V;
SLInterfaceID SL_IID_ENGINE = &IID_ENGINE_V, SL_IID_PLAY = &IID_PLAY_V, SL_IID_VOLUME = &IID_VOLUME_V, SL_IID_ANDROIDSIMPLEBUFFERQUEUE = &IID_BQ_V;
SLresult slCreateEngine(SLObjectItf *a_, SLuint32 b, const SLInterfaceID *c, SLuint32 d, const SLboolean *e, SLuint32 f) {
    SLObjectItf *a = a_;
    (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; return 1;  /* sin audio en el host */
}

int main(void) {
    struct sigaction sa; memset(&sa, 0, sizeof sa); sa.sa_sigaction = on_segv; sa.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &sa, NULL);
    char base[] = "/tmp/ar_test_XXXXXX";
    CHECK(mkdtemp(base) != NULL);
    snprintf(g_cfg.game_dir, sizeof g_cfg.game_dir, "%s/game", base);
    snprintf(g_cfg.save_dir, sizeof g_cfg.save_dir, "%s/save", base);
    snprintf(g_cfg.mods_dir, sizeof g_cfg.mods_dir, "%s/mods", base);
    char p[900];
    snprintf(p, sizeof p, "%s/game", base); mkd(p);
    snprintf(p, sizeof p, "%s/mods", base); mkd(p);
    snprintf(p, sizeof p, "%s/mods/ModA", base); mkd(p);
    snprintf(p, sizeof p, "%s/mods/ModA/files", base); mkd(p);
    snprintf(p, sizeof p, "%s/mods/ModB", base); mkd(p);
    snprintf(p, sizeof p, "%s/game/data.win", base); wr(p, "base");
    snprintf(p, sizeof p, "%s/mods/ModA/files/data.win", base); wr(p, "modA");
    snprintf(p, sizeof p, "%s/mods/ModA/mod.json", base); wr(p, "{\"name\": \"Mod A\", \"author\": \"tester\"}");
    snprintf(p, sizeof p, "%s/mods/ModB/data.win", base); wr(p, "modB");

    ar_log_set_files(1, 0);
    test_arena();
    test_heap();
    test_text();
    test_imgload();
    test_boot_imports();

    /* --- VFS de mods --- */
    strcpy(g_cfg.enabled_mods, "ModB;ModA");
    ar_mods_init();
    CHECK(ar_mods_count() == 2);
    char out[900];
    ar_path("C:\\Rivals\\data.win", out, sizeof out, 0);
    CHECK(strstr(out, "/ModB/data.win") != NULL);  /* prioridad: el primero de la lista */
    ar_mods_move("ModB", +1);
    ar_path("C:\\Rivals\\data.win", out, sizeof out, 0);
    CHECK(strstr(out, "/ModA/files/data.win") != NULL);  /* ModA tiene el archivo en files/ */
    ar_mods_set_enabled("ModA", 0);
    ar_path("C:\\Rivals\\data.win", out, sizeof out, 0);
    CHECK(strstr(out, "/ModB/data.win") != NULL);
    ar_mods_set_enabled("ModB", 0);
    ar_path("C:\\Rivals\\data.win", out, sizeof out, 0);
    CHECK(strstr(out, "/game/data.win") != NULL);
    /* escrituras: nunca a un mod */
    ar_path("C:\\Rivals\\save1.dat", out, sizeof out, 1);
    CHECK(strstr(out, "/game/save1.dat") != NULL);
    /* rutas de guardado de Windows: al sandbox de la app */
    ar_path("C:\\Users\\player\\AppData\\Local\\Rivals of Aether\\saves\\x.dat", out, sizeof out, 1);
    CHECK(strstr(out, "/home/C:/Users/player/AppData/Local/Rivals of Aether/saves/x.dat") != NULL);
    /* .. no escapa del mod */
    snprintf(p, sizeof p, "%s/mods/ModB/../../etc/passwd", base);
    CHECK(!ar_mods_resolve_read(p, out, sizeof out));

    /* --- workshop --- */
    char ws[1100]; snprintf(ws, sizeof ws, "%s/workshop/content/383980", base);
    char q[1100]; snprintf(q, sizeof q, "%s/workshop/content/383980/112233", base);
    snprintf(p, sizeof p, "%s/workshop/content/383980", base);
    { char t[900]; snprintf(t, sizeof t, "%s/workshop", base); mkd(t); snprintf(t, sizeof t, "%s/workshop/content", base); mkd(t); snprintf(t, sizeof t, "%s/workshop/content/383980", base); mkd(t); }
    mkd(q);
    { char t[900]; snprintf(t, sizeof t, "%s/mod.json", q); wr(t, "{\"name\": \"Workshop Pack\"}"); }
    snprintf(p, sizeof p, "%s/112233/mod.json", q); wr(p, "{\"name\": \"Workshop Pack\"}");
    ar_mods_mount_workshop(ws);
    CHECK(ar_workshop_count() == 1);
    CHECK(!strcmp(ar_workshop_name(0), "Workshop Pack"));

    /* --- entrada: mando fisico oculta el tactil --- */
    ar_input_set_touch(AR_PAD_A, 0.5f, -0.5f, 0, 0, 0, 0);
    uint8_t gp[12]; int conn = 0;
    ar_input_read_xinput(0, gp, &conn);
    CHECK(conn == 1);
    CHECK(gp[0] | gp[1]);  /* boton A */
    ar_input_set_pad(0, 1, 0x2000, 1.0f, 0, 0, 0, 0, 0);  /* mando conectado */
    CHECK(ar_input_has_physical_pad() == 1);
    ar_input_read_xinput(0, gp, &conn);
    uint16_t b = (uint16_t)(gp[0] | (gp[1] << 8));
    CHECK(b == 0x2000);  /* ahora manda el mando, no el tactil */
    ar_input_set_pad(0, 0, 0, 0, 0, 0, 0, 0, 0);
    CHECK(ar_input_has_physical_pad() == 0);
    ar_input_read_xinput(0, gp, &conn);
    b = (uint16_t)(gp[0] | (gp[1] << 8));
    CHECK(b & AR_PAD_A);

    /* --- COM: la tabla y los objetos responden --- */
    {
        extern const int com_niface, com_nslot;
        CHECK(com_niface == 71 && com_nslot == 1216);
        /* D3D11CreateDevice a traves de la capa: IAT ficticia -> imp_d3d11_D3D11CreateDevice */
        uint32_t stack = ar_heap_alloc(256, 1);
        for (int i = 0; i < 10; i++) ST32(stack + 4 * i, 0);
        uint32_t dev = ar_heap_alloc(8, 1);
        ST32(stack + 32, dev);  /* ARG(7): ppDevice */
        uint64_t r = imp_d3d11_D3D11CreateDevice(stack, 0, 0);
        CHECK((uint32_t)r == 0);
        CHECK(LD32(dev) != 0);
        ar_heap_free(stack); ar_heap_free(dev);
    }

    /* --- tiempo y espera --- */
    {
        uint64_t t0 = ar_time_us(); ar_sleep_us(2000); uint64_t t1 = ar_time_us();
        CHECK(t1 - t0 >= 1500 && t1 - t0 < 200000);
        CHECK(ar_time_us() >= t1);
    }
    /* --- handles de Windows --- */
    {
        uint32_t h = ar_handle_new(1);
        CHECK(h >= 0x1000 && ar_handle_get(h, 1) != NULL);
        ar_handle_free(h);
        CHECK(ar_handle_get(h, 1) == NULL);
    }
    printf("\n%d comprobaciones, %d fallos\n", checks, fails);
    return fails ? 1 : 0;
}
