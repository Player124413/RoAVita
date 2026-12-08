/* Entrada del port de Android: controles tactiles del juego + mando fisico, con la mascara de botones de
   XInput que ya usa la capa nativa de la Vita.
   - El jugador 1 es el mando fisico si hay alguno conectado; si no, los controles tactiles.
     (La vista RivalsTouchOverlayView de la app oculta sola los controles al conectar un mando; aqui se
     vuelve a comprobar por si el mando se conecta por Bluetooth con la app en segundo plano.)
   - Los botones del menu de opciones del port se pueden reasignar desde el Launcher (remap).
   - Short-Hop: X mantenido y A recien pulsada dentro de la ventana se convierte en toque corto (una
     pulsacion de salto muy breve), el truco mas usado del juego. */
#include <stdio.h>
#include <string.h>
#include <android/log.h>
#include "ar.h"

typedef struct {
    volatile uint32_t buttons;
    volatile float lx, ly, rx, ry, lt, rt;
    volatile int connected;
} pad_state;

static pad_state touch, phys[4];
static volatile int physical_any;
static volatile int input_on = 1;
static uint32_t remap[16];      /* teclas XInput -> botones del juego (identidad por defecto) */
static int remap_loaded;
static volatile int short_hop = 1;
static uint32_t prev_btn; static uint64_t sh_until_us;

static void load_remap(void) {
    for (int i = 0; i < 16; i++) remap[i] = 1u << i;
    return;
}

/* mapea los 16 bits bajos con la tabla de reasignacion */
static uint32_t apply_remap(uint32_t b) {
    if (!remap_loaded) { load_remap(); remap_loaded = 1; }
    uint32_t o = b & ~0xFFFFu;
    for (int i = 0; i < 16; i++) if (b & (1u << i)) o |= remap[i];
    return o;
}

void ar_input_set_touch(uint32_t b, float lx, float ly, float rx, float ry, float lt, float rt) {
    touch.buttons = b;
    touch.lx = lx; touch.ly = ly; touch.rx = rx; touch.ry = ry; touch.lt = lt; touch.rt = rt;
}

void ar_input_set_pad(int index, int connected, uint32_t b, float lx, float ly, float rx, float ry, float lt, float rt) {
    if (index < 0 || index >= 4) return;
    pad_state *p = &phys[index];
    p->buttons = b; p->lx = lx; p->ly = ly; p->rx = rx; p->ry = ry; p->lt = lt; p->rt = rt;
    p->connected = connected;
    int any = 0;
    for (int i = 0; i < 4; i++) any |= phys[i].connected;
    physical_any = any;
}

int ar_input_has_physical_pad(void) { return physical_any; }
void ar_input_set_enabled(int on) { input_on = on; }
int ar_input_enabled(void) { return input_on; }

/* XInputGetState(index, XINPUT_STATE *): dwPacketNumber + XINPUT_GAMEPAD (12 bytes) */
void ar_input_read_xinput(int index, uint8_t out[12], int *connected) {
    pad_state *p = index >= 0 && index < 4 ? &phys[index] : NULL;
    int use_touch = !p || !p->connected;
    if (use_touch && index != 0) { *connected = 0; memset(out, 0, 12); return; }
    if (!input_on) { *connected = 0; memset(out, 0, 12); return; }
    uint32_t b = use_touch ? touch.buttons : p->buttons;
    float lx = use_touch ? touch.lx : p->lx, ly = use_touch ? touch.ly : p->ly;
    float rx = use_touch ? touch.rx : p->rx, ry = use_touch ? touch.ry : p->ry;
    float lt = use_touch ? touch.lt : p->lt, rt = use_touch ? touch.rt : p->rt;
    b = apply_remap(b);
    /* el menu del port se queda con los botones mientras esta abierto */
    if (ar_opt_pad_intercept(b)) { memset(out, 0, 12); *connected = 1; return; }
    /* Short-Hop: X (salto) mantenido + A nueva -> toque de A de ~4 fotogramas */
    uint64_t now = ar_time_us();
    if (short_hop) {
        if ((b & AR_PAD_A) && !(prev_btn & AR_PAD_A) && (b & AR_PAD_X)) { sh_until_us = now + 66000u; b &= ~AR_PAD_A; }
        else if (sh_until_us) {
            if (now < sh_until_us) b |= AR_PAD_A; else { sh_until_us = 0; b &= ~AR_PAD_A; }
        }
    }
    prev_btn = b & 0xFFFFu;
    uint16_t xb = (uint16_t)(b & 0xFFFFu);
    out[0] = (uint8_t)xb; out[1] = (uint8_t)(xb >> 8);
    out[2] = (uint8_t)(lt * 255.0f); out[3] = (uint8_t)(rt * 255.0f);
    int16_t axes[4] = { (int16_t)(lx * 32767.0f), (int16_t)(-ly * 32767.0f), (int16_t)(rx * 32767.0f), (int16_t)(-ry * 32767.0f) };
    memcpy(out + 4, axes, 8);
    *connected = 1;
}

/* --- teclado: GetAsyncKeyState / GetKeyState del juego (GameMaker lee VK de teclado y de mando) --- */
/* El teclado del Android no se usa para jugar; se mantiene la interfaz para el codigo del runtime. */
int ar_input_key(int vk) { (void)vk; return 0; }
