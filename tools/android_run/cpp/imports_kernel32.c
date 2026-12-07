/* Capa nativa de Android: KERNEL32 (base, memoria, modulos, tiempo, consola) y las primitivas de
   memoria global/local. Las funciones son las mismas que pide el juego en Windows; el orden y los casos
   raros salen de la capa de la Vita (tools/vita_run/imports_kernel32*.c), probada ejecutando el juego.
   Convenio de todas (dispatch.c): stdcall; los argumentos estan en la pila emulada a partir de esp + 4;
   la funcion deja g_esp = esp + 4 + 4 * nargs y devuelve eax (edx en los 32 bits altos). */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
#include <ctype.h>
#include "ar.h"
#include "ar_internal.h"

#define HEAP_HANDLE 0x00050000u

/* --- tiempo --- */
IMP(KERNEL32, GetSystemTimeAsFileTime) {
    UNUSED_REGS; FIRST("GetSystemTimeAsFileTime");
    /* FILETIME: centenas de ns desde 1601 */
    uint64_t t = (uint64_t)time(NULL) * 10000000ull + 116444736000000000ull
               + (ar_time_us() % 1000000ull) * 10ull;
    ST32(ARG(0), (uint32_t)t); ST32(ARG(0) + 4, (uint32_t)(t >> 32));
    RET(1, 0);
}
IMP(KERNEL32, GetCurrentThreadId) { UNUSED_REGS; FIRST("GetCurrentThreadId"); RET(0, (uint32_t)(uintptr_t)pthread_self()); }
IMP(KERNEL32, GetCurrentProcessId) { UNUSED_REGS; FIRST("GetCurrentProcessId"); RET(0, (uint32_t)getpid()); }
IMP(KERNEL32, QueryPerformanceCounter) {
    UNUSED_REGS; FIRST("QueryPerformanceCounter");
    uint64_t t = ar_time_us();  /* microsegundos */
    ST32(ARG(0), (uint32_t)t); ST32(ARG(0) + 4, (uint32_t)(t >> 32));
    RET(1, 1);
}
IMP(KERNEL32, QueryPerformanceFrequency) {
    UNUSED_REGS; FIRST("QueryPerformanceFrequency");
    ST32(ARG(0), 1000000u); ST32(ARG(0) + 4, 0);
    RET(1, 1);
}
IMP(KERNEL32, IsProcessorFeaturePresent) {
    UNUSED_REGS; FIRST("IsProcessorFeaturePresent");
    uint32_t f = ARG(0);  /* lo mismo que anuncia nuestro cpuid: SSE y SSE2 */
    RET(1, f == 6 || f == 10);
}
IMP(KERNEL32, GetTickCount) { UNUSED_REGS; FIRST("GetTickCount"); RET(0, (uint32_t)(ar_time_us() / 1000u)); }
IMP(KERNEL32, Sleep) {
    UNUSED_REGS; FIRST("Sleep");
    uint32_t ms = ARG(0);
    if (ms) ar_sleep_us((uint64_t)ms * 1000u); else sched_yield();
    RET(1, 0);
}
IMP(KERNEL32, GetLastError) { UNUSED_REGS; FIRST("GetLastError"); RET(0, ar_last_error); }
IMP(KERNEL32, SetLastError) { UNUSED_REGS; FIRST("SetLastError"); ar_last_error = ARG(0); RET(1, 0); }
IMP(KERNEL32, GetVersionExW) {
    UNUSED_REGS; FIRST("GetVersionExW");
    uint32_t v = ARG(0);  /* OSVERSIONINFOW: tamano, mayor, menor, build, plataforma */
    ST32(v + 4, 6); ST32(v + 8, 1); ST32(v + 12, 7601); ST32(v + 16, 2);  /* Windows 7 SP1 */
    RET(1, 1);
}
IMP(KERNEL32, SetErrorMode) { UNUSED_REGS; FIRST("SetErrorMode"); RET(1, 0); }
IMP(KERNEL32, GetOEMCP) { UNUSED_REGS; FIRST("GetOEMCP"); RET(0, 437); }
IMP(KERNEL32, GetUserDefaultLCID) { UNUSED_REGS; FIRST("GetUserDefaultLCID"); RET(0, 0x0C0A); }  /* espanol */
IMP(KERNEL32, GetACP) { UNUSED_REGS; FIRST("GetACP"); RET(0, 1252); }

/* --- modulos: solo existe el propio juego --- */
static void logw(const char *what, uint32_t a) {
    char b[128]; int i = 0;
    if (a) for (const uint16_t *w = P(a); *w && i < 120; w++) b[i++] = *w < 128 ? (char)*w : '?';
    b[i] = 0;
    ar_log("  %s(%s)\n", what, a ? b : "NULL");
}
IMP(KERNEL32, GetModuleHandleW) {
    UNUSED_REGS; FIRST("GetModuleHandleW");
    if (!ARG(0)) RET(1, ar_img_base);
    logw("GetModuleHandleW", ARG(0));
    RET(1, 0);
}
IMP(KERNEL32, GetModuleHandleExW) {
    UNUSED_REGS; FIRST("GetModuleHandleExW");
    uint32_t flags = ARG(0), name = ARG(1), out = ARG(2);
    uint32_t h = (flags & 4u) || !name ? ar_img_base : 0;  /* FROM_ADDRESS (4) o NULL: el propio juego */
    if (!h) logw("GetModuleHandleExW", name);
    if (out) ST32(out, h);
    RET(3, h != 0);
}
/* El juego cree estar en C:\Rivals (CreateFileW traduce las rutas con ar_path) */
static const char exe_path[] = "C:\\Rivals\\RivalsofAether.exe";
IMP(KERNEL32, GetModuleFileNameW) {
    UNUSED_REGS; FIRST("GetModuleFileNameW");
    uint32_t buf = ARG(1), n = ARG(2), len = sizeof exe_path - 1, k = len < n ? len : n - 1;
    for (uint32_t i = 0; i < k; i++) ((uint16_t *)P(buf))[i] = (uint8_t)exe_path[i];
    if (n) ((uint16_t *)P(buf))[k] = 0;
    RET(3, k);
}
IMP(KERNEL32, GetCurrentDirectoryW) {
    UNUSED_REGS; FIRST("GetCurrentDirectoryW");
    static const char d[] = "C:\\Rivals";
    uint32_t n = ARG(0), buf = ARG(1);
    if (n < sizeof d) RET(2, sizeof d);
    for (uint32_t i = 0; i < sizeof d; i++) ((uint16_t *)P(buf))[i] = (uint8_t)d[i];
    RET(2, sizeof d - 1);
}
IMP(KERNEL32, GetCurrentDirectoryA) {
    UNUSED_REGS; FIRST("GetCurrentDirectoryA");
    static const char d[] = "C:\\Rivals";
    uint32_t n = ARG(0), buf = ARG(1);
    if (n < sizeof d) RET(2, sizeof d);
    memcpy(P(buf), d, sizeof d);
    RET(2, sizeof d - 1);
}
IMP(KERNEL32, SetCurrentDirectoryA) { UNUSED_REGS; FIRST("SetCurrentDirectoryA"); RET(1, 1); }
IMP(KERNEL32, LoadLibraryExW) {
    UNUSED_REGS; FIRST("LoadLibraryExW");
    /* la CRT busca api-ms-win-core-*.dll (FlsAlloc...); sin ella usa TLS: se dice que no existe */
    ar_last_error = 126;  /* ERROR_MOD_NOT_FOUND */
    RET(3, 0);
}

/* --- proceso, consola, texto --- */
IMP(KERNEL32, GetCurrentProcess) { UNUSED_REGS; FIRST("GetCurrentProcess"); RET(0, 0xFFFFFFFFu); }
IMP(KERNEL32, IsDebuggerPresent) { UNUSED_REGS; FIRST("IsDebuggerPresent"); RET(0, 0); }
IMP(KERNEL32, GetEnvironmentVariableW) { UNUSED_REGS; FIRST("GetEnvironmentVariableW"); logw("GetEnvironmentVariableW", ARG(0)); RET(3, 0); }
IMP(KERNEL32, SetEnvironmentVariableW) { UNUSED_REGS; FIRST("SetEnvironmentVariableW"); RET(2, 1); }
IMP(KERNEL32, ExitProcess) {
    UNUSED_REGS;
    ar_log("ExitProcess(%u)\n", (unsigned)ARG(0));
    ar_running = 0;
    RET(1, 0);
}
IMP(KERNEL32, TerminateProcess) { UNUSED_REGS; ar_log("TerminateProcess(%u)\n", (unsigned)ARG(1)); ar_running = 0; RET(2, 0); }
IMP(KERNEL32, OutputDebugStringA) { UNUSED_REGS; ar_log("  OutputDebugString: %s\n", (const char *)P(ARG(0))); RET(1, 0); }
IMP(KERNEL32, lstrlenA) { UNUSED_REGS; FIRST("lstrlenA"); RET(1, ARG(0) ? strlen((const char *)P(ARG(0))) : 0); }
IMP(KERNEL32, lstrlenW) { UNUSED_REGS; FIRST("lstrlenW"); uint32_t n = 0; if (ARG(0)) { const uint16_t *s = P(ARG(0)); while (*s++) n++; } RET(1, n); }
IMP(KERNEL32, SetStdHandle) { UNUSED_REGS; FIRST("SetStdHandle"); RET(2, 1); }
IMP(KERNEL32, GetConsoleMode) { UNUSED_REGS; FIRST("GetConsoleMode"); RET(2, 0); }
IMP(KERNEL32, GetConsoleOutputCP) { UNUSED_REGS; FIRST("GetConsoleOutputCP"); RET(0, 1252); }
IMP(KERNEL32, FlushFileBuffers) { UNUSED_REGS; FIRST("FlushFileBuffers"); RET(1, 1); }
IMP(KERNEL32, GetConsoleWindow) { UNUSED_REGS; FIRST("GetConsoleWindow"); RET(0, 0); }
IMP(KERNEL32, PeekNamedPipe) { UNUSED_REGS; FIRST("PeekNamedPipe"); RET(6, 0); }
IMP(KERNEL32, ReadConsoleW) { UNUSED_REGS; FIRST("ReadConsoleW"); RET(5, 0); }
IMP(KERNEL32, WriteConsoleW) {
    UNUSED_REGS; FIRST("WriteConsoleW");
    char t[256]; uint32_t n = ARG(2) < 255 ? ARG(2) : 255;
    for (uint32_t i = 0; i < n; i++) { uint16_t c = ((const uint16_t *)P(ARG(1)))[i]; t[i] = c < 128 && (c >= 32 || c == '\n') ? (char)c : '.'; }
    t[n] = 0;
    ar_log("  consola: %s\n", t);
    if (ARG(3)) ST32(ARG(3), ARG(2));
    RET(5, 1);
}
IMP(KERNEL32, WriteFile) {
    UNUSED_REGS; FIRST("WriteFile");
    uint32_t h = ARG(0), buf = ARG(1), n = ARG(2), done = ARG(3);
    if (h >= 0x100 && h <= 0x108) {  /* consola (GetStdHandle) */
        char t[256]; uint32_t k = n < 255 ? n : 255;
        for (uint32_t i = 0; i < k; i++) { char c = ((const char *)P(buf))[i]; t[i] = (c >= 32 || c == '\n') ? c : '.'; }
        t[k] = 0;
        static int quiet;  /* sin los audiogroup, el juego se queja varias veces por fotograma */
        if (!strstr(t, "is not loaded") || quiet++ < 4) ar_log("  consola: %s%s", t, (k && t[k - 1] == '\n') ? "" : "\n");
        if (done) ST32(done, n);
        RET(5, 1);
    }
    extern uint32_t ar_file_write(uint32_t h, uint32_t buf, uint32_t n, uint32_t done);  /* imports_files.c */
    RET(5, ar_file_write(h, buf, n, done));
}

/* --- memoria --- */
IMP(KERNEL32, GetProcessHeap) { UNUSED_REGS; FIRST("GetProcessHeap"); RET(0, HEAP_HANDLE); }
IMP(KERNEL32, HeapCreate) { UNUSED_REGS; FIRST("HeapCreate"); RET(3, HEAP_HANDLE); }
IMP(KERNEL32, HeapDestroy) { UNUSED_REGS; FIRST("HeapDestroy"); RET(1, 1); }
IMP(KERNEL32, HeapAlloc) { UNUSED_REGS; FIRST("HeapAlloc"); RET(3, ar_heap_alloc(ARG(2) ? ARG(2) : 1, (ARG(1) & 8u) != 0)); }  /* HEAP_ZERO_MEMORY */
IMP(KERNEL32, HeapReAlloc) {
    UNUSED_REGS; FIRST("HeapReAlloc");
    uint32_t old = ARG(2), n = ARG(3), a = ar_heap_alloc(n ? n : 1, 0);
    if (a && old) { uint32_t was = ar_heap_size(old); memcpy(P(a), P(old), was < n ? was : n); ar_heap_free(old); }
    RET(4, a);
}
IMP(KERNEL32, HeapFree) { UNUSED_REGS; FIRST("HeapFree"); ar_heap_free(ARG(2)); RET(3, 1); }
IMP(KERNEL32, HeapSize) { UNUSED_REGS; FIRST("HeapSize"); RET(3, ARG(2) ? ar_heap_size(ARG(2)) : 0xFFFFFFFFu); }
IMP(KERNEL32, GetProcessMemoryInfo) { UNUSED_REGS; FIRST("GetProcessMemoryInfo"); if (ARG(1) && ARG(2)) memset(P(ARG(1)), 0, ARG(2) < 64 ? ARG(2) : 64); RET(3, 1); }
/* GlobalAlloc/LocalFree: memoria movible de Windows = el mismo heap del juego */
IMP(KERNEL32, GlobalAlloc) {
    UNUSED_REGS; FIRST("GlobalAlloc");
    RET(2, ar_heap_alloc(ARG(1) ? ARG(1) : 1, (ARG(0) & 0x40u) != 0));  /* GMEM_ZEROINIT */
}
IMP(KERNEL32, GlobalLock) { UNUSED_REGS; FIRST("GlobalLock"); RET(1, ARG(0)); }
IMP(KERNEL32, GlobalUnlock) { UNUSED_REGS; FIRST("GlobalUnlock"); RET(1, 1); }
IMP(KERNEL32, GlobalFree) { UNUSED_REGS; FIRST("GlobalFree"); ar_heap_free(ARG(0)); RET(1, 0); }
IMP(KERNEL32, GlobalSize) { UNUSED_REGS; FIRST("GlobalSize"); RET(1, ARG(0) ? ar_heap_size(ARG(0)) : 0); }
IMP(KERNEL32, LocalAlloc) {
    UNUSED_REGS; FIRST("LocalAlloc");
    RET(2, ar_heap_alloc(ARG(1) ? ARG(1) : 1, (ARG(0) & 0x40u) != 0));
}
IMP(KERNEL32, LocalFree) { UNUSED_REGS; FIRST("LocalFree"); ar_heap_free(ARG(0)); RET(1, 0); }
IMP(KERNEL32, LocalSize) { UNUSED_REGS; FIRST("LocalSize"); RET(1, ARG(0) ? ar_heap_size(ARG(0)) : 0); }
IMP(KERNEL32, VirtualAlloc) {
    UNUSED_REGS; FIRST("VirtualAlloc");
    uint32_t p = ARG(0), n = ARG(1), fl = ARG(3);
    if (n >= (8u << 20) || !p) { RET(4, ar_heap_alloc(n ? n : 4096, (fl & 0x2000u) != 0)); }  /* MEM_COMMIT + MEM_ZEROINIT */
    if (fl & 0x2000u) memset(P(p), 0, n);
    RET(4, p);
}
IMP(KERNEL32, VirtualFree) { UNUSED_REGS; FIRST("VirtualFree"); if (ARG(2) & 0x8000u) ar_heap_free(ARG(0)); RET(3, 1); }  /* MEM_RELEASE */
IMP(KERNEL32, VirtualQuery) { UNUSED_REGS; FIRST("VirtualQuery"); if (ARG(1)) memset(P(ARG(1)), 0, 28); RET(3, 0); }
IMP(KERNEL32, HeapValidate) { UNUSED_REGS; RET(3, 1); }
IMP(KERNEL32, HeapWalk) { UNUSED_REGS; RET(2, 0); }
IMP(KERNEL32, HeapSetInformation) { UNUSED_REGS; FIRST("HeapSetInformation"); RET(4, 1); }

/* --- errores, mensajes, procesos y excepciones --- */
IMP(KERNEL32, FormatMessageW) { UNUSED_REGS; FIRST("FormatMessageW"); RET(7, 0); }
IMP(KERNEL32, CreateProcessW) { UNUSED_REGS; FIRST("CreateProcessW"); RET(10, 0); }
/* excepciones: en el C traducido no hay desenrollado de SEH; se anota y se para (como en la Vita) */
IMP(KERNEL32, RaiseException) {
    UNUSED_REGS;
    ar_log("RaiseException(codigo %08x, flags %x, %u argumentos): excepciones C++/SEH sin soporte\n",
           (unsigned)ARG(0), (unsigned)ARG(1), (unsigned)ARG(2));
    TRAP(0xFFF00000u);
    RET(4, 0);
}
IMP(KERNEL32, UnhandledExceptionFilter) { UNUSED_REGS; RET(1, 0); }
IMP(KERNEL32, RtlUnwind) { UNUSED_REGS; ar_log("RtlUnwind: desenrollado de SEH sin soporte\n"); TRAP(0xFFF00000u); RET(4, 0); }
IMP(KERNEL32, SetUnhandledExceptionFilter) { UNUSED_REGS; FIRST("SetUnhandledExceptionFilter"); RET(1, 0); }
IMP(KERNEL32, SetThreadStackGuarantee) { UNUSED_REGS; FIRST("SetThreadStackGuarantee"); RET(1, 1); }
IMP(KERNEL32, CaptureStackBackTrace) { UNUSED_REGS; FIRST("CaptureStackBackTrace"); RET(4, 0); }
IMP(KERNEL32, GetSystemInfo) { UNUSED_REGS; FIRST("GetSystemInfo"); if (ARG(0)) memset(P(ARG(0)), 0, 64); RET(1, 0); }
IMP(KERNEL32, GlobalMemoryStatusEx) {
    UNUSED_REGS; FIRST("GlobalMemoryStatusEx");
    uint32_t m = ARG(0);
    if (m) { memset(P(m), 0, 64); ST32(m, 64); ST32(m + 4, 40); ST32(m + 8, 40); ST32(m + 12, 1000);
        ST32(m + 16, 2048u << 20); ST32(m + 20, 0); ST32(m + 24, 1024u << 20); ST32(m + 28, 0); }
    RET(1, 1);
}

/* --- TLS / FLS (un solo hilo de logica: una tabla global basta) --- */
static uint8_t tls_used[64]; static uint32_t tls_val[64];
IMP(KERNEL32, TlsAlloc) {
    UNUSED_REGS; FIRST("TlsAlloc");
    for (uint32_t i = 0; i < 64; i++) if (!tls_used[i]) { tls_used[i] = 1; tls_val[i] = 0; RET(0, i); }
    RET(0, 0xFFFFFFFFu);
}
IMP(KERNEL32, TlsFree) { UNUSED_REGS; FIRST("TlsFree"); if (ARG(0) < 64) tls_used[ARG(0)] = 0; RET(1, 1); }
IMP(KERNEL32, TlsGetValue) { UNUSED_REGS; FIRST("TlsGetValue"); RET(1, ARG(0) < 64 ? tls_val[ARG(0)] : 0); }
IMP(KERNEL32, TlsSetValue) { UNUSED_REGS; FIRST("TlsSetValue"); if (ARG(0) < 64) tls_val[ARG(0)] = ARG(1); RET(2, ARG(0) < 64); }
IMP(KERNEL32, FlsAlloc) { UNUSED_REGS; FIRST("FlsAlloc"); RET(1, imp_KERNEL32_TlsAlloc(esp, 0, 0)); }
IMP(KERNEL32, FlsFree) { UNUSED_REGS; FIRST("FlsFree"); RET(1, imp_KERNEL32_TlsFree(esp, 0, 0)); }
IMP(KERNEL32, FlsGetValue) { UNUSED_REGS; FIRST("FlsGetValue"); RET(1, imp_KERNEL32_TlsGetValue(esp, 0, 0)); }
IMP(KERNEL32, FlsSetValue) { UNUSED_REGS; FIRST("FlsSetValue"); RET(2, imp_KERNEL32_TlsSetValue(esp, 0, 0)); }
IMP(KERNEL32, EncodePointer) { UNUSED_REGS; FIRST("EncodePointer"); RET(1, ARG(0)); }
IMP(KERNEL32, DecodePointer) { UNUSED_REGS; FIRST("DecodePointer"); RET(1, ARG(0)); }

/* --- ficheros y carpetas (imports_files.c) --- */
IMP(KERNEL32, CreateFileW);  /* imports_files.c */
IMP(KERNEL32, CreateFileA) {  /* se convierte a UTF-16 en un bufer propio y se llama a CreateFileW */
    UNUSED_REGS; FIRST("CreateFileA");
    uint32_t a[7] = {0, ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6)};
    uint16_t wn[512];
    for (int i = 0; i < 511 && ARG(0) && ((const char *)P(ARG(0)))[i]; i++) wn[i] = (uint8_t)((const char *)P(ARG(0)))[i];
    wn[511] = 0;
    /* la cadena va en la pila del host: ARG lee de P(esp) y aqui no hay pila invitada libre */
    uint32_t sp = ar_push_args(esp, a, 7);
    uint32_t wa = ar_stack_wstring(sp, wn);
    ST32(sp + 4, wa);
    uint64_t r = imp_KERNEL32_CreateFileW(sp, 0, 0);
    g_esp = esp + 32;
    return r;
}
IMP(KERNEL32, CompareStringA) {
    UNUSED_REGS;
    const char *a = P(ARG(2)), *b = P(ARG(4));
    int32_t na = (int32_t)ARG(3), nb = (int32_t)ARG(5);
    if (na < 0) na = (int32_t)strlen(a);
    if (nb < 0) nb = (int32_t)strlen(b);
    for (int32_t i = 0; i < na && i < nb; i++) {
        char x = a[i], y = b[i];
        if (ARG(1) & 1) { x = (char)tolower((unsigned char)x); y = (char)tolower((unsigned char)y); }
        if (x != y) RET(6, (uint8_t)x < (uint8_t)y ? 1 : 3);
    }
    RET(6, na == nb ? 2 : na < nb ? 1 : 3);
}
IMP(KERNEL32, IsValidCodePage) { UNUSED_REGS; FIRST("IsValidCodePage"); RET(1, 1); }
IMP(KERNEL32, GetCPInfo) { UNUSED_REGS; FIRST("GetCPInfo"); RET(2, 0); }
IMP(KERNEL32, GetTimeZoneInformation) { UNUSED_REGS; FIRST("GetTimeZoneInformation"); if (ARG(0)) memset(P(ARG(0)), 0, 172); RET(1, 0); }
IMP(KERNEL32, GetLocalTime) {
    UNUSED_REGS; FIRST("GetLocalTime");
    uint32_t s = ARG(0); if (!s) RET(1, 0);
    time_t t = time(NULL); struct tm tm; localtime_r(&t, &tm);
    memset(P(s), 0, 16);
    ST32(s, tm.tm_year + 1900); ST32(s + 4, tm.tm_mon + 1); ST32(s + 8, tm.tm_wday); ST32(s + 12, tm.tm_mday);
    ST32(s + 16, tm.tm_hour); ST32(s + 20, tm.tm_min); ST32(s + 24, tm.tm_sec); ST32(s + 28, 0);
    RET(1, 0);
}
IMP(KERNEL32, GetSystemTime) {
    UNUSED_REGS; FIRST("GetSystemTime");
    uint32_t s = ARG(0); if (!s) RET(1, 0);
    time_t t = time(NULL); struct tm tm; gmtime_r(&t, &tm);
    memset(P(s), 0, 16);
    ST32(s, tm.tm_year + 1900); ST32(s + 4, tm.tm_mon + 1); ST32(s + 8, tm.tm_wday); ST32(s + 12, tm.tm_mday);
    ST32(s + 16, tm.tm_hour); ST32(s + 20, tm.tm_min); ST32(s + 24, tm.tm_sec); ST32(s + 28, 0);
    RET(1, 0);
}
IMP(KERNEL32, SystemTimeToFileTime) {
    UNUSED_REGS; FIRST("SystemTimeToFileTime");
    uint32_t s = ARG(0), o = ARG(1);
    if (!s || !o) RET(2, 0);
    struct tm tm; memset(&tm, 0, sizeof tm);
    tm.tm_year = (int)LD32(s) - 1900; tm.tm_mon = (int)LD32(s + 4) - 1; tm.tm_mday = (int)LD32(s + 12);
    tm.tm_hour = (int)LD32(s + 16); tm.tm_min = (int)LD32(s + 20); tm.tm_sec = (int)LD32(s + 24);
    uint64_t ft = (uint64_t)(timegm(&tm)) * 10000000ull + 116444736000000000ull;
    ST32(o, (uint32_t)ft); ST32(o + 4, (uint32_t)(ft >> 32));
    RET(2, 1);
}
IMP(KERNEL32, FileTimeToSystemTime) {
    UNUSED_REGS; FIRST("FileTimeToSystemTime");
    uint32_t f = ARG(0), s = ARG(1);
    if (!f || !s) RET(2, 0);
    uint64_t ft = LD32(f) | ((uint64_t)LD32(f + 4) << 32);
    time_t t = (time_t)((ft - 116444736000000000ull) / 10000000ull);
    struct tm tm; gmtime_r(&t, &tm);
    memset(P(s), 0, 16);
    ST32(s, tm.tm_year + 1900); ST32(s + 4, tm.tm_mon + 1); ST32(s + 8, tm.tm_wday); ST32(s + 12, tm.tm_mday);
    ST32(s + 16, tm.tm_hour); ST32(s + 20, tm.tm_min); ST32(s + 24, tm.tm_sec); ST32(s + 28, 0);
    RET(2, 1);
}

/* --- Arranque del proceso: startup, consola, linea de ordenes y entorno ---
   Las cadenas van en la arena (ar_heap_alloc), no en .rodata: en arm64 el juego las lee con punteros de
   32 bits y W32() de una direccion del host daria un numero fuera de la arena. */
IMP(KERNEL32, GetStartupInfoW) {
    UNUSED_REGS; FIRST("GetStartupInfoW");
    memset(P(ARG(0)), 0, 68);   /* STARTUPINFO de 32 bits: cb = 68 */
    ST32(ARG(0), 68);
    RET(1, 0);
}
IMP(KERNEL32, GetStdHandle) {
    UNUSED_REGS; FIRST("GetStdHandle");
    int32_t n = (int32_t)ARG(0);   /* -10 entrada, -11 salida, -12 errores */
    RET(1, n >= -12 && n <= -10 ? (uint32_t)(0x100 + (-10 - n) * 4) : 0xFFFFFFFFu);
}
IMP(KERNEL32, FreeLibrary) { UNUSED_REGS; FIRST("FreeLibrary"); RET(1, 1); }

/* linea de ordenes y entorno, construidos una vez en la arena */
static uint32_t cmd_w32, env_w32;
static void boot_strings(void) {
    if (cmd_w32) return;
    static const char cmd[] = "\"RivalsofAether.exe\"";
    uint32_t n = (uint32_t)sizeof cmd;
    cmd_w32 = ar_heap_alloc(n * 2u, 1);          /* UTF-16LE */
    for (uint32_t i = 0; i < n; i++) ST16(cmd_w32 + 2u * i, (uint8_t)cmd[i]);
    env_w32 = ar_heap_alloc(4, 1);               /* bloque de entorno vacio: dos ceros */
}
IMP(KERNEL32, GetCommandLineA) {
    UNUSED_REGS; FIRST("GetCommandLineA");
    boot_strings();
    /* la version ANSI: misma cadena, pero a 1 byte por caracter; en cp1252 ASCII es igual */
    static uint32_t a;
    if (!a) {
        static const char cmd[] = "\"RivalsofAether.exe\"";
        a = ar_heap_alloc((uint32_t)sizeof cmd, 1);
        for (uint32_t i = 0; i < sizeof cmd; i++) ST8(a + i, (uint8_t)cmd[i]);
    }
    RET(0, a);
}
IMP(KERNEL32, GetCommandLineW) { UNUSED_REGS; FIRST("GetCommandLineW"); boot_strings(); RET(0, cmd_w32); }
IMP(KERNEL32, GetEnvironmentStringsW) { UNUSED_REGS; FIRST("GetEnvironmentStringsW"); boot_strings(); RET(0, env_w32); }
IMP(KERNEL32, FreeEnvironmentStringsW) { UNUSED_REGS; FIRST("FreeEnvironmentStringsW"); RET(1, 1); }

/* paginas de codigos: 1252 tratado como latin-1, 65001 UTF-8 */
static int32_t mb_wc(uint32_t cp, uint32_t src, int32_t cb, uint32_t dst, int32_t cch) {
    const uint8_t *s = (const uint8_t *)P(src);
    if (cb < 0) cb = (int32_t)strlen((const char *)s) + 1;
    int32_t n = 0;
    for (int32_t i = 0; i < cb; n++) {
        uint32_t c = s[i++];
        if (cp == 65001 && c >= 0xC0) {           /* UTF-8 a UTF-16 */
            int k = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
            c &= 0x3Fu >> k;
            while (k-- > 0 && i < cb) c = (c << 6) | (s[i++] & 0x3Fu);
            if (c > 0xFFFFu) c = '?';
        }
        if (cch) {
            if (n >= cch) { ar_last_error = 122; return 0; }   /* ERROR_INSUFFICIENT_BUFFER */
            ST16(dst + 2u * (uint32_t)n, c);
        }
    }
    return n;
}
IMP(KERNEL32, MultiByteToWideChar) {
    UNUSED_REGS; FIRST("MultiByteToWideChar");
    RET(6, (uint32_t)mb_wc(ARG(0), ARG(2), (int32_t)ARG(3), ARG(4), (int32_t)ARG(5)));
}
IMP(KERNEL32, WideCharToMultiByte) {
    UNUSED_REGS; FIRST("WideCharToMultiByte");
    uint32_t cp = ARG(0), src = ARG(2), dst = ARG(4);
    int32_t cch = (int32_t)ARG(3), cb = (int32_t)ARG(5);
    const uint16_t *s = (const uint16_t *)P(src);
    if (cch < 0) { cch = 0; while (s[cch]) cch++; cch++; }
    int32_t n = 0;
    for (int32_t i = 0; i < cch; i++) {
        uint32_t c = s[i]; uint8_t tmp[3]; int k = 0;
        if (cp == 65001 && c >= 0x80) {
            if (c < 0x800) { tmp[k++] = (uint8_t)(0xC0 | (c >> 6)); tmp[k++] = (uint8_t)(0x80 | (c & 0x3F)); }
            else { tmp[k++] = (uint8_t)(0xE0 | (c >> 12)); tmp[k++] = (uint8_t)(0x80 | ((c >> 6) & 0x3F)); tmp[k++] = (uint8_t)(0x80 | (c & 0x3F)); }
        } else tmp[k++] = c < 0x100 ? (uint8_t)c : '?';
        for (int j = 0; j < k; j++, n++) {
            if (cb) { if (n >= cb) { ar_last_error = 122; RET(8, 0); } ST8(dst + (uint32_t)n, tmp[j]); }
        }
    }
    if (ARG(7)) ST32(ARG(7), 0);
    RET(8, (uint32_t)n);
}
/* GetStringTypeW(tipo, src, cch, salida): CT_CTYPE1 para ASCII/latin-1 */
IMP(KERNEL32, GetStringTypeW) {
    UNUSED_REGS; FIRST("GetStringTypeW");
    const uint16_t *s = (const uint16_t *)P(ARG(1));
    int32_t cch = (int32_t)ARG(2);
    if (cch < 0) { cch = 0; while (s[cch]) cch++; cch++; }
    for (int32_t i = 0; i < cch; i++) {
        uint32_t c = s[i]; uint16_t t = 0;
        if (c >= 'A' && c <= 'Z') t |= 0x101 | (c <= 'F' ? 0x80 : 0);
        else if (c >= 'a' && c <= 'z') t |= 0x102 | (c <= 'f' ? 0x80 : 0);
        else if (c >= '0' && c <= '9') t |= 0x84;
        else if (c == ' ') t |= 0x48;
        else if (c >= 9 && c <= 13) t |= 0x28;
        else if (c < 32 || c == 127) t |= 0x20;
        else if (c < 127) t |= 0x10;
        else if (c >= 0xC0 && c != 0xD7 && c != 0xF7) t |= 0x100 | (c < 0xDF ? 1 : 2);
        else if (c >= 0xA0) t |= 0x10;
        ST16(ARG(3) + 2u * (uint32_t)i, t);
    }
    RET(4, 1);
}

/* listas enlazadas simples (SList): solo hay que dejarlas a cero */
IMP(KERNEL32, InitializeSListHead) {
    UNUSED_REGS; FIRST("InitializeSListHead");
    ST32(ARG(0), 0); ST32(ARG(0) + 4, 0);
    RET(1, 0);
}
