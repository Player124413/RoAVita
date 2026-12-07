/* Capa nativa de Android: hilos, eventos y temporizadores de KERNEL32.
   El codigo traducido guarda el estado de la CPU emulada (g_esp, pila x87, g_r...) en variables globales,
   asi que el juego corre en UN hilo de logica (el mismo diseno que la capa de la Vita). CreateThread crea
   el identificador y anota la funcion que iba a ejecutar, pero no la arranca; si algun dia hace falta un
   hilo de verdad (carga, audio) se compila con X86_TLS=__thread y se arranca con pthread.
   Eventos y temporizadores funcionan de verdad en un solo hilo: esperar a un temporizador duerme hasta su
   vencimiento (asi el bucle principal del juego va a su ritmo de 60 Hz). */
#include <stdlib.h>
#include <pthread.h>
#include "ar.h"
#include "ar_internal.h"

/* eventos: a = senalado, b = reinicio manual */
IMP(KERNEL32, CreateEventExW) {
    UNUSED_REGS; FIRST("CreateEventExW");
    uint32_t h = ar_handle_new(AH_EVENT);
    ar_handle *v = ar_handle_get(h, AH_EVENT);
    if (!v) RET(4, 0);
    uint32_t fl = ARG(2);  /* CREATE_EVENT_MANUAL_RESET 1, INITIAL_SET 2 */
    v->b = fl & 1u; v->a = (fl & 2u) ? 1u : 0u;
    RET(4, h);
}
IMP(KERNEL32, CreateEventW) {
    UNUSED_REGS; FIRST("CreateEventW");
    uint32_t h = ar_handle_new(AH_EVENT);
    ar_handle *v = ar_handle_get(h, AH_EVENT);
    if (!v) RET(4, 0);
    v->b = ARG(1) != 0; v->a = ARG(2) != 0;
    RET(4, h);
}
IMP(KERNEL32, SetEvent) {
    UNUSED_REGS; FIRST("SetEvent");
    ar_handle *v = ar_handle_get(ARG(0), AH_EVENT);
    if (v) v->a = 1;
    RET(1, 1);
}
IMP(KERNEL32, ResetEvent) {
    UNUSED_REGS; FIRST("ResetEvent");
    ar_handle *v = ar_handle_get(ARG(0), AH_EVENT);
    if (v) v->a = 0;
    RET(1, 1);
}
/* temporizadores: a:b = vencimiento en microsegundos */
IMP(KERNEL32, CreateWaitableTimerW) { UNUSED_REGS; FIRST("CreateWaitableTimerW"); RET(3, ar_handle_new(AH_TIMER)); }
/* SetWaitableTimer(h, *vencimiento (100 ns; negativo = relativo), periodo, rutina, arg, reanudar) */
IMP(KERNEL32, SetWaitableTimer) {
    UNUSED_REGS; FIRST("SetWaitableTimer");
    ar_handle *v = ar_handle_get(ARG(0), AH_TIMER);
    if (!v) RET(6, 0);
    int64_t due = (int64_t)((uint64_t)LD32(ARG(1)) | ((uint64_t)LD32(ARG(1) + 4) << 32));
    uint64_t now = ar_time_us(), at;
    if (due < 0) at = now + (uint64_t)(-due) / 10u;
    else at = now;  /* absoluto (FILETIME): sin reloj de pared fiable, vence ya */
    v->a = (uint32_t)at; v->b = (uint32_t)(at >> 32);
    RET(6, 1);
}
static uint32_t wait_one(uint32_t h, uint32_t ms) {
    ar_handle *v = ar_handle_get(h, 0);
    if (!v) return 0xFFFFFFFFu;  /* WAIT_FAILED */
    if (v->type == AH_TIMER) {
        uint64_t at = (uint64_t)v->a | ((uint64_t)v->b << 32), now = ar_time_us();
        if (at > now) {
            uint64_t d = at - now;
            if (ms != 0xFFFFFFFFu && d > (uint64_t)ms * 1000u) { ar_sleep_us((uint64_t)ms * 1000u); return 0x102; }
            ar_sleep_us(d);
        }
        return 0;
    }
    if (v->type == AH_EVENT) {
        if (v->a) { if (!v->b) v->a = 0; return 0; }
        if (ms == 0xFFFFFFFFu) {
            static int warned; if (!warned++) ar_log("  espera infinita a un evento sin senalar (un solo hilo): se devuelve tiempo agotado\n");
        } else if (ms) ar_sleep_us((uint64_t)ms * 1000u);
        return 0x102;  /* WAIT_TIMEOUT */
    }
    if (v->type == AH_THREAD) {
        if (ms == 0xFFFFFFFFu) { static int w2; if (!w2++) ar_log("  espera infinita a un hilo que no corre: tiempo agotado\n"); }
        else if (ms) ar_sleep_us((uint64_t)ms * 1000u);
        return 0x102;
    }
    return 0;
}
IMP(KERNEL32, WaitForSingleObject) { UNUSED_REGS; FIRST("WaitForSingleObject"); RET(2, wait_one(ARG(0), ARG(1))); }
IMP(KERNEL32, WaitForSingleObjectEx) { UNUSED_REGS; FIRST("WaitForSingleObjectEx"); RET(3, wait_one(ARG(0), ARG(1))); }
IMP(KERNEL32, WaitForMultipleObjects) {
    UNUSED_REGS; FIRST("WaitForMultipleObjects");
    uint32_t n = ARG(0), arr = ARG(1), all = ARG(2), ms = ARG(3);
    if (n == 0 || n > 64) RET(4, 0xFFFFFFFFu);
    if (all) {
        for (uint32_t i = 0; i < n; i++) { uint32_t r = wait_one(LD32(arr + 4 * i), 0); if (r) { if (ms) ar_sleep_us((uint64_t)ms * 1000u); RET(4, 0x102); } }
        RET(4, 0);
    }
    for (uint32_t i = 0; i < n; i++) if (!wait_one(LD32(arr + 4 * i), 0)) RET(4, i);
    if (ms) ar_sleep_us((uint64_t)ms * 1000u);
    RET(4, 0x102);
}
IMP(KERNEL32, WaitForMultipleObjectsEx) { UNUSED_REGS; RET(5, imp_KERNEL32_WaitForMultipleObjects(esp, 0, 0)); }

/* CreateThread(seguridad, pila, inicio, parametro, flags, *tid): se anota y no se arranca */
IMP(KERNEL32, CreateThread) {
    UNUSED_REGS; FIRST("CreateThread");
    uint32_t h = ar_handle_new(AH_THREAD);
    ar_handle *v = ar_handle_get(h, AH_THREAD);
    if (!v) RET(6, 0);
    v->a = ARG(2); v->b = ARG(3);
    ar_log("  CreateThread: inicio %08x (sin reubicar %08x), parametro %08x -> NO se arranca (un solo hilo)\n",
           (unsigned)ARG(2), (unsigned)(ARG(2) - g_delta), (unsigned)ARG(3));
    if (ARG(5)) ST32(ARG(5), 0x2000u + (h & 0xFFFu));
    RET(6, h);
}
IMP(KERNEL32, SetThreadPriority) { UNUSED_REGS; FIRST("SetThreadPriority"); RET(2, 1); }
IMP(KERNEL32, GetThreadPriority) { UNUSED_REGS; FIRST("GetThreadPriority"); RET(1, 0); }
IMP(KERNEL32, GetExitCodeThread) {
    UNUSED_REGS; FIRST("GetExitCodeThread");
    if (ARG(1)) ST32(ARG(1), 259);  /* STILL_ACTIVE */
    RET(2, 1);
}
IMP(KERNEL32, GetExitCodeProcess) { UNUSED_REGS; FIRST("GetExitCodeProcess"); if (ARG(1)) ST32(ARG(1), 259); RET(2, 1); }
IMP(KERNEL32, GetThreadTimes) { UNUSED_REGS; FIRST("GetThreadTimes"); if (ARG(1)) memset(P(ARG(1)), 0, 32); RET(5, 1); }
/* cierres de eventos, hilos y temporizadores (los llama CloseHandle de imports_files.c) */
__attribute__((weak)) void ar_close_other(ar_handle *v);
void ar_close_other(ar_handle *v) { (void)v; }

/* Secciones criticas y SRW: un solo hilo de logica, no bloquean nada */
IMP(KERNEL32, InitializeCriticalSection) { UNUSED_REGS; RET(1, 0); }
IMP(KERNEL32, InitializeCriticalSectionAndSpinCount) {
    UNUSED_REGS; memset(P(ARG(0)), 0, 24);   /* CRITICAL_SECTION de 32 bits */
    RET(2, 1);
}
IMP(KERNEL32, EnterCriticalSection) { UNUSED_REGS; RET(1, 0); }
IMP(KERNEL32, LeaveCriticalSection) { UNUSED_REGS; RET(1, 0); }
IMP(KERNEL32, DeleteCriticalSection) { UNUSED_REGS; RET(1, 0); }
IMP(KERNEL32, TryEnterCriticalSection) { UNUSED_REGS; RET(1, 1); }
IMP(KERNEL32, AcquireSRWLockExclusive) { UNUSED_REGS; RET(1, 0); }
IMP(KERNEL32, ReleaseSRWLockExclusive) { UNUSED_REGS; RET(1, 0); }
IMP(KERNEL32, AcquireSRWLockShared) { UNUSED_REGS; RET(1, 0); }
IMP(KERNEL32, ReleaseSRWLockShared) { UNUSED_REGS; RET(1, 0); }
IMP(KERNEL32, InitializeConditionVariable) { UNUSED_REGS; RET(1, 0); }
IMP(KERNEL32, SleepConditionVariableCS) { UNUSED_REGS; if (ARG(1)) ar_sleep_us((uint64_t)ARG(1) * 1000u); RET(3, 1); }
IMP(KERNEL32, WakeConditionVariable) { UNUSED_REGS; RET(1, 0); }
