/* Graficos: Direct3D 11 / DXGI del juego -> OpenGL ES 3.0 (Android).
   Mismo diseno que tools/vita_run/gfx.c (probado en la Vita), adaptado a GLES 3.0:
   - El juego dibuja sprites 2D por lotes con un bufer de vertices dinamico y tres formatos de vertice.
     Todo sale con el shader basico de GameMaker (transformacion, color, textura, niebla y prueba de
     alfa); los 14 shaders del juego aportan sus constantes y, si su GLSL esta en shdr/, su programa.
   - Las paginas de textura de data.win (1099 MiB en RGBA) no se suben enteras: se reconocen por su
     huella y se leen ya convertidas a 8 bits con paleta (texconv.py + texpack.py de la capa de la Vita:
     los mismos archivos sirven). Una pagina es una textura GL_R8 con su paleta en una textura 256x1.
   - Se dibuja en una textura de 960x540 y al presentar se escala al SurfaceView (16:9 centrado o
     estirado) con filtro Nearest (pixel art) o Linear, mas el HUD de FPS/opciones.
   Orientacion: en D3D la fila 0 de una textura es la de arriba (y = +1). Al dibujar en una superficie se
   invierte la y para que quede igual y se pueda muestrear con las mismas coordenadas. */
#include <GLES3/gl3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ar.h"
#include "ar_internal.h"

#define GAME_W 960
#define GAME_H 540
#define PAGE_BUDGET (320u << 20)   /* RAM para paginas cargadas (8 bits con paleta) */
#define MAX_PAGES 64

static int ready;
volatile uint32_t ar_gfx_frame;
static uint32_t frame;
static int surf_w = 960, surf_h = 540;
int ar_gfx_hud_changed;

/* --- programas --- */
static const char VS[] =
    "attribute vec3 p; attribute vec4 c; attribute vec2 t;\n"
    "uniform mat4 m; uniform vec4 wz; uniform vec2 fg; uniform float fy;\n"
    "varying vec4 vc; varying vec2 vt; varying float vf;\n"
    "void main() { vec4 o = m * vec4(p, 1.0); o.y = o.y * fy; gl_Position = o; vc = c; vt = t;\n"
    "  vf = (dot(wz, vec4(p, 1.0)) - fg.x) * fg.y; }\n";
/* fragmento basico (RGBA) y de paleta (8 bits + 256 colores), con y sin prueba de alfa */
#define FRAG_BASE(test, sample) \
    "precision mediump float;\n" \
    "uniform sampler2D s; uniform sampler2D pal; uniform vec4 fc; uniform float ar;\n" \
    "varying vec4 vc; varying vec2 vt; varying float vf;\n" \
    "void main() { " sample " k *= vc;\n" test \
    "  k.rgb = mix(k.rgb, fc.rgb, clamp(vf, 0.0, 1.0) * fc.a); gl_FragColor = k; }\n"
#define SAMPLE_RGBA "vec4 k = texture2D(s, vt);"
#define SAMPLE_PAL  "vec4 k = texture2D(pal, vec2(texture2D(s, vt).r * 255.0 / 256.0 + 0.5 / 256.0, 0.5));"
typedef struct { GLuint id; GLint m, wz, fg, fy, s, pal, fc, ar; int use_c, use_t; } prog;
static prog P_plain, P_test, P_pal, P_pal_test;
static GLuint white;

static GLuint shader(GLenum k, const char *src) {
    GLuint s = glCreateShader(k); GLint ok = 0;
    glShaderSource(s, 1, &src, NULL); glCompileShader(s); glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char b[600] = ""; glGetShaderInfoLog(s, sizeof b, NULL, b); ar_log("shader: no compila: %s\n", b); }
    return s;
}
static void program_full(prog *q, const char *vs, const char *fs, int pos2) {
    GLint a = 0, b = 0, ok = 0; GLuint v = shader(GL_VERTEX_SHADER, vs), f = shader(GL_FRAGMENT_SHADER, fs);
    glGetShaderiv(v, GL_COMPILE_STATUS, &a); glGetShaderiv(f, GL_COMPILE_STATUS, &b);
    q->id = glCreateProgram();
    glAttachShader(q->id, v); glAttachShader(q->id, f);
    if (a && b) {
        int co = strstr(fs, "vc") != NULL, tc = strstr(fs, "vt") != NULL;
        glBindAttribLocation(q->id, 0, "p"); if (co) glBindAttribLocation(q->id, 1, "c"); if (tc) glBindAttribLocation(q->id, 2, "t");
        glLinkProgram(q->id); glGetProgramiv(q->id, GL_LINK_STATUS, &ok);
        q->m = glGetUniformLocation(q->id, "m"); q->fy = glGetUniformLocation(q->id, "fy");
        q->wz = glGetUniformLocation(q->id, "wz"); q->fg = glGetUniformLocation(q->id, "fg");
        q->s = glGetUniformLocation(q->id, "s"); q->pal = glGetUniformLocation(q->id, "pal");
        q->fc = glGetUniformLocation(q->id, "fc"); q->ar = glGetUniformLocation(q->id, "ar");
        q->use_c = co; q->use_t = tc;
    }
    if (!ok) ar_log("programa: vertices %d, fragmentos %d, enlace %d\n", a, b, ok);
    (void)pos2;
}
static void program(prog *q, const char *fs) {
    GLuint v = shader(GL_VERTEX_SHADER, VS), f = shader(GL_FRAGMENT_SHADER, fs);
    GLint ok = 0;
    q->id = glCreateProgram();
    glAttachShader(q->id, v); glAttachShader(q->id, f);
    glBindAttribLocation(q->id, 0, "p"); glBindAttribLocation(q->id, 1, "c"); glBindAttribLocation(q->id, 2, "t");
    glLinkProgram(q->id); glGetProgramiv(q->id, GL_LINK_STATUS, &ok);
    q->m = glGetUniformLocation(q->id, "m"); q->wz = glGetUniformLocation(q->id, "wz"); q->fg = glGetUniformLocation(q->id, "fg");
    q->fy = glGetUniformLocation(q->id, "fy"); q->s = glGetUniformLocation(q->id, "s"); q->pal = glGetUniformLocation(q->id, "pal");
    q->fc = glGetUniformLocation(q->id, "fc"); q->ar = glGetUniformLocation(q->id, "ar");
    q->use_c = 1; q->use_t = 1;
    if (!ok) ar_log("programa basico: enlace %d\n", ok);
}

/* --- paginas de textura --- */
typedef struct { uint32_t page, w, h, off, n; } pent;
static uint8_t *page_buf;
static gtex *pages[MAX_PAGES]; static uint8_t *pal_of[MAX_PAGES]; static uint32_t page_bytes, npages;
static FILE *pack; static pent pidx[160]; static uint32_t npidx;

static void pages_init(void) {
    page_buf = ar_host_alloc(5u << 20, 0);
    static int once;
    if (!once && g_cfg.game_dir[0]) {
        once = 1;
        char p[600]; snprintf(p, sizeof p, "%s/tex/paginas.rvz", g_cfg.game_dir);
        pack = fopen(p, "rb");
        uint32_t hd[2] = {0, 0};
        if (pack && fread(hd, 4, 2, pack) == 2 && hd[0] == 0x315A5652u && hd[1] <= 160 && fread(pidx, 20, hd[1], pack) == hd[1]) npidx = hd[1];
        ar_log("paginas en el paquete: %u (%s)\n", (unsigned)npidx, pack ? "ok" : "sin tex/paginas.rvz");
    }
}
static uint32_t unlz4(const uint8_t *s, uint32_t n, uint8_t *out, uint32_t cap) {
    const uint8_t *e = s + n; uint8_t *d = out, *de = out + cap;
    while (s < e) {
        uint32_t tk = *s++, l = tk >> 4, m = tk & 15, b;
        if (l == 15) do { if (s >= e) return 0; b = *s++; l += b; } while (b == 255);
        if (l > (uint32_t)(e - s) || l > (uint32_t)(de - d)) return 0;
        memcpy(d, s, l); d += l; s += l;
        if (s >= e) break;
        if (e - s < 2) return 0;
        uint32_t o = s[0] | (uint32_t)s[1] << 8; s += 2;
        if (m == 15) do { if (s >= e) return 0; b = *s++; m += b; } while (b == 255);
        m += 4;
        if (!o || o > (uint32_t)(d - out) || m > (uint32_t)(de - d)) return 0;
        const uint8_t *q = d - o;
        for (uint32_t i = 0; i < m; i++) d[i] = q[i];
        d += m;
    }
    return (uint32_t)(d - out);
}
static uint32_t fingerprint(const uint8_t *px, uint32_t w, uint32_t h) {  /* igual que texconv.py */
    uint32_t x = (2166136261u ^ w) * 16777619u; x = (x ^ h) * 16777619u;
    for (uint32_t i = 0, n = w * h; i < n; i += 61) { uint32_t v; memcpy(&v, px + 4 * i, 4); x = (x ^ v) * 16777619u; }
    return x;
}
static int page_slot(void) {  /* hueco libre o el que lleva mas tiempo sin usarse */
    uint32_t best = 0, worst = 0;
    for (uint32_t i = 0; i < MAX_PAGES; i++) if (!pages[i]) return (int)i;
    for (uint32_t i = 0; i < MAX_PAGES; i++) { uint32_t u = pages[i]->used + 1; if (u > worst) { worst = u; best = i; } }
    if (pages[best]) { page_bytes -= pages[best]->w * pages[best]->h; ar_gfx_tex_free(pages[best]); }
    return (int)best;
}
static int page_load(gtex *t) {
    if (!t->page) return 0;
    pages_init();
    uint32_t sz = t->w * t->h;
    if (!sz || sz > PAGE_BUDGET) return 0;
    if (page_bytes + sz > PAGE_BUDGET) { static int m; if (m++ < 20) ar_log("  pagina %08x: no cabe (%u MiB en uso)\n", (unsigned)t->page, (unsigned)(page_bytes >> 20)); return 0; }
    int k = page_slot();
    uint8_t *pal = NULL; uint32_t got = 0;
    if (page_buf) {
        for (uint32_t i = 0; i < npidx; i++) if (pidx[i].page == t->page && pidx[i].w == t->w && pidx[i].h == t->h && pidx[i].n < (5u << 20) - sz - 1024) {
            fseek(pack, (long)pidx[i].off, SEEK_SET);
            static uint8_t *tmp;
            if (!tmp) tmp = ar_host_alloc(5u << 20, 0);
            if (tmp && fread(tmp, 1, 1024 + pidx[i].n, pack) == 1024 + pidx[i].n) {
                pal = tmp;
                got = unlz4(tmp + 1024, pidx[i].n, page_buf, sz);
                if (got == sz) { pal = tmp; } else pal = NULL;
            }
            break;
        }
    }
    if (got != sz) {  /* sin paquete: la pagina suelta en tex/ */
        char p[600]; snprintf(p, sizeof p, "%s/tex/%08x.rvt", g_cfg.game_dir, (unsigned)t->page);
        FILE *o = fopen(p, "rb");
        if (o && page_buf) {
            static uint8_t pbuf[1024];
            fseek(o, 12, SEEK_SET);
            if (fread(pbuf, 1, 1024, o) == 1024 && fread(page_buf, 1, sz, o) == sz) { pal = pbuf; got = sz; }
            fclose(o);
        }
    }
    if (got != sz || !pal) { ar_log("  pagina %08x: no se puede leer\n", (unsigned)t->page); t->page = 0; return 0; }
    uint8_t *pal_copy = ar_host_alloc(1024, 0);
    if (!pal_copy) return 0;
    memcpy(pal_copy, pal, 1024);
    if (!t->id) glGenTextures(1, &t->id);
    glBindTexture(GL_TEXTURE_2D, t->id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, (GLsizei)t->w, (GLsizei)t->h, 0, GL_RED, GL_UNSIGNED_BYTE, page_buf);
    if (!t->fbo) glGenTextures(1, &t->fbo);  /* la paleta va en la segunda textura del objeto */
    glBindTexture(GL_TEXTURE_2D, t->fbo);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 256, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, pal_copy);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    pal_of[k] = pal_copy; pages[k] = t; t->slot = k; t->used = frame;
    npages++; page_bytes += sz;
    ar_log("  pagina %08x %ux%u cargada (%u en uso, %u MiB)\n", (unsigned)t->page, (unsigned)t->w, (unsigned)t->h, (unsigned)npages, (unsigned)(page_bytes >> 20));
    return 1;
}

gtex *ar_gfx_tex_new(uint32_t w, uint32_t h, uint32_t fmt, uint32_t bind, int backbuf) {
    gtex *t = calloc(1, sizeof *t);
    if (!t) { ar_log("gfx: sin memoria para una textura\n"); return NULL; }
    t->w = w; t->h = h; t->fmt = fmt; t->bind = bind; t->backbuf = backbuf; t->slot = -1;
    return t;
}
static void drop(gtex *t) {
    if (t->id && !t->page) { glDeleteTextures(1, &t->id); }
    if (t->id && t->page) glDeleteTextures(1, &t->id);
    t->id = 0;
    if (t->slot >= 0) {
        if (pages[t->slot] == t) pages[t->slot] = NULL;
        if (pal_of[t->slot]) { ar_host_free(pal_of[t->slot]); pal_of[t->slot] = NULL; }
        t->slot = -1;
    }
    if (t->fbo && t->page) { glDeleteTextures(1, &t->fbo); t->fbo = 0; }
    if (t->fbo && !t->page) { glDeleteFramebuffers(1, &t->fbo); t->fbo = 0; }
}
static void params(gtex *t) {
    GLint f = g_cfg.pixel_filter ? GL_LINEAR : GL_NEAREST;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, f); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, f);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    t->linear = g_cfg.pixel_filter; t->wrap = 0;
}

/* --- shaders del juego (shdr/<huella>.txt, de shdrconv.py) --- */
#define COLOR_REPLACE 0x13dfe30bu   /* shColorReplaceBlendExt: colores de los luchadores */
typedef struct { char name[32]; int off, n, cols, is_int; GLint loc; } guni;
struct gshader { uint32_t hash; int state, skip, nu, ns; guni u[24]; struct { char name[32]; int unit; GLint loc; } s[4]; prog p; };
static struct gshader gsh[24]; static int ngsh;
static int gsh_read(struct gshader *g, char *b, int max) {
    char p[600]; snprintf(p, sizeof p, "%s/shdr/%08x.txt", g_cfg.game_dir, (unsigned)g->hash);
    FILE *f = fopen(p, "rb");
    if (!f) return 0;
    int n = (int)fread(b, 1, max - 1, f); fclose(f);
    if (n <= 0) return 0;
    b[n] = 0; char *q = b; int pos2 = 0; g->nu = g->ns = g->skip = 0;
    while (*q && strncmp(q, "---", 3)) {
        guni *u = &g->u[g->nu]; char ty = 0, d;
        if (*q == 'u' && g->nu < 24 && sscanf(q, "u %31s %d %c %d %d", u->name, &u->off, &ty, &u->cols, &u->n) == 5) { u->is_int = ty == 'i'; g->nu++; }
        else if (*q == 's' && g->ns < 4) { if (sscanf(q, "s %31s %d", g->s[g->ns].name, &g->s[g->ns].unit) == 2) g->ns++; }
        else if (*q == 'x') g->skip = 1;
        else if (*q == 'p' && sscanf(q, "p %c", &d) == 1) pos2 = d == '2';
        q = strchr(q, '\n'); if (!q) return 0;
        q++;
    }
    if (!*q || !(q = strchr(q, '\n'))) return 0;
    memmove(b, q + 1, strlen(q + 1) + 1);
    return 1 + pos2;
}
struct gshader *ar_gfx_shader(const void *dxbc, uint32_t n) {
    uint32_t x = 2166136261u; const uint8_t *b = dxbc;
    for (uint32_t i = 0; i < n; i++) x = (x ^ b[i]) * 16777619u;
    for (int i = 0; i < ngsh; i++) if (gsh[i].hash == x) return &gsh[i];
    if (ngsh >= 24) return NULL;
    char p[600]; snprintf(p, sizeof p, "%s/shdr/%08x.txt", g_cfg.game_dir, (unsigned)x);
    FILE *f = fopen(p, "rb");
    ar_log("  shader %08x: %s\n", (unsigned)x, f ? "del juego" : "sin fuente (se usa el basico)");
    if (!f) return NULL;
    fclose(f); gsh[ngsh].hash = x; return &gsh[ngsh++];
}
static void gsh_compile(struct gshader *g) {
    if (g->hash == 0x707a4d4eu) { g->state = -1; return; }  /* shader_yuv (videos): no se usa */
    static char b[24000]; int r = gsh_read(g, b, sizeof b); char nm[16]; snprintf(nm, sizeof nm, "%08x", (unsigned)g->hash);
    if (!r) { g->state = -1; return; }
    /* vertex shader segun las variables que use el fragmento del juego */
    char vs[1200];
    int tc = strstr(b, "v_vTexcoord") != NULL, tc2 = strstr(b, "v_texcoord") != NULL, co = strstr(b, "v_vColour") != NULL, po = strstr(b, "v_vPosition") != NULL;
    snprintf(vs, sizeof vs, "attribute vec3 p; attribute vec4 c; attribute vec2 t; uniform mat4 m; uniform float fy;\n%s%s%s%s"
             "void main() { vec4 o = m * vec4(p, 1.0); o.y = o.y * fy; gl_Position = o;%s%s%s%s }\n",
             co ? "varying vec4 v_vColour;\n" : "", tc ? "varying vec2 v_vTexcoord;\n" : "", tc2 ? "varying vec2 v_texcoord;\n" : "",
             !po ? "" : r == 2 ? "varying vec2 v_vPosition;\n" : "varying vec3 v_vPosition;\n",
             co ? " v_vColour = c;" : "", tc ? " v_vTexcoord = t;" : "", tc2 ? " v_texcoord = t;" : "",
             !po ? "" : r == 2 ? " v_vPosition = p.xy;" : " v_vPosition = p;");
    program_full(&g->p, vs, b, r == 2);
    GLint ok = 0; glGetProgramiv(g->p.id, GL_LINK_STATUS, &ok);
    g->state = ok ? 1 : -1;
    if (g->state < 0) { ar_log("  shader %s: no enlaza (se usa el basico)\n", nm); return; }
    for (int i = 0; i < g->nu; i++) g->u[i].loc = glGetUniformLocation(g->p.id, g->u[i].name);
    for (int i = 0; i < g->ns; i++) g->s[i].loc = glGetUniformLocation(g->p.id, g->s[i].name);
}

/* --- cambio de color de los luchadores calculado en la CPU (paleta ya cambiada) --- */
static void hsv2rgb(float H, float S, float V, float o[3]) {
    float i6 = H * 6.f; int ii = (int)i6; float f = i6 - (float)ii;
    float p = V * (1 - S), q = V * (1 - f * S), u = V * (1 - (1 - f) * S);
    switch (((ii % 6) + 6) % 6) {
    case 0: o[0] = V; o[1] = u; o[2] = p; break;
    case 1: o[0] = q; o[1] = V; o[2] = p; break;
    case 2: o[0] = p; o[1] = V; o[2] = u; break;
    case 3: o[0] = p; o[1] = q; o[2] = V; break;
    case 4: o[0] = u; o[1] = p; o[2] = V; break;
    default: o[0] = V; o[1] = p; o[2] = q; break;
    }
}
#define NPAL 96
static uint8_t *pal_get(const gtex *t, const uint8_t *ucb) {
    static struct { uint32_t key, page, used; uint8_t *pal; } e[NPAL];
    uint32_t key = 2166136261u; int k = 0;
    for (int i = 0; i < 576; i += 4) { uint32_t v; memcpy(&v, ucb + i, 4); key = (key ^ v) * 16777619u; key ^= key >> 15; }
    for (int i = 0; i < NPAL; i++) { if (e[i].pal && e[i].key == key && e[i].page == t->page) { e[i].used = frame; return e[i].pal; } if (e[i].used < e[k].used) k = i; }
    if (e[k].used && e[k].used + 4 >= frame) return NULL;
    if (t->slot < 0 || !pal_of[t->slot]) return NULL;
    if (!e[k].pal) { e[k].pal = ar_host_alloc(1024, 0); if (!e[k].pal) return NULL; }
    float bl[36], in[36], out[36], tl[36];
    memcpy(bl, ucb, 144); memcpy(in, ucb + 144, 144); memcpy(out, ucb + 288, 144); memcpy(tl, ucb + 432, 144);
    const uint8_t *base = pal_of[t->slot];
    for (int c = 0; c < 256; c++) {
        float px[4] = {base[4 * c] / 255.f, base[4 * c + 1] / 255.f, base[4 * c + 2] / 255.f, base[4 * c + 3] / 255.f};
        float r[4] = {px[0], px[1], px[2], px[3]};
        if (px[3] > 0) {
            float M = px[0] > px[1] ? px[0] : px[1], m = px[0] < px[1] ? px[0] : px[1], H = 0;
            if (px[2] > M) M = px[2];
            if (px[2] < m) m = px[2];
            float C = M - m;
            if (C > 0) { H = M == px[2] ? (px[0] - px[1]) / C + 4.f : M == px[1] ? (px[2] - px[0]) / C + 2.f : (px[1] - px[2]) / C; H /= 6.f; if (H < 0) H += 1.f; }
            float h[4] = {H, C > 0 ? C / M : 0, M, px[3]};
            for (int i = 0; i < 9; i++) {
                float d0 = h[0] - in[4 * i], d1 = h[1] - in[4 * i + 1], d2 = h[2] - in[4 * i + 2], d3 = h[3] - in[4 * i + 3];
                d0 -= (float)(int)(d0 + (d0 < 0 ? -0.5f : 0.5f));
                if (tl[4 * i] + 0.001f >= (d0 < 0 ? -d0 : d0) && tl[4 * i + 1] + 0.001f >= (d1 < 0 ? -d1 : d1) &&
                    tl[4 * i + 2] + 0.001f >= (d2 < 0 ? -d2 : d2) && tl[4 * i + 3] + 0.001f >= (d3 < 0 ? -d3 : d3)) {
                    float H2 = out[4 * i] + d0; H2 -= (float)(int)H2; if (H2 < 0) H2 += 1.f;
                    float S2 = out[4 * i + 1] + d1, V2 = out[4 * i + 2] + d2, A2 = out[4 * i + 3] + d3;
                    S2 = S2 < 0 ? 0 : S2 > 1 ? 1 : S2; V2 = V2 < 0 ? 0 : V2 > 1 ? 1 : V2; A2 = A2 < 0 ? 0 : A2 > 1 ? 1 : A2;
                    float c3[3]; hsv2rgb(H2, S2, V2, c3);
                    float a = bl[4 * i];
                    r[0] += (c3[0] - r[0]) * a; r[1] += (c3[1] - r[1]) * a; r[2] += (c3[2] - r[2]) * a; r[3] += (A2 - r[3]) * a;
                    if (r[3] > px[3]) r[3] = px[3];
                }
            }
        }
        e[k].pal[4 * c] = (uint8_t)(r[0] * 255.f + 0.5f); e[k].pal[4 * c + 1] = (uint8_t)(r[1] * 255.f + 0.5f);
        e[k].pal[4 * c + 2] = (uint8_t)(r[2] * 255.f + 0.5f); e[k].pal[4 * c + 3] = (uint8_t)(r[3] * 255.f + 0.5f);
    }
    e[k].key = key; e[k].page = t->page; e[k].used = frame;
    return e[k].pal;
}

/* --- estado del contexto --- */
static gtex *cur_rt, *cur_tex[3];
static int vp[4] = {0, 0, GAME_W, GAME_H}, sc[4], scissor_on, cur_linear = -1, cur_wrap = -1;
static uint32_t blend[8] = {0, 5, 6, 1, 5, 6, 1, 15};
static uint32_t topo = 4;
static uint32_t n_draw, n_skip;
static GLuint bb_tex, bb_fbo;

static GLenum factor(uint32_t f) {
    switch (f) {
    case 0: return GL_ZERO; case 1: return GL_ONE; case 2: return GL_SRC_COLOR; case 3: return GL_ONE_MINUS_SRC_COLOR;
    case 4: case 5: return GL_SRC_ALPHA; case 6: case 7: return GL_ONE_MINUS_SRC_ALPHA; case 8: return GL_DST_ALPHA;
    case 9: return GL_ONE_MINUS_DST_ALPHA; case 10: return GL_DST_COLOR; case 11: return GL_ONE_MINUS_DST_COLOR;
    case 14: return GL_SRC_ALPHA; case 15: return GL_ONE_MINUS_SRC_ALPHA;
    default: return GL_ONE;
    }
}
static GLenum eq(uint32_t o) { return o == 2 ? GL_FUNC_SUBTRACT : o == 3 ? GL_FUNC_REVERSE_SUBTRACT : GL_FUNC_ADD; }

void ar_gfx_init(void) {
    if (ready) return;
    program(&P_plain, FRAG_BASE("", SAMPLE_RGBA));
    program(&P_test, FRAG_BASE("  if (k.a <= ar) discard;\n", SAMPLE_RGBA));
    program(&P_pal, FRAG_BASE("", SAMPLE_PAL));
    program(&P_pal_test, FRAG_BASE("  if (k.a <= ar) discard;\n", SAMPLE_PAL));
    const uint32_t w = 0xFFFFFFFFu;
    glGenTextures(1, &white); glBindTexture(GL_TEXTURE_2D, white);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, &w);
    glGenTextures(1, &bb_tex); glBindTexture(GL_TEXTURE_2D, bb_tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, GAME_W, GAME_H, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, &bb_fbo); glBindFramebuffer(GL_FRAMEBUFFER, bb_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, bb_tex, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE);
    glClearColor(0.05f, 0.05f, 0.25f, 1.0f);
    ready = 1;
    ar_log("GLES: %s | %s | %s\n", (const char *)glGetString(GL_VENDOR), (const char *)glGetString(GL_RENDERER), (const char *)glGetString(GL_VERSION));
    pages_init();
}
void ar_gfx_shutdown(void) { ready = 0; }
int ar_gfx_ready(void) { return ready; }

void ar_gfx_tex_upload(gtex *t, uint32_t x, uint32_t y, uint32_t w, uint32_t h, const void *src, uint32_t pitch) {
    if (!ready || !t || !src || (t->fmt != 28 && t->fmt != 87)) return;
    t->known = 0;
    if (!w || !h || x + w > t->w || y + h > t->h || t->backbuf) {
        static int m; if (m++ < 20) ar_log("  subida fuera de limites: %u,%u %ux%u en %ux%u\n", (unsigned)x, (unsigned)y, (unsigned)w, (unsigned)h, (unsigned)t->w, (unsigned)t->h);
        return;
    }
    if (w == t->w && h == t->h && pitch == w * 4 && w >= 256 && h >= 128 && g_cfg.tex_mode) {
        uint32_t f = fingerprint(src, w, h);
        char p[600]; snprintf(p, sizeof p, "%s/tex/%08x.rvt", g_cfg.game_dir, (unsigned)f);
        FILE *o = fopen(p, "rb");
        int in_pack = 0;
        for (uint32_t i = 0; i < npidx && !in_pack; i++) in_pack = pidx[i].page == f;
        if (o) fclose(o);
        if (o || in_pack) { drop(t); t->page = f; return; }
    }
    if (t->w * t->h > 4096u * 4096u) { ar_log("  textura %ux%u demasiado grande\n", (unsigned)w, (unsigned)h); return; }
    /* GLES3 no define GL_BGRA ni GL_BGRA_EXT salvo que se incluya la extension
       EXT_texture_format_BGRA8888; las dos valen 0x80E1. */
    GLenum ext = t->fmt == 87 ? 0x80E1u : GL_RGBA;
    if (!t->id) {
        glGenTextures(1, &t->id); glBindTexture(GL_TEXTURE_2D, t->id);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, (GLsizei)t->w, (GLsizei)t->h, 0, ext, GL_UNSIGNED_BYTE,
                     (w == t->w && h == t->h && pitch == w * 4) ? src : NULL);
        params(t);
        if (w == t->w && h == t->h && pitch == w * 4) return;
    } else glBindTexture(GL_TEXTURE_2D, t->id);
    if (pitch == w * 4) glTexSubImage2D(GL_TEXTURE_2D, 0, (GLint)x, (GLint)y, (GLsizei)w, (GLsizei)h, ext, GL_UNSIGNED_BYTE, src);
    else for (uint32_t i = 0; i < h; i++) glTexSubImage2D(GL_TEXTURE_2D, 0, (GLint)x, (GLint)(y + i), (GLsizei)w, 1, ext, GL_UNSIGNED_BYTE, (const uint8_t *)src + i * pitch);
}
void ar_gfx_tex_free(gtex *t) {
    if (!t) return;
    if (cur_rt == t) cur_rt = NULL;
    for (int i = 0; i < 3; i++) if (cur_tex[i] == t) cur_tex[i] = NULL;
    drop(t); free(t);
}
void ar_gfx_target(gtex *t) { cur_rt = t; }
void ar_gfx_texture(int unit, gtex *t) { if (unit >= 0 && unit < 3) cur_tex[unit] = t; }
void ar_gfx_viewport(const float *v) { vp[0] = (int)v[0]; vp[1] = (int)v[1]; vp[2] = (int)v[2]; vp[3] = (int)v[3]; }
void ar_gfx_scissor(const int32_t *r) { sc[0] = r[0]; sc[1] = r[1]; sc[2] = r[2]; sc[3] = r[3]; }
void ar_gfx_raster(const uint32_t *d) { (void)d; }
void ar_gfx_blend(const uint32_t *d) {
    /* D3D11_BLEND_DESC (32 bits): [0] AlphaToCoverage, [1] BlendEnable, [2] SrcBlend, [3] DestBlend,
       [4] BlendOp, [5] SrcBlendAlpha, [6] DestBlendAlpha, [7] BlendOpAlpha, [8] WriteMask */
    blend[0] = d[1] ? 1 : 0; blend[1] = d[2]; blend[2] = d[3]; blend[3] = d[4];
    blend[4] = d[5]; blend[5] = d[6]; blend[6] = d[7]; blend[7] = d[8];
}
void ar_gfx_sampler(const uint32_t *d) {  /* D3D11_SAMPLER_DESC: [0] Filter, [1] AddressU, [2] AddressV */
    cur_linear = d[0] != 1 ? 1 : 0; if (!g_cfg.pixel_filter) cur_linear = 0;
    cur_wrap = d[1] == 1 || d[2] == 1;  /* WRAP */
}
void ar_gfx_topology(uint32_t t) { topo = t; }
static void bind_target(void) {
    if (!cur_rt || cur_rt->backbuf) { glBindFramebuffer(GL_FRAMEBUFFER, bb_fbo); return; }
    if (!cur_rt->fbo) {
        glGenFramebuffers(1, &cur_rt->fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, cur_rt->fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, cur_rt->id, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { ar_log("  superficie %ux%u: framebuffer incompleto\n", (unsigned)cur_rt->w, (unsigned)cur_rt->h); }
    }
    glBindFramebuffer(GL_FRAMEBUFFER, cur_rt->fbo);
}
void ar_gfx_clear(gtex *t, const float *c) {
    if (!ready) return;
    gtex *save = cur_rt; cur_rt = t; bind_target();
    glViewport(0, 0, (GLsizei)(t && !t->backbuf ? t->w : GAME_W), (GLsizei)(t && !t->backbuf ? t->h : GAME_H));
    glClearColor(c[0], c[1], c[2], c[3]); glClear(GL_COLOR_BUFFER_BIT);
    if (t && !t->backbuf) t->known = 1;
    cur_rt = save;
}
static const prog *gsh_use(const gdraw *d, int *skip) {
    struct gshader *g = d->sh;
    if (!g->state) gsh_compile(g);
    if (g->state < 0) { *skip = g->skip; return NULL; }
    glUseProgram(g->p.id);
    for (int i = 0; i < g->nu; i++) {
        const guni *u = &g->u[i]; float v[36]; int32_t k;
        if (u->loc == -1 || !d->ucb || u->n > 9 || (uint32_t)(u->off + 16 * u->n) > d->ucb_size) continue;
        if (u->is_int) { memcpy(&k, d->ucb + u->off, 4); glUniform1i(u->loc, k); continue; }
        for (int e = 0; e < u->n; e++) memcpy(v + e * u->cols, d->ucb + u->off + 16 * e, 4 * (size_t)u->cols);
        if (u->cols == 1) glUniform1fv(u->loc, u->n, v); else if (u->cols == 2) glUniform2fv(u->loc, u->n, v);
        else if (u->cols == 3) glUniform3fv(u->loc, u->n, v); else glUniform4fv(u->loc, u->n, v);
    }
    return &g->p;
}
static void draw_state_common(const prog *q, const gdraw *d) {
    glUniformMatrix4fv(q->m, 1, GL_FALSE, d->mvp);
    if (q->wz != -1) glUniform4f(q->wz, d->wv ? d->wv[2] : 0, d->wv ? d->wv[6] : 0, d->wv ? d->wv[10] : 0, d->wv ? d->wv[14] : 0);
    if (q->fg != -1) glUniform2f(q->fg, d->fog_start, d->fog_rcp);
    if (q->fy != -1) glUniform1f(q->fy, cur_rt && cur_rt->backbuf ? 1.0f : -1.0f);
    if (q->fc != -1) glUniform4f(q->fc, d->fog_col[0], d->fog_col[1], d->fog_col[2], d->fog ? 1.0f : 0.0f);
    if (d->atest && q->ar != -1) glUniform1f(q->ar, d->aref);
}
void ar_gfx_draw(const gdraw *d) {
    static const GLenum T[6] = {0, GL_POINTS, GL_LINES, GL_LINE_STRIP, GL_TRIANGLES, GL_TRIANGLE_STRIP};
    if (!ready) return;
    if (!d->count || !d->verts || topo < 1 || topo > 5 || !d->mvp) { n_skip++; return; }
    gdraw vis = *d; d = &vis;
    gtex *t = d->textured ? cur_tex[0] : NULL;
    if (t && !t->id && t->page) page_load(t);
    if (d->textured && (!t || !t->id)) { n_skip++; return; }
    bind_target();
    gtex *rt = (cur_rt && !cur_rt->backbuf) ? cur_rt : NULL;
    glViewport(vp[0], rt ? (int)(rt->h - vp[1] - vp[3]) : vp[1], vp[2], vp[3]);
    if (scissor_on) { glEnable(GL_SCISSOR_TEST); glScissor(sc[0], rt ? (int)(rt->h - sc[1] - sc[3]) : sc[1], sc[2], sc[3]); } else glDisable(GL_SCISSOR_TEST);
    if (blend[0]) {
        glEnable(GL_BLEND); glBlendFuncSeparate(factor(blend[1]), factor(blend[2]), factor(blend[4]), factor(blend[5]));
        glBlendEquationSeparate(eq(blend[3]), eq(blend[6]));
    } else glDisable(GL_BLEND);
    glColorMask(blend[7] & 1 ? GL_TRUE : GL_FALSE, blend[7] & 2 ? GL_TRUE : GL_FALSE, blend[7] & 4 ? GL_TRUE : GL_FALSE, blend[7] & 8 ? GL_TRUE : GL_FALSE);
    int pal = t && t->page && t->slot >= 0 && pal_of[t->slot] != NULL;
    uint8_t *np = NULL;
    if (d->sh && d->sh->hash == COLOR_REPLACE && t && pal && d->ucb && d->ucb_size >= 720) {
        int special; memcpy(&special, d->ucb + 688, 4);
        if (!special || d->sh->state < 0 || ar_opt_fx()) { np = pal_get(t, d->ucb); if (np) { vis.sh = NULL; vis.atest = 0; vis.fog = 0; } }
    }
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, t ? t->id : white);
    if (pal && pal_of[t->slot]) {  /* paleta base de la pagina (o la cambiada, si np) */
        glActiveTexture(GL_TEXTURE1);
        if (np) { glBindTexture(GL_TEXTURE_2D, t->fbo); glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 1, GL_RGBA, GL_UNSIGNED_BYTE, np); }
        else glBindTexture(GL_TEXTURE_2D, t->fbo);
        glActiveTexture(GL_TEXTURE0);
    }
    if (t) {
        t->used = frame;
        if (!pal && t->linear != cur_linear) { GLint f = cur_linear ? GL_LINEAR : GL_NEAREST; t->linear = cur_linear;
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, f); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, f); }
        if (!pal && t->wrap != cur_wrap) { GLint f = cur_wrap ? GL_REPEAT : GL_CLAMP_TO_EDGE; t->wrap = cur_wrap;
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, f); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, f); }
    }
    prog *base = pal && t && t->id && t->page ? (d->atest ? &P_pal_test : &P_pal) : (d->atest ? &P_test : &P_plain);
    int skip = 0; const prog *q = NULL;
    if (d->sh) q = gsh_use(d, &skip);
    if (skip) { n_skip++; return; }
    if (!q) { q = base; glUseProgram(q->id); }
    draw_state_common(q, d);
    if (q->s != -1) glUniform1i(q->s, 0);
    if (pal && q->pal != -1) glUniform1i(q->pal, 1);
    int use_c = q->use_c, use_t = q->use_t;
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, (GLsizei)d->stride, d->verts + d->o_pos);
    if (!use_c || d->o_col < 0) { glDisableVertexAttribArray(1); glVertexAttrib4f(1, 1, 1, 1, 1); }
    else { glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, (GLsizei)d->stride, d->verts + d->o_col); }
    if (!use_t || d->o_tex < 0) { glDisableVertexAttribArray(2); glVertexAttrib2f(2, 0, 0); }
    else { glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, (GLsizei)d->stride, d->verts + d->o_tex); }
    glDrawArrays(T[topo], 0, (GLsizei)d->count);
    n_draw++;
    if (np) glActiveTexture(GL_TEXTURE0);
}

/* --- HUD (texto del port) --- */
#include "hud_font.h"
static GLuint hud_tex; static int hud_ver = -1;
static char hud_text[768];
void ar_gfx_ui_hud(const char *text, int version) {
    if (!text) return;
    if (version == hud_ver && !strcmp(text, hud_text)) return;
    hud_ver = version; snprintf(hud_text, sizeof hud_text, "%s", text);
    ar_gfx_hud_changed = 1;
}
static void hud_draw(void) {
    if (!hud_text[0]) return;
    static uint32_t px[HUD_W * HUD_H]; int rows = 0, x = 2, y = 2, wide = 0;
    if (ar_gfx_hud_changed || !hud_tex) {
        memset(px, 0, sizeof px);
        for (const char *c = hud_text; *c; c++) { if (*c == '\n') { if (x > wide) wide = x; x = 2; y += 9; } else x += 6; }
        rows = y + 7; if (wide > HUD_W - 2) wide = HUD_W - 2;
        for (int j = 0; j < rows && j < HUD_H; j++) for (int i = 0; i < wide + 2; i++) px[j * HUD_W + i] = 0xB0000000u;
        x = 2; y = 2;
        for (const char *c = hud_text; *c; c++) {
            if (*c == '\n') { x = 2; y += 9; continue; }
            int k = *c - ' '; if (k >= 0 && k < 59 && x < HUD_W - 6 && y < HUD_H - 8) for (int i = 0; i < 5; i++) for (int j = 0; j < 7; j++) if (FONT[k][i] >> j & 1) px[(y + j) * HUD_W + x + i] = 0xFFFFFFFFu;
            x += 6;
        }
        if (!hud_tex) { glGenTextures(1, &hud_tex); glBindTexture(GL_TEXTURE_2D, hud_tex); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, HUD_W, HUD_H, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST); }
        else { glBindTexture(GL_TEXTURE_2D, hud_tex); glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, HUD_W, HUD_H, GL_RGBA, GL_UNSIGNED_BYTE, px); }
        ar_gfx_hud_changed = 0;
    }
    /* de arriba a la izquierda, a 2x: el tamano real depende del SurfaceView */
    static const float ID[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float sw = (float)surf_w, sh = (float)surf_h;
    float w = 2 * (float)HUD_W / sw, h = 2 * (float)HUD_H / sh;  /* 1:1 en pixeles del SurfaceView */
    float x0 = -1, x1 = x0 + w, y0 = 1, y1 = y0 - h;
    const float v[4][9] = {{x0, y0, 0, 1, 1, 1, 1, 0, 0}, {x1, y0, 0, 1, 1, 1, 1, 1, 0}, {x0, y1, 0, 1, 1, 1, 1, 0, 1}, {x1, y1, 0, 1, 1, 1, 1, 1, 1}};
    glViewport(0, 0, surf_w, surf_h);
    glDisable(GL_SCISSOR_TEST); glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); glBlendEquation(GL_FUNC_ADD);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, hud_tex); glUseProgram(P_plain.id);
    glUniformMatrix4fv(P_plain.m, 1, GL_FALSE, ID); glUniform4f(P_plain.wz, 0, 0, 0, 0); glUniform2f(P_plain.fg, 0, 0);
    glUniform1f(P_plain.fy, 1); glUniform1i(P_plain.s, 0); glUniform4f(P_plain.fc, 0, 0, 0, 0);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 36, v[0]);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 36, v[0] + 3);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 36, v[0] + 7);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}
static void quad(prog *q, GLuint tex, int bilinear) {
    static const float ID[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    const float v[4][9] = {{-1, 1, 0, 1, 1, 1, 1, 0, 0}, {1, 1, 0, 1, 1, 1, 1, 1, 0}, {-1, -1, 0, 1, 1, 1, 1, 0, 1}, {1, -1, 0, 1, 1, 1, 1, 1, 1}};
    glUseProgram(q->id);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, bilinear ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, bilinear ? GL_LINEAR : GL_NEAREST);
    glUniformMatrix4fv(q->m, 1, GL_FALSE, ID);
    if (q->wz != -1) glUniform4f(q->wz, 0, 0, 0, 0);
    if (q->fg != -1) glUniform2f(q->fg, 0, 0);
    if (q->fy != -1) glUniform1f(q->fy, 1);
    if (q->s != -1) glUniform1i(q->s, 0);
    if (q->fc != -1) glUniform4f(q->fc, 0, 0, 0, 0);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 36, v[0]);
    glDisableVertexAttribArray(1); glVertexAttrib4f(1, 1, 1, 1, 1);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, 36, v[0] + 7);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}
void ar_gfx_set_surface(int w, int h) { surf_w = w > 0 ? w : 960; surf_h = h > 0 ? h : 540; }
void ar_gfx_frame_begin(void) { frame++; ar_gfx_frame = frame; if (!ready) ar_gfx_init(); }
void ar_gfx_present(void) {
    if (!ready) return;
    int x, y, w, h;
    if (!g_cfg.keep_aspect) { x = 0; y = 0; w = surf_w; h = surf_h; }
    else {  /* 16:9 centrado */
        float sx = (float)surf_w / GAME_W, sy = (float)surf_h / GAME_H, s = sx < sy ? sx : sy;
        w = (int)(GAME_W * s + 0.5f); h = (int)(GAME_H * s + 0.5f); x = (surf_w - w) / 2; y = (surf_h - h) / 2;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDisable(GL_SCISSOR_TEST); glDisable(GL_BLEND); glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glViewport(0, 0, surf_w, surf_h);
    glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
    glViewport(x, y, w, h);
    quad(&P_plain, bb_tex, g_cfg.keep_aspect && g_cfg.pixel_filter);
    hud_draw();
    if (frame <= 2 || frame % 600 == 0)
        ar_log("fotograma %u: %u dibujos, %u saltados, %u paginas\n", (unsigned)frame, (unsigned)n_draw, (unsigned)n_skip, (unsigned)npages);
}
