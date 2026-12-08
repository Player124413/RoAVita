/* Mods y sistema de archivos virtual del port de Android.
   Dos clases de mods conviven:
   1. Mods locales (mods/<nombre>/): cualquier archivo del juego puede sustituirse (data.win, audiogroup1.dat,
      *.ogg, tex/, shdr/...). El archivo puede estar en la raiz del mod o dentro de files/ o data/.
      Metadatos opcionales en mod.json: {"name": "...", "author": "...", "description": "..."}.
   2. Mods del Workshop de Steam (Rivals_Scripting): <workshop>/<id>/ con el contenido del item; se anaden
      como un mod mas con nombre workshop_<id>. La app monta ahi la carpeta si el usuario copia sus talleres.
   El juego cree estar en C:\Rivals (GetModuleFileNameW); toda ruta de Windows pasa por ar_path(), que
   resuelve las lecturas contra los mods activos (en orden de prioridad: el primero que trae el archivo gana)
   y manda las escrituras al guardado real. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>
#include "ar.h"
#include "ar_internal.h"

#define NMAX 128
typedef struct {
    char dir[512];       /* carpeta real del mod */
    char name[128];      /* identificador (nombre de carpeta) */
    char title[160];     /* nombre visible (mod.json o el de carpeta) */
    char author[96];
    char desc[256];
    char version[32];
    int enabled, workshop;
} amod;
static amod mods[NMAX];
static int nmods;
static char ws_dir[600];  /* carpeta del Workshop montada por el Launcher (vacia si no hay) */
static char summary[1024];

int ar_fs_stat_file(const char *p) { struct stat st; return stat(p, &st) == 0 && !S_ISDIR(st.st_mode); }
int ar_fs_stat_dir(const char *p) { struct stat st; return stat(p, &st) == 0 && S_ISDIR(st.st_mode); }
void ar_fs_mkdirs(const char *path) {
    char b[600]; snprintf(b, sizeof b, "%s", path);
    for (char *s = b + 1; *s; s++) if (*s == '/') { *s = 0; mkdir(b, 0777); *s = '/'; }
    mkdir(b, 0777);
}
#define stat_file ar_fs_stat_file
#define stat_dir ar_fs_stat_dir
#define mkdirs ar_fs_mkdirs
static void ensure_dirs(void) {
    if (g_cfg.save_dir[0]) mkdirs(g_cfg.save_dir);
    if (g_cfg.mods_dir[0]) mkdirs(g_cfg.mods_dir);
    if (g_cfg.game_dir[0]) mkdirs(g_cfg.game_dir);
}

/* --- lectura de mod.json (basta con buscar las claves: no hace falta un parser completo) --- */
static void json_str(const char *j, const char *key, char *out, int max) {
    char pat[40]; snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *p = strstr(j, pat);
    out[0] = 0;
    if (!p) return;
    p = strchr(p + strlen(pat), ':');
    if (!p) return;
    p = strchr(p, '"');
    if (!p) return;
    p++;
    int i = 0;
    while (*p && *p != '"' && i < max - 1) {
        if (*p == '\\' && p[1]) p++;
        out[i++] = *p++;
    }
    out[i] = 0;
}
static void read_meta(amod *m) {
    char p[600], j[8192];
    snprintf(m->title, sizeof m->title, "%s", m->name);
    snprintf(p, sizeof p, "%s/mod.json", m->dir);
    FILE *f = fopen(p, "rb");
    if (!f) return;
    int n = (int)fread(j, 1, sizeof j - 1, f); fclose(f);
    if (n <= 0) return;
    j[n] = 0;
    char v[160];
    json_str(j, "name", v, sizeof v); if (v[0]) snprintf(m->title, sizeof m->title, "%s", v);
    json_str(j, "author", m->author, sizeof m->author);
    json_str(j, "description", m->desc, sizeof m->desc);
    json_str(j, "version", m->version, sizeof m->version);
}

static int enabled_list_has(const char *list, const char *name) {
    const char *p = list;
    while (p && *p) {
        while (*p == ';' || *p == '\n' || *p == ' ' || *p == '|') p++;
        const char *e = p;
        while (*e && *e != ';' && *e != '\n' && *e != '|') e++;
        size_t k = (size_t)(e - p);
        while (k && p[k - 1] == ' ') k--;
        if (k && strlen(name) == k && !strncasecmp(p, name, k)) return 1;
        p = e;
    }
    return 0;
}

/* posicion de name en g_cfg.enabled_mods; -1 si no esta */
static int list_rank(const char *name) {
    const char *p = g_cfg.enabled_mods;
    int k = 0;
    while (p && *p) {
        while (*p == ';' || *p == '\n' || *p == ' ' || *p == '|') p++;
        const char *e = p;
        while (*e && *e != ';' && *e != '\n' && *e != '|') e++;
        size_t n = (size_t)(e - p);
        while (n && p[n - 1] == ' ') n--;
        if (n && strlen(name) == n && !strncasecmp(p, name, n)) return k;
        k++;
        p = e;
    }
    return -1;
}
static int mods_cmp(const amod *a, const amod *b) {
    if (a->enabled != b->enabled) return b->enabled - a->enabled;  /* activos primero */
    if (a->enabled) {
        int ra = list_rank(a->name), rb = list_rank(b->name);
        if (ra >= 0 || rb >= 0) return (ra < 0 ? 1 << 20 : ra) - (rb < 0 ? 1 << 20 : rb);
    }
    return strcmp(a->name, b->name);
}

static void add_mod(const char *dir, const char *name, int workshop) {
    if (nmods >= NMAX) return;
    for (int i = 0; i < nmods; i++) if (!strcmp(mods[i].name, name)) return;
    amod *m = &mods[nmods];
    memset(m, 0, sizeof *m);
    snprintf(m->dir, sizeof m->dir, "%s", dir);
    snprintf(m->name, sizeof m->name, "%s", name);
    m->workshop = workshop;
    read_meta(m);
    m->enabled = enabled_list_has(g_cfg.enabled_mods, m->name);
    nmods++;
}

void ar_mods_scan(void) {
    nmods = 0;
    if (!g_cfg.mods_dir[0]) return;
    ensure_dirs();
    DIR *d = opendir(g_cfg.mods_dir);
    if (d) {
        struct dirent *e;
        while ((e = readdir(d))) {
            if (e->d_name[0] == '.') continue;
            char p[600]; snprintf(p, sizeof p, "%.480s/%.100s", g_cfg.mods_dir, e->d_name);
            if (stat_dir(p)) add_mod(p, e->d_name, 0);
        }
        closedir(d);
    }
    /* el Workshop montado por el Launcher: cada <id>/ es un mod mas */
    if (ws_dir[0]) {
        DIR *w = opendir(ws_dir);
        if (w) {
            struct dirent *e;
            while ((e = readdir(w))) {
                if (e->d_name[0] == '.' || !isdigit((unsigned char)e->d_name[0])) continue;
                char p[900], name[160]; snprintf(p, sizeof p, "%.600s/%.100s", ws_dir, e->d_name);
                snprintf(name, sizeof name, "workshop_%.140s", e->d_name);
                if (stat_dir(p)) add_mod(p, name, 1);
            }
            closedir(w);
        }
    }
    /* orden de prioridad: los activos primero, y entre ellos en el orden de g_cfg.enabled_mods
       (el Launcher guarda ahi la lista ya ordenada); los inactivos al final por nombre de carpeta */
    for (int i = 1; i < nmods; i++) {  /* insercion estable sobre el orden de readdir */
        amod t = mods[i];
        int j = i - 1;
        while (j >= 0 && mods_cmp(&mods[j], &t) > 0) { mods[j + 1] = mods[j]; j--; }
        mods[j + 1] = t;
    }
    /* resumen para el registro y el Launcher */
    int k = 0; summary[0] = 0;
    for (int i = 0; i < nmods; i++)
        k += snprintf(summary + k, sizeof summary - (size_t)k, "%s%s (%s)%s", i ? "; " : "", mods[i].name,
                      mods[i].enabled ? "activo" : "inactivo", i + 1 < nmods ? "" : "");
    if (nmods) ar_log("mods: %s\n", summary);
}

void ar_mods_mount_workshop(const char *dlc_dir) {
    snprintf(ws_dir, sizeof ws_dir, "%s", dlc_dir ? dlc_dir : "");
    if (ws_dir[0] && !ar_fs_stat_dir(ws_dir)) {
        ar_log("workshop: no esta %s\n", ws_dir);
        ws_dir[0] = 0;
    }
    ar_mods_scan();  /* vuelve a enumerar: mods locales + items del Workshop */
}

int ar_mods_count(void) { return nmods; }
const char *ar_mods_summary(void) { return summary; }

int ar_mods_enabled(const char *name) {
    for (int i = 0; i < nmods; i++) if (!strcasecmp(mods[i].name, name)) return mods[i].enabled;
    return 0;
}
static void rebuild_enabled(void) {  /* g_cfg.enabled_mods = los activos en orden de prioridad */
    int k = 0;
    for (int i = 0; i < nmods; i++) if (mods[i].enabled && k < (int)sizeof g_cfg.enabled_mods - 130)
        k += snprintf(g_cfg.enabled_mods + k, sizeof g_cfg.enabled_mods - (size_t)k, "%s%s", k ? ";" : "", mods[i].name);
}
void ar_mods_set_enabled(const char *name, int on) {
    for (int i = 0; i < nmods; i++) if (!strcasecmp(mods[i].name, name)) {
        mods[i].enabled = on != 0;
        ar_log("mod %s: %s\n", mods[i].name, on ? "activo" : "inactivo");
    }
    rebuild_enabled();
}
void ar_mods_move(const char *name, int dir) {  /* prioridad: intercambia con el vecino del mismo estado */
    for (int i = 0; i < nmods; i++) if (!strcasecmp(mods[i].name, name)) {
        int j = i + (dir < 0 ? -1 : 1);
        if (j < 0 || j >= nmods || mods[j].enabled != mods[i].enabled) return;
        amod t = mods[i]; mods[i] = mods[j]; mods[j] = t;
        rebuild_enabled();
        return;
    }
}

/* Busca rel_path en los mods activos. Devuelve 1 y la ruta real en out. */
int ar_mods_resolve_read(const char *rel, char *out, int max) {
    if (!rel || !rel[0]) return 0;
    while (*rel == '/' || *rel == '\\') rel++;
    if (strstr(rel, "..")) return 0;  /* nada de salirse de la carpeta del mod */
    for (int i = 0; i < nmods; i++) {
        if (!mods[i].enabled) continue;
        static const char *const SUB[] = { "", "files/", "data/" };
        for (int s = 0; s < 3; s++) {
            char p[900];
            snprintf(p, sizeof p, "%.470s/%s%.400s", mods[i].dir, SUB[s], rel);
            if (stat_file(p)) { snprintf(out, max, "%s", p); return 1; }
        }
    }
    return 0;
}

/* --- rutas de Windows -> rutas reales --- */
static void norm(const char *win, char *out) {  /* barras invertidas a '/', sin //?/ y sin .\ */
    int k = 0;
    const char *p = win;
    if (!strncmp(p, "\\\\?\\", 4)) p += 4;
    if (!strncmp(p, "\\\\.\\", 4)) p += 4;
    for (; *p && k < 900; p++) out[k++] = *p == '\\' ? '/' : *p;
    out[k] = 0;
    char *s = out;
    while (s[0] == '.' && s[1] == '/') s += 2;
    if (s != out) memmove(out, s, strlen(s) + 1);
}

/* Devuelve en rel la parte que corresponde a la carpeta del juego (para el VFS), o NULL si la ruta es
   de guardado (los mods no tocan el guardado). */
static const char *game_rel(const char *win) {
    static char b[900];
    norm(win, b);
    const char *p = b;
    if (isalpha((unsigned char)p[0]) && p[1] == ':') {
        p += 2; if (*p == '/') p++;
        if (!strncasecmp(p, "Rivals/", 7)) p += 7;
        else if (!strcasecmp(p, "Rivals")) p += 6;
        else return NULL;   /* C:\Users\...: guardado */
    }
    return p;
}

static int has_mods(void) {
    for (int i = 0; i < nmods; i++) if (mods[i].enabled) return 1;
    return 0;
}

void ar_path(const char *win, char *out, int max, int for_write) {
    char b[900];
    if (!win) win = "";
    norm(win, b);
    const char *rel = game_rel(win);
    if (rel) {
        if (!for_write && has_mods()) {
            char m[900];
            if (ar_mods_resolve_read(rel, m, sizeof m)) { snprintf(out, max, "%s", m); return; }
        }
        if (g_cfg.game_dir[0]) snprintf(out, max, "%s/%s", g_cfg.game_dir, rel);
        else snprintf(out, max, "%s", rel);
    } else {
        /* fuera de C:\Rivals: todo va al guardado, imitando la carpeta de Windows */
        const char *p = b;
        if (g_cfg.save_dir[0]) snprintf(out, max, "%s/home/%s", g_cfg.save_dir, p);
        else snprintf(out, max, "%s", p);
        ensure_dirs();
    }
    /* Windows acepta "carpeta\" con barra final; posix no */
    for (size_t n = strlen(out); n > 1 && out[n - 1] == '/'; n--) out[n - 1] = 0;
}

void ar_mods_init(void) {
    ensure_dirs();
    ar_mods_scan();
}

/* --- enumeracion del Workshop para Rivals_Scripting (imports_ext.c) --- */
int ar_workshop_count(void) {
    int n = 0;
    for (int i = 0; i < nmods; i++) if (mods[i].workshop) n++;
    return n;
}
const char *ar_workshop_name(int i) {
    int k = 0;
    for (int j = 0; j < nmods; j++) if (mods[j].workshop) { if (k == i) return mods[j].title; k++; }
    return NULL;
}
