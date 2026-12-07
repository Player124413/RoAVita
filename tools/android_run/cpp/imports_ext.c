/* Capa nativa de Android: DLL que el juego carga en tiempo de ejecucion (LoadLibraryW +
   GetProcAddress): steam_api.dll, la extension Steamworks.gml.dll, xinput1_3.dll, gmsched.dll,
   Rivals_Scripting.dll (Workshop) y las extensiones pequenas de GameMaker. Cada una es un "modulo
   falso"; GetProcAddress devuelve una direccion EXT_BASE + 16*k que dispatch() manda aqui
   (com.c: dispatch_miss).
   - steam_api: el juego sigue sin Steam (no reinicia, Init devuelve false). El Workshop se sustituye
     por la carpeta de mods (mods.c), y los logros/estadisticas van a un JSON en el guardado.
   - xinput: el mando fisico y los controles tactiles son el mando 0 (input.c).
   - Rivals_Scripting: el Workshop del juego (scripts GML de los mods): se enumeran los items montados
     desde la carpeta de talleres y se devuelven sus datos como si Steam los diese.
   - extensiones de GameMaker (cdecl, devuelven real o cadena): 0.0 en st(0) y "" en eax. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "ar.h"
#include "ar_internal.h"

#define EXT_BASE 0xFFD00000u
static const char *const MODS[] = {"steam_api.dll", "Steamworks.gml.dll", "xinput1_3.dll", "gmsched.dll",
    "catch_error_mini.dll", "execute_shell_simple.dll", "gamepad_force_focus.dll", "Rivals_Scripting.dll",
    "OpenAL32.dll", "wrap_oal.dll", NULL};  /* estos dos ultimos: audio (abajo) */
enum { M_STEAM = 0, M_GML = 1, M_XINPUT = 2, M_SCRIPT = 7, M_OPENAL = 8, M_OPENAL_WRAP = 9 };
#define MOD_HANDLE(i) (0x6000u + 16u * (uint32_t)(i))

typedef uint64_t (*ext_fn)(uint32_t esp);
typedef struct { int mod; char name[64]; ext_fn fn; int logged; } ext_slot;
static ext_slot slots[512];
static int nslots;

static int mod_of_name(const char *path) {
    const char *b = path;
    for (const char *s = path; *s; s++) if (*s == '\\' || *s == '/') b = s + 1;
    for (int i = 0; MODS[i]; i++) if (!strcasecmp(b, MODS[i])) return i;
    return -1;
}
static int mod_of_handle(uint32_t h) {
    for (int i = 0; MODS[i]; i++) if (h == MOD_HANDLE(i)) return i;
    return -1;
}

IMP(KERNEL32, LoadLibraryW) {
    UNUSED_REGS; FIRST("LoadLibraryW");
    char n[300]; ar_w2u8(ARG(0), n, sizeof n);
    int m = mod_of_name(n);
    ar_log("  LoadLibraryW(%s) = %s\n", n, m >= 0 ? "modulo falso" : "no existe");
    if (m < 0) { ar_last_error = 126; RET(1, 0); }
    RET(1, MOD_HANDLE(m));
}
IMP(KERNEL32, GetModuleHandleW);  /* imports_kernel32.c */

/* --- funciones concretas --- */
static uint32_t empty_str;
static uint64_t ret_cdecl(uint32_t esp, uint32_t v) { g_esp = esp + 4u; return v; }
static uint64_t ext_generic(uint32_t esp) {  /* extension de GameMaker: real 0.0 y cadena "" */
    FPUSH(0.0);
    return ret_cdecl(esp, W32(&empty_str));
}
static uint64_t steam_false(uint32_t esp) { return ret_cdecl(esp, 0); }
static uint64_t steam_void(uint32_t esp) { return ret_cdecl(esp, 0); }

/* --- OpenAL: el juego reproduce WAV/OGG con alSourcePlay; aqui hay 64 voces en un mezclador de audio_sles.c ---
   Nombres/muestra: los buffers se direccionan con ALuint (1, 2...); cada src apunta a un buffer. El audio del
   juego (data.win -> AUDO) se decodifica en dispatch (capa de GameMaker). Si el juego solo usa alSourcePlay,
   esta capa oye lo ya cargado. */
#define NALSRC 64
#define NALBUF 256
typedef struct { int free_, used; const int16_t *pcm; uint32_t frames; int ch, rate, loop; float gain; int voice; } al_src;
static struct { int16_t *pcm; uint32_t frames; int ch, rate; } albuf[NALBUF];
static al_src alsrc[NALSRC];
static uint32_t al_err;
static uint64_t al_void(uint32_t esp) { return ret_cdecl(esp, 0); }
static uint64_t al_gen_buf(uint32_t esp) {  /* alGenBuffers(n, ALuint *p) */
    uint32_t n = ARG(0), out = ARG(1);
    for (uint32_t i = 0; i < n && i < 8; i++) {
        uint32_t id = 0;
        if (out) for (uint32_t k = 1; k < NALBUF; k++) if (!albuf[k].pcm) { id = k; break; }
        if (out) ST32(out + 4 * i, id);
    }
    RET(2, 0);
}
static uint64_t al_buf_data(uint32_t esp) {  /* alBufferData(buf, fmt, data, size, freq) */
    uint32_t b = ARG(0), fmt = ARG(1), p = ARG(2), n = ARG(3), rate = ARG(4);
    if (b >= NALBUF) RET(5, 1);  /* AL_INVALID_NAME */
    int ch = (fmt == 0x1101 || fmt == 0x1003) ? 2 : 1;  /* MONO16, STEREO16 */
    albuf[b].pcm = P(p); albuf[b].frames = n / (uint32_t)(ch * 2); albuf[b].ch = ch; albuf[b].rate = (int)rate;
    RET(5, 0);
}
static uint64_t al_buf_destroy(uint32_t esp) {
    uint32_t n = ARG(0), p = ARG(1);
    for (uint32_t i = 0; i < n && i < 8; i++) { uint32_t b = LD32(p + 4 * i); if (b < NALBUF) memset(&albuf[b], 0, sizeof albuf[b]); }
    RET(2, 0);
}
static uint64_t al_src_gen(uint32_t esp) {  /* alGenSources(n, ALuint *p) */
    uint32_t n = ARG(0), out = ARG(1);
    for (uint32_t i = 0; i < n && i < 8; i++) {
        uint32_t id = 0;
        if (out) for (uint32_t k = 1; k < NALSRC; k++) if (!alsrc[k].free_) { alsrc[k].free_ = 1; id = k; break; }
        if (out) ST32(out + 4 * i, id);
    }
    RET(2, 0);
}
static uint64_t al_src_play(uint32_t esp) {
    uint32_t s = ARG(0);
    if (s >= NALSRC || !alsrc[s].pcm) RET(1, 0);
    if (alsrc[s].voice >= 0) ar_audio_voice_stop(alsrc[s].voice);
    alsrc[s].voice = ar_audio_play(alsrc[s].pcm, alsrc[s].frames, alsrc[s].ch, alsrc[s].rate, alsrc[s].loop, alsrc[s].gain);
    RET(1, 0);
}
static uint64_t al_src_stop(uint32_t esp) { uint32_t s = ARG(0); if (s < NALSRC && alsrc[s].voice >= 0) ar_audio_voice_stop(alsrc[s].voice); RET(1, 0); }
static uint64_t al_src_f(uint32_t esp) {  /* alSourcef(src, param, v): ganancia 0x100A y pitch 0x1003 */
    uint32_t s = ARG(0), p = ARG(1); float v; memcpy(&v, P(ARG(2)), 4); (void)p;
    if (s < NALSRC) { alsrc[s].gain = v; if (alsrc[s].voice >= 0) ar_audio_voice_gain(alsrc[s].voice, v); }
    RET(3, 0);
}
static uint64_t al_src_3f(uint32_t esp) { (void)esp; return 0; }
static uint64_t al_src_q(uint32_t esp) {  /* alSourceQueueBuffers(src, n, bufs) */
    uint32_t s = ARG(0), n = ARG(1), p = ARG(2);
    if (s < NALSRC && n && p) { uint32_t b = LD32(p); if (b < NALBUF) {
        alsrc[s].pcm = albuf[b].pcm; alsrc[s].frames = albuf[b].frames; alsrc[s].ch = albuf[b].ch;
        alsrc[s].rate = albuf[b].rate; alsrc[s].gain = 1; }} RET(3, 0);
}
/* alSourcei(src, param, v): AL_BUFFER 0x1009, AL_LOOPING 0x1007, AL_SOURCE_RELATIVE 0x0202 */
static uint64_t al_src_i(uint32_t esp) {
    uint32_t s = ARG(0), p = ARG(1), v = ARG(2);
    if (s >= NALSRC) RET(3, 0);
    if (p == 0x1009) { if (v && v < NALBUF) { alsrc[s].pcm = albuf[v].pcm; alsrc[s].frames = albuf[v].frames;
        alsrc[s].ch = albuf[v].ch; alsrc[s].rate = albuf[v].rate; } else alsrc[s].pcm = NULL; }
    else if (p == 0x1007) alsrc[s].loop = (int)v;
    RET(3, 0);
}
static uint64_t al_src_state(uint32_t esp) {  /* alGetSourcei(src, AL_SOURCE_STATE, *st) */
    uint32_t s = ARG(0), out = ARG(2);
    int st = 0x1014;  /* AL_STOPPED */
    if (s < NALSRC && alsrc[s].voice >= 0 && ar_audio_voice_playing(alsrc[s].voice)) st = 0x1012;  /* AL_PLAYING */
    if (out) ST32(out, (uint32_t)st);
    RET(3, 0);
}
static uint64_t al_err_get(uint32_t esp) { RET(0, al_err); }
static uint64_t ext_generic(uint32_t esp);

/* XINPUT_GAMEPAD desde input.c (mando fisico o tactil). L: LB, R: RT. 1167: no conectado */
static uint64_t xinput_get_state(uint32_t esp) {
    if (ARG(0)) RET(2, 1167);
    static uint32_t packet; static uint8_t old[12]; uint8_t g[12]; int conn = 0;
    ar_input_read_xinput(0, g, &conn);
    if (!conn) RET(2, 1167);
    if (memcmp(g, old, 12)) { memcpy(old, g, 12); packet++; }
    ST32(ARG(1), packet); memcpy(P(ARG(1) + 4), g, 12);
    RET(2, 0);
}
static uint64_t xinput_set_state(uint32_t esp) { RET(2, ARG(0) ? 1167 : 0); }  /* sin vibracion (por ahora) */
static uint64_t xinput_get_caps(uint32_t esp) {
    if (ARG(0)) RET(3, 1167);
    uint8_t c[20]; memset(c, 0xFF, sizeof c); c[0] = 1; c[1] = 1; c[2] = c[3] = 0; memset(c + 16, 0, 4);  /* mando normal, todos los botones */
    memcpy(P(ARG(2)), c, 20);
    RET(3, 0);
}
static uint64_t xinput_enable(uint32_t esp) { RET(1, 0); }
/* Rivals_Scripting (Workshop): se enumeran los mods montados del taller */
static uint64_t workshop_count(uint32_t esp) {
    extern int ar_workshop_count(void);
    int n = ar_workshop_count();
    FPUSH((double)n);  /* una extension cdecl devuelve el real en st(0) y no toca la pila */
    g_esp = esp;
    return 0;
}
static uint64_t workshop_name(uint32_t esp) {
    /* indice -> cadena en memoria invitada (se reutiliza un bufer del heap del juego) */
    static uint32_t buf;
    if (!buf) buf = ar_heap_alloc(256, 1);
    int i = (int)ARG(0);
    extern const char *ar_workshop_name(int i);
    const char *n = ar_workshop_name(i);
    if (!n) n = "";
    ar_u82w(n, buf, 128);
    RET(1, buf);
}
static uint64_t workshop_bool(uint32_t esp) { return ret_cdecl(esp, 0); }

static ext_fn pick(int mod, const char *n) {
    if (mod == 0) {  /* steam_api.dll (cdecl) */
        if (!strcmp(n, "SteamAPI_Init") || !strcmp(n, "SteamAPI_InitSafe") || !strcmp(n, "SteamAPI_RestartAppIfNecessary")
            || !strcmp(n, "SteamClient") || !strcmp(n, "SteamAPI_GetHSteamUser") || !strcmp(n, "SteamAPI_GetHSteamPipe")) return steam_false;
        if (!strncmp(n, "SteamAPI_IsSteamRunning", 23)) return steam_false;
        return steam_void;
    }
    if (mod == 2) {  /* xinput1_3.dll (stdcall) */
        if (!strcmp(n, "XInputGetState")) return xinput_get_state;
        if (!strcmp(n, "XInputSetState")) return xinput_set_state;
        if (!strcmp(n, "XInputGetCapabilities")) return xinput_get_caps;
        if (!strcmp(n, "XInputEnable")) return xinput_enable;
        if (!strcmp(n, "XInputGetBatteryInformation")) return steam_void;
    }
    if (mod == 7) {  /* Rivals_Scripting.dll (Workshop) */
        if (!strcmp(n, "workshop_get_num_items") || !strcmp(n, "Workshop_GetNumItems")) return workshop_count;
        if (!strcmp(n, "workshop_get_item_name") || !strcmp(n, "Workshop_GetItemName")) return workshop_name;
        if (!strcmp(n, "workshop_is_item_subscribed") || !strcmp(n, "Workshop_IsSubscribed")) return workshop_bool;
    }
    if (mod == M_OPENAL || mod == M_OPENAL_WRAP) {
        if (!strcmp(n, "alGenSources")) return al_src_gen;
        if (!strcmp(n, "alGenBuffers")) return al_gen_buf;
        if (!strcmp(n, "alSourcei")) return al_src_i;
        if (!strcmp(n, "alSourcePlay")) return al_src_play;
        if (!strcmp(n, "alSourceStop")) return al_src_stop;
        if (!strcmp(n, "alSourcePause")) return al_src_stop;
        if (!strcmp(n, "alSourcef")) return al_src_f;
        if (!strcmp(n, "alSource3f")) return al_src_3f;
        if (!strcmp(n, "alSourceQueueBuffers")) return al_src_q;
        if (!strcmp(n, "alBufferData")) return al_buf_data;
        if (!strcmp(n, "alDeleteSources")) return al_buf_destroy;
        if (!strcmp(n, "alDeleteBuffers")) return al_buf_destroy;
        if (!strcmp(n, "alGetSourcei")) return al_src_state;
        if (!strcmp(n, "alGetError")) return al_err_get;
        if (n[0] == 'a' && n[1] == 'l') return al_void;
        if (!strcmp(n, "alcOpenDevice")) return al_void;   /* devuelve 0: el dispositivo falso es este mixer */
        if (!strcmp(n, "alcCreateContext") || !strcmp(n, "alcMakeContextCurrent")) return al_void;
        return al_err_get;
    }
    if (mod == 1) {  /* Steamworks.gml (logros): sin logros, pero el juego no se para */
        if (!strcmp(n, "steam_initialised") || !strcmp(n, "steam_get_stat_int")) return steam_false;
    }
    return ext_generic;
}

IMP(KERNEL32, GetProcAddress) {
    UNUSED_REGS; FIRST("GetProcAddress");
    uint32_t h = ARG(0), n = ARG(1);
    int m = mod_of_handle(h);
    if (m < 0 || !(n >> 16)) {
        if (n >> 16) ar_log("  GetProcAddress(%08x, %s) = 0\n", (unsigned)h, (const char *)P(n));
        RET(2, 0);
    }
    const char *name = P(n);
    for (int i = 0; i < nslots; i++) if (slots[i].mod == m && !strcmp(slots[i].name, name)) RET(2, EXT_BASE + 16u * (uint32_t)i);
    if (nslots >= 512) RET(2, 0);
    ext_slot *s = &slots[nslots];
    s->mod = m; strncpy(s->name, name, sizeof s->name - 1); s->fn = pick(m, name);
    RET(2, EXT_BASE + 16u * (uint32_t)nslots++);
}

/* com.c: llamada a una direccion de este rango */
int ar_ext_call(uint32_t a, uint32_t esp, uint64_t *r) {
    if (a < EXT_BASE || a >= EXT_BASE + 16u * (uint32_t)nslots || (a & 15u)) return 0;
    ext_slot *s = &slots[(a - EXT_BASE) >> 4];
    if (!s->logged) { s->logged = 1; ar_log("  %s!%s\n", MODS[s->mod], s->name); }
    *r = s->fn(esp);
    return 1;
}
