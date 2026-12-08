/* Capa nativa de Android: archivos y carpetas de KERNEL32 sobre POSIX (open/read/write/lseek/opendir),
   la tabla de identificadores y la traduccion de rutas (ar_path, con el sistema de Mods delante).
   El juego cree estar en C:\Rivals (GetModuleFileNameW); sus archivos (data.win, audiogroup*.dat,
   LOC_*.txt...) estan en g_cfg.game_dir. Las rutas de guardado (C:\Users\...\AppData\Local\...\Rivals
   of Aether) van a g_cfg.save_dir/home/... */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <errno.h>
#include "ar.h"
#include "ar_internal.h"

static int oflags(uint32_t acc, uint32_t disp) {
    int fl = (acc & 0x40000000u) ? ((acc & 0x80000000u) ? O_RDWR : O_WRONLY) : O_RDONLY;
    switch (disp) {
    case 1: fl |= O_CREAT | O_EXCL; break;   /* CREATE_NEW */
    case 2: fl |= O_CREAT | O_TRUNC; break;  /* CREATE_ALWAYS */
    case 4: fl |= O_CREAT; break;            /* OPEN_ALWAYS */
    case 5: fl |= O_TRUNC; break;            /* TRUNCATE_EXISTING */
    }
    return fl;
}

/* CreateFileW(nombre, acceso, compartir, seguridad, disposicion, flags, plantilla) */
IMP(KERNEL32, CreateFileW) {
    UNUSED_REGS; FIRST("CreateFileW");
    char wn[600], vp[900];
    ar_w2u8(ARG(0), wn, sizeof wn);
    if (!wn[0]) { ar_last_error = 3; RET(7, 0xFFFFFFFFu); }
    /* los grupos de audio 2-9 no se cargan enteros (128 MB): el juego sigue sin musica hasta tener
       audio en streaming; los efectos y el grupo 1 si estan */
    { const char *b = strrchr(wn, '\\'); b = b ? b + 1 : wn;
      if (!strncasecmp(b, "audiogroup", 10) && b[10] >= '2' && b[10] <= '9') {
          static int once; if (!once++) ar_log("  audio: %s y siguientes no se cargan\n", b);
          ar_last_error = 2; RET(7, 0xFFFFFFFFu);
      } }
    int write = (ARG(1) & 0x40000000u) || ARG(4) == 1 || ARG(4) == 2 || ARG(4) == 4 || ARG(4) == 5;
    ar_path(wn, vp, sizeof vp, write);
    if (write) ar_fs_mkdirs(vp);
    int fd = open(vp, oflags(ARG(1), ARG(4)), 0666);
    if (fd < 0) { ar_last_error = (ARG(4) == 1) ? 80 : 2; RET(7, 0xFFFFFFFFu); }
    uint32_t h = ar_handle_new(AH_FILE);
    ar_handle *v = ar_handle_get(h, AH_FILE);
    if (!v) { close(fd); RET(7, 0xFFFFFFFFu); }
    v->fd = fd;
    ar_last_error = 0;
    RET(7, h);
}
IMP(KERNEL32, ReadFile) {
    UNUSED_REGS; FIRST("ReadFile");
    ar_handle *v = ar_handle_get(ARG(0), AH_FILE);
    if (!v) { if (ARG(3)) ST32(ARG(3), 0); ar_last_error = 6; RET(5, 0); }
    ssize_t r = read(v->fd, P(ARG(1)), ARG(2));
    if (ARG(3)) ST32(ARG(3), r > 0 ? (uint32_t)r : 0);
    RET(5, r >= 0);
}
uint32_t ar_file_write(uint32_t h, uint32_t buf, uint32_t n, uint32_t done) {
    ar_handle *v = ar_handle_get(h, AH_FILE);
    if (!v) return 0;
    ssize_t r = write(v->fd, P(buf), n);
    if (done) ST32(done, r > 0 ? (uint32_t)r : 0);
    return r >= 0;
}
/* SetFilePointerEx(h, distancia, *nueva posicion, metodo) */
IMP(KERNEL32, SetFilePointerEx) {
    UNUSED_REGS; FIRST("SetFilePointerEx");
    ar_handle *v = ar_handle_get(ARG(0), AH_FILE);
    if (!v) { ar_last_error = 6; RET(4, 0); }
    int64_t d = (int64_t)((uint64_t)ARG(1) | ((uint64_t)ARG(2) << 32));
    off_t r = lseek(v->fd, (off_t)d, (int)ARG(3));  /* FILE_BEGIN/CURRENT/END = SEEK_SET/CUR/END */
    if (r < 0) { ar_last_error = 131; RET(4, 0); }
    if (ARG(4)) { ST32(ARG(4), (uint32_t)r); ST32(ARG(4) + 4, (uint32_t)((uint64_t)r >> 32)); }
    RET(4, 1);
}
IMP(KERNEL32, SetFilePointer) {  /* version antigua: retorna la posicion baja directamente */
    UNUSED_REGS; FIRST("SetFilePointer");
    ar_handle *v = ar_handle_get(ARG(0), AH_FILE);
    if (!v) RET(4, 0xFFFFFFFFu);
    int64_t d = (int64_t)(int32_t)ARG(1);
    if (ARG(4)) d = (int64_t)((uint64_t)(uint32_t)ARG(1) | ((uint64_t)LD32(ARG(4)) << 32));  /* distancia de 64 bits */
    off_t r = lseek(v->fd, (off_t)d, (int)ARG(3));
    if (r < 0) RET(4, 0xFFFFFFFFu);
    if (ARG(2)) ST32(ARG(2), (uint32_t)((uint64_t)r >> 32));
    RET(4, (uint32_t)r);
}
IMP(KERNEL32, GetFileSizeEx) {
    UNUSED_REGS; FIRST("GetFileSizeEx");
    ar_handle *v = ar_handle_get(ARG(0), AH_FILE);
    if (!v) { ar_last_error = 6; RET(2, 0); }
    off_t cur = lseek(v->fd, 0, SEEK_CUR), end = lseek(v->fd, 0, SEEK_END);
    lseek(v->fd, cur, SEEK_SET);
    ST32(ARG(1), (uint32_t)end); ST32(ARG(1) + 4, (uint32_t)((uint64_t)end >> 32));
    RET(2, 1);
}
IMP(KERNEL32, GetFileSize) {
    UNUSED_REGS; FIRST("GetFileSize");
    ar_handle *v = ar_handle_get(ARG(0), AH_FILE);
    if (!v) RET(2, 0xFFFFFFFFu);
    off_t cur = lseek(v->fd, 0, SEEK_CUR), end = lseek(v->fd, 0, SEEK_END);
    lseek(v->fd, cur, SEEK_SET);
    if (ARG(1)) ST32(ARG(1), (uint32_t)((uint64_t)end >> 32));
    RET(2, (uint32_t)end);
}
IMP(KERNEL32, SetEndOfFile) {
    UNUSED_REGS; FIRST("SetEndOfFile");
    ar_handle *v = ar_handle_get(ARG(0), AH_FILE);
    if (!v) RET(1, 0);
    off_t cur = lseek(v->fd, 0, SEEK_CUR);
    RET(1, ftruncate(v->fd, cur) == 0);
}
IMP(KERNEL32, GetFileInformationByHandle) {
    UNUSED_REGS; FIRST("GetFileInformationByHandle");
    ar_handle *v = ar_handle_get(ARG(0), AH_FILE);
    if (!v) RET(2, 0);
    struct stat st; memset(&st, 0, sizeof st); fstat(v->fd, &st);
    memset(P(ARG(1)), 0, 52);  /* BY_HANDLE_FILE_INFORMATION */
    ST32(ARG(1), 0x80);
    ST32(ARG(1) + 28, (uint32_t)((uint64_t)st.st_size >> 32)); ST32(ARG(1) + 32, (uint32_t)st.st_size);
    ST32(ARG(1) + 40, 1);
    RET(2, 1);
}
IMP(KERNEL32, GetFileType) { UNUSED_REGS; FIRST("GetFileType"); RET(1, 1); }  /* FILE_TYPE_DISK */
IMP(KERNEL32, GetFinalPathNameByHandleW) { UNUSED_REGS; FIRST("GetFinalPathNameByHandleW"); RET(4, 0); }

/* --- atributos y carpetas --- */
static uint32_t attrs_of(const char *vp, struct stat *st) {
    if (stat(vp, st) < 0) return 0xFFFFFFFFu;
    return S_ISDIR(st->st_mode) ? 0x10u : 0x80u;  /* DIRECTORY / NORMAL */
}
IMP(KERNEL32, GetFileAttributesW) {
    UNUSED_REGS; FIRST("GetFileAttributesW");
    char wn[600], vp[900];
    ar_w2u8(ARG(0), wn, sizeof wn);
    if (!wn[0]) { ar_last_error = 3; RET(1, 0xFFFFFFFFu); }
    ar_path(wn, vp, sizeof vp, 0);
    struct stat st; uint32_t a = attrs_of(vp, &st);
    if (a == 0xFFFFFFFFu) {
        /* una carpeta pedida con barra final no existe para stat en algunos dispositivos */
        size_t n = strlen(vp);
        if (n && vp[n - 1] == '/') { vp[n - 1] = 0; a = attrs_of(vp, &st); }
        if (a == 0xFFFFFFFFu) { ar_last_error = 2; RET(1, a); }
    }
    RET(1, a);
}
IMP(KERNEL32, GetFileAttributesExW) {
    UNUSED_REGS; FIRST("GetFileAttributesExW");
    char wn[600], vp[900];
    ar_w2u8(ARG(0), wn, sizeof wn);
    if (!wn[0]) { ar_last_error = 3; RET(3, 0); }
    ar_path(wn, vp, sizeof vp, 0);
    struct stat st; uint32_t a = attrs_of(vp, &st);
    if (a == 0xFFFFFFFFu) { ar_last_error = 2; RET(3, 0); }
    memset(P(ARG(2)), 0, 36);  /* WIN32_FILE_ATTRIBUTE_DATA */
    ST32(ARG(2), a);
    ST32(ARG(2) + 28, (uint32_t)((uint64_t)st.st_size >> 32)); ST32(ARG(2) + 32, (uint32_t)st.st_size);
    RET(3, 1);
}
IMP(KERNEL32, SetFileAttributesW) { UNUSED_REGS; FIRST("SetFileAttributesW"); RET(2, 1); }
IMP(KERNEL32, CreateDirectoryW) {
    UNUSED_REGS; FIRST("CreateDirectoryW");
    char wn[600], vp[900]; ar_w2u8(ARG(0), wn, sizeof wn); ar_path(wn, vp, sizeof vp, 1);
    ar_fs_mkdirs(vp);
    int r = mkdir(vp, 0777);
    if (r < 0 && errno != 0) ar_last_error = 183;  /* ERROR_ALREADY_EXISTS */
    RET(2, r >= 0 || errno == EEXIST);
}
IMP(KERNEL32, RemoveDirectoryW) {
    UNUSED_REGS; FIRST("RemoveDirectoryW");
    char wn[600], vp[900]; ar_w2u8(ARG(0), wn, sizeof wn); ar_path(wn, vp, sizeof vp, 1);
    RET(1, rmdir(vp) == 0);
}
IMP(KERNEL32, DeleteFileW) {
    UNUSED_REGS; FIRST("DeleteFileW");
    char wn[600], vp[900]; ar_w2u8(ARG(0), wn, sizeof wn); ar_path(wn, vp, sizeof vp, 1);
    int r = unlink(vp);
    if (r < 0) ar_last_error = 2;
    RET(1, r == 0);
}
IMP(KERNEL32, MoveFileExW) {
    UNUSED_REGS; FIRST("MoveFileExW");
    char a[600], b[600], va[900], vb[900];
    ar_w2u8(ARG(0), a, sizeof a); ar_w2u8(ARG(1), b, sizeof b);
    ar_path(a, va, sizeof va, 1); ar_path(b, vb, sizeof vb, 1);
    if (ARG(2) & 1) unlink(vb);  /* MOVEFILE_REPLACE_EXISTING */
    RET(3, rename(va, vb) == 0);
}
IMP(KERNEL32, MoveFileA) {
    UNUSED_REGS; FIRST("MoveFileA");
    char a[600], b[600], va[900], vb[900];
    snprintf(a, sizeof a, "%.500s", (const char *)P(ARG(0))); snprintf(b, sizeof b, "%.500s", (const char *)P(ARG(1)));
    ar_path(a, va, sizeof va, 1); ar_path(b, vb, sizeof vb, 1);
    RET(2, rename(va, vb) == 0);
}
IMP(KERNEL32, CopyFileW) {
    UNUSED_REGS; FIRST("CopyFileW");
    char a[600], b[600], va[900], vb[900];
    ar_w2u8(ARG(0), a, sizeof a); ar_w2u8(ARG(1), b, sizeof b);
    ar_path(a, va, sizeof va, 0); ar_path(b, vb, sizeof vb, 1);
    FILE *i = fopen(va, "rb"), *o = i ? fopen(vb, "wb") : NULL;
    if (!o) { if (i) fclose(i); RET(3, 0); }
    char buf[65536]; size_t n;
    while ((n = fread(buf, 1, sizeof buf, i)) > 0) fwrite(buf, 1, n, o);
    fclose(i); fclose(o);
    RET(3, 1);
}
IMP(KERNEL32, GetDriveTypeW) { UNUSED_REGS; FIRST("GetDriveTypeW"); RET(1, 3); }  /* DRIVE_FIXED */
/* GetFullPathNameW(nombre, cch, buffer, parte): relativas respecto a C:\Rivals */
IMP(KERNEL32, GetFullPathNameW) {
    UNUSED_REGS; FIRST("GetFullPathNameW");
    char wn[600], full[900]; ar_w2u8(ARG(0), wn, sizeof wn);
    if (isalpha((unsigned char)wn[0]) && wn[1] == ':') snprintf(full, sizeof full, "%s", wn);
    else snprintf(full, sizeof full, "C:\\Rivals\\%s", (wn[0] == '.' && (wn[1] == '\\' || wn[1] == '/')) ? wn + 2 : wn);
    for (char *s = full; *s; s++) if (*s == '/') *s = '\\';
    uint32_t n = (uint32_t)strlen(full);
    if (ARG(1) <= n) RET(4, n + 1);
    ar_u82w(full, ARG(2), (int)ARG(1));
    if (ARG(3)) { char *sl = strrchr(full, '\\'); ST32(ARG(3), ARG(2) + 2u * (uint32_t)(sl ? sl + 1 - full : 0)); }
    RET(4, n);
}
/* ExpandEnvironmentStringsW: %LOCALAPPDATA%, %APPDATA%, %USERPROFILE%, %TEMP% */
IMP(KERNEL32, ExpandEnvironmentStringsW) {
    UNUSED_REGS; FIRST("ExpandEnvironmentStringsW");
    char in[600], out[900]; int k = 0; ar_w2u8(ARG(0), in, sizeof in);
    for (const char *s = in; *s && k < 890;) {
        const char *e = *s == '%' ? strchr(s + 1, '%') : NULL;
        if (e) {
            char var[64]; int l = (int)(e - s - 1); if (l > 63) l = 63; memcpy(var, s + 1, (size_t)l); var[l] = 0;
            const char *v = !strcasecmp(var, "LOCALAPPDATA") ? "C:\\Users\\player\\AppData\\Local"
                          : !strcasecmp(var, "APPDATA") ? "C:\\Users\\player\\AppData\\Roaming"
                          : !strcasecmp(var, "USERPROFILE") ? "C:\\Users\\player"
                          : !strcasecmp(var, "TEMP") || !strcasecmp(var, "TMP") ? "C:\\Users\\player\\AppData\\Local\\Temp" : NULL;
            if (v) { k += snprintf(out + k, sizeof out - (size_t)k, "%s", v); s = e + 1; continue; }
        }
        out[k++] = *s++;
    }
    out[k] = 0;
    if (k >= (int)sizeof out - 1) k = (int)sizeof out - 1;
    if (ARG(2) > (uint32_t)k) ar_u82w(out, ARG(1), (int)ARG(2));
    RET(3, (uint32_t)k + 1);
}

/* --- busquedas: FindFirstFileExW / FindFirstFileW / FindNextFileW / FindClose con comodines * y ? --- */
static int wild(const char *p, const char *s) {
    if (!*p) return !*s;
    if (*p == '*') return wild(p + 1, s) || (*s && wild(p, s + 1));
    if (*s && (*p == '?' || tolower((unsigned char)*p) == tolower((unsigned char)*s))) return wild(p + 1, s + 1);
    return 0;
}
typedef struct { DIR *d; char pat[160]; char dir[800]; } finder;
static int find_next(ar_handle *v, uint32_t out) {  /* WIN32_FIND_DATAW */
    finder *f = v->p;
    struct dirent *e;
    while ((e = readdir(f->d))) {
        if (!wild(f->pat, e->d_name)) continue;
        char full[900]; struct stat st; memset(&st, 0, sizeof st);
        snprintf(full, sizeof full, "%.760s/%.100s", f->dir, e->d_name);
        int is_dir = e->d_type == DT_DIR || (e->d_type == DT_UNKNOWN && stat(full, &st) == 0 && S_ISDIR(st.st_mode));
        if (stat(full, &st) < 0) memset(&st, 0, sizeof st);
        memset(P(out), 0, 592);
        ST32(out, is_dir ? 0x10u : 0x80u);
        ST32(out + 28, (uint32_t)((uint64_t)st.st_size >> 32)); ST32(out + 32, (uint32_t)st.st_size);
        ar_u82w(e->d_name, out + 44, 260);
        return 1;
    }
    return 0;
}
static uint32_t find_first(uint32_t name, uint32_t out) {
    char wn[600], vp[900]; ar_w2u8(name, wn, sizeof wn);
    if (!wn[0]) { ar_last_error = 2; return 0xFFFFFFFFu; }
    ar_path(wn, vp, sizeof vp, 0);
    char *sl = strrchr(vp, '/');
    finder *f = calloc(1, sizeof *f);
    if (!f) return 0xFFFFFFFFu;
    snprintf(f->pat, sizeof f->pat, "%.150s", sl ? sl + 1 : vp);
    if (sl) *sl = 0;
    snprintf(f->dir, sizeof f->dir, "%.790s", vp);
    if (!f->dir[0]) snprintf(f->dir, sizeof f->dir, ".");
    f->d = opendir(f->dir);
    if (!f->d) { free(f); ar_last_error = 3; return 0xFFFFFFFFu; }
    uint32_t h = ar_handle_new(AH_FIND);
    ar_handle *v = ar_handle_get(h, AH_FIND);
    v->p = f;
    if (!find_next(v, out)) { closedir(f->d); free(f); ar_handle_free(h); ar_last_error = 2; return 0xFFFFFFFFu; }
    return h;
}
IMP(KERNEL32, FindFirstFileExW) { UNUSED_REGS; FIRST("FindFirstFileExW"); RET(6, find_first(ARG(0), ARG(2))); }
IMP(KERNEL32, FindFirstFileW) { UNUSED_REGS; FIRST("FindFirstFileW"); RET(2, find_first(ARG(0), ARG(1))); }
IMP(KERNEL32, FindFirstFileA) {  /* A -> W con una cadena en la pila del host */
    UNUSED_REGS; FIRST("FindFirstFileA");
    uint16_t w[512]; int i = 0;
    for (; i < 511 && ARG(0) && ((const char *)P(ARG(0)))[i]; i++) w[i] = (uint8_t)((const char *)P(ARG(0)))[i];
    w[i] = 0;
    uint32_t a[2] = {0, ARG(1)};
    uint32_t sp = ar_push_args(esp, a, 2);
    ST32(sp + 4, ar_stack_wstring(sp, w));
    uint64_t r = imp_KERNEL32_FindFirstFileW(sp, 0, 0);
    g_esp = esp + 8;
    return r;
}
IMP(KERNEL32, FindNextFileW) {
    UNUSED_REGS; FIRST("FindNextFileW");
    ar_handle *v = ar_handle_get(ARG(0), AH_FIND);
    if (!v || !find_next(v, ARG(1))) { ar_last_error = 18; RET(2, 0); }  /* ERROR_NO_MORE_FILES */
    RET(2, 1);
}
IMP(KERNEL32, FindClose) {
    UNUSED_REGS; FIRST("FindClose");
    ar_handle *v = ar_handle_get(ARG(0), AH_FIND);
    if (v) { finder *f = v->p; closedir(f->d); free(f); ar_handle_free(ARG(0)); }
    RET(1, 1);
}

/* CloseHandle: archivos y busquedas aqui; eventos, hilos y temporizadores los cierra su modulo */
__attribute__((weak)) void ar_close_other(ar_handle *v) { (void)v; }
IMP(KERNEL32, CloseHandle) {
    UNUSED_REGS; FIRST("CloseHandle");
    ar_handle *v = ar_handle_get(ARG(0), 0);
    if (!v) RET(1, 1);
    if (v->type == AH_FILE) close(v->fd);
    else ar_close_other(v);
    ar_handle_free(ARG(0));
    RET(1, 1);
}
