/* Capa nativa de Android: configuracion regional y fechas de KERNEL32. La CRT las usa para
   tolower/toupper, strcoll, setlocale y localtime. Version minima: latin-1/cp1252, una sola region
   (es-ES), zona horaria del dispositivo. Mismo convenio que el resto de la capa. */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "ar.h"

static uint16_t lower1(uint16_t c) { return (c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7) ? (uint16_t)(c + 32) : c; }
static uint16_t upper1(uint16_t c) { return (c >= 'a' && c <= 'z') || (c >= 0xE0 && c <= 0xFE && c != 0xF7) ? (uint16_t)(c - 32) : c; }
static int32_t wlen(const uint16_t *s, int32_t n) { if (n >= 0) return n; int32_t k = 0; while (s[k]) k++; return k + 1; }

/* LCMapStringW(lcid, flags, src, cch, dst, cchdst) */
IMP(KERNEL32, LCMapStringW) {
    UNUSED_REGS; FIRST("LCMapStringW");
    uint32_t flags = ARG(1);
    const uint16_t *s = P(ARG(2));
    int32_t n = wlen(s, (int32_t)ARG(3)), cd = (int32_t)ARG(5);
    if (flags & 0x400) {  /* LCMAP_SORTKEY: bytes; clave simple = mayusculas en un byte */
        if (!cd) RET(6, n + 1);
        uint8_t *d = P(ARG(4));
        for (int32_t i = 0; i < n && i < cd; i++) d[i] = (uint8_t)upper1(s[i]);
        if (n < cd) d[n] = 0;
        RET(6, n + 1 <= cd ? n + 1 : 0);
    }
    if (!cd) RET(6, n);
    if (cd < n) RET(6, 0);
    uint16_t *d = P(ARG(4));
    for (int32_t i = 0; i < n; i++)
        d[i] = (flags & 0x100) ? lower1(s[i]) : (flags & 0x200) ? upper1(s[i]) : s[i];
    RET(6, n);
}
/* CompareStringW(lcid, flags, s1, n1, s2, n2): 1 menor, 2 igual, 3 mayor */
IMP(KERNEL32, CompareStringW) {
    UNUSED_REGS; FIRST("CompareStringW");
    uint32_t flags = ARG(1);
    const uint16_t *a = P(ARG(2)), *b = P(ARG(4));
    int32_t na = (int32_t)ARG(3), nb = (int32_t)ARG(5);
    if (na < 0) na = wlen(a, -1) - 1;
    if (nb < 0) nb = wlen(b, -1) - 1;
    for (int32_t i = 0; i < na && i < nb; i++) {
        uint16_t x = a[i], y = b[i];
        if (flags & 1) { x = lower1(x); y = lower1(y); }  /* NORM_IGNORECASE */
        if (x != y) RET(6, x < y ? 1 : 3);
    }
    RET(6, na == nb ? 2 : na < nb ? 1 : 3);
}
static void put_w(uint32_t dst, int32_t cch, const char *v, int32_t *out) {
    int32_t n = (int32_t)strlen(v) + 1;
    *out = n;
    if (cch && cch >= n) for (int32_t i = 0; i < n; i++) ((uint16_t *)P(dst))[i] = (uint8_t)v[i];
    else if (cch) *out = 0;
}
IMP(KERNEL32, GetLocaleInfoW) {
    UNUSED_REGS; FIRST("GetLocaleInfoW");
    uint32_t t = ARG(1) & 0xFFFF, dst = ARG(3); int32_t cch = (int32_t)ARG(4), n;
    char b[64];
    switch (t) {
    case 0x5: snprintf(b, sizeof b, "es-ES"); break;               /* LOCALE_SNAME */
    case 0x2: snprintf(b, sizeof b, "Spanish"); break;             /* LOCALE_SLANGUAGE */
    case 0x59: snprintf(b, sizeof b, "Espanol"); break;            /* LOCALE_SNATIVELANGNAME */
    case 0x14: snprintf(b, sizeof b, ","); break;                  /* LOCALE_SLIST */
    case 0x1C: snprintf(b, sizeof b, ":"); break;                  /* LOCALE_STIME */
    case 0x29: snprintf(b, sizeof b, "dd/MM/yyyy"); break;         /* LOCALE_SSHORTDATE */
    case 0x1F: snprintf(b, sizeof b, "HH:mm:ss"); break;           /* LOCALE_STIMEFORMAT */
    case 0x1004: snprintf(b, sizeof b, "1252"); break;             /* LOCALE_IDEFAULTANSICODEPAGE */
    case 0x20000010: snprintf(b, sizeof b, "0"); break;            /* LOCALE_RETURN_NUMBER */
    default: snprintf(b, sizeof b, "0"); break;
    }
    put_w(dst, cch, b, &n);
    RET(4, n);
}
IMP(KERNEL32, GetLocaleInfoEx) { UNUSED_REGS; FIRST("GetLocaleInfoEx"); RET(5, 0); }
IMP(KERNEL32, IsValidLocale) { UNUSED_REGS; FIRST("IsValidLocale"); RET(2, 1); }
IMP(KERNEL32, GetSystemDefaultLCID) { UNUSED_REGS; FIRST("GetSystemDefaultLCID"); RET(0, 0x0C0A); }
IMP(KERNEL32, GetUserDefaultUILanguage) { UNUSED_REGS; FIRST("GetUserDefaultUILanguage"); RET(0, 0x0C0A); }
IMP(KERNEL32, EnumSystemLocalesW) { UNUSED_REGS; FIRST("EnumSystemLocalesW"); RET(2, 1); }

/* fechas: FILETIME -> SYSTEMTIME local (GetLocalTime ya lo hace en imports_kernel32.c) */
IMP(KERNEL32, FileTimeToLocalFileTime) {
    UNUSED_REGS; FIRST("FileTimeToLocalFileTime");
    uint64_t ft = LD32(ARG(0)) | ((uint64_t)LD32(ARG(1)) << 32);
    uint64_t r = ft - 3600ull * 10000000ull;  /* CET */
    ST32(ARG(2), (uint32_t)r); ST32(ARG(2) + 4, (uint32_t)(r >> 32));
    RET(3, 1);
}
IMP(KERNEL32, GetDateFormatW);
IMP(KERNEL32, GetTimeFormatW);
static uint32_t fmt_date(uint32_t esp, int time_) {
    const uint16_t *w = P(ARG(2));
    char b[32];
    if (time_) { b[0] = (char)('0' + w[4] / 10); b[1] = (char)('0' + w[4] % 10); b[2] = ':'; b[3] = (char)('0' + w[5] / 10); b[4] = (char)('0' + w[5] % 10);
                 b[5] = ':'; b[6] = (char)('0' + w[6] / 10); b[7] = (char)('0' + w[6] % 10); b[8] = 0; }
    else { b[0] = (char)('0' + w[3] / 10); b[1] = (char)('0' + w[3] % 10); b[2] = '/'; b[3] = (char)('0' + w[1] / 10); b[4] = (char)('0' + w[1] % 10); b[5] = '/';
           b[6] = (char)('0' + w[0] / 1000); b[7] = (char)('0' + w[0] / 100 % 10); b[8] = (char)('0' + w[0] / 10 % 10); b[9] = (char)('0' + w[0] % 10); b[10] = 0; }
    int32_t n; put_w(ARG(4), (int32_t)ARG(5), b, &n);
    return (uint32_t)n;
}
IMP(KERNEL32, GetDateFormatW) { UNUSED_REGS; FIRST("GetDateFormatW"); RET(6, fmt_date(esp, 0)); }
IMP(KERNEL32, GetTimeFormatW) { UNUSED_REGS; FIRST("GetTimeFormatW"); RET(6, fmt_date(esp, 1)); }
IMP(KERNEL32, SystemTimeToTzSpecificLocalTime) { UNUSED_REGS; FIRST("SystemTimeToTzSpecificLocalTime"); memcpy(P(ARG(2)), P(ARG(1)), 16); RET(3, 1); }
IMP(KERNEL32, TzSpecificLocalTimeToSystemTime) { UNUSED_REGS; FIRST("TzSpecificLocalTimeToSystemTime"); memcpy(P(ARG(2)), P(ARG(1)), 16); RET(3, 1); }
