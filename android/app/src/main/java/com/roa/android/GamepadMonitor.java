package com.roa.android;

import android.content.Context;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;

/**
 * Mando fisico -> NativeBridge.setPad. Mismo mapeo que la capa nativa (imports_ext.c cobra XInput):
 *   A B X Y -> PAD_A/B/X/Y, LB/RB, Start/Back, stick izquierdo, stick derecho (C), gatillos LT/RT.
 * Se usa dentro de la Activity del juego: onGenericMotionEvent da los sticks y onKeyDown los botones.
 */
public final class GamepadMonitor {
    // misma mascara que ar.h (AR_PAD_*): XInput
    public static final int A = 0x1000, B = 0x2000, X = 0x4000, Y = 0x8000;
    public static final int LB = 0x0100, RB = 0x0200, START = 0x0010, BACK = 0x0020;
    public static final int DUP = 0x0001, DDOWN = 0x0002, DLEFT = 0x0004, DRIGHT = 0x0008;

    private final Context ctx;
    private final int[] buttons = new int[4];
    private final float[][] sticks = new float[4][4]; // lx, ly, rx, ry
    private final float[][] triggers = new float[4][2]; // lt, rt
    private final boolean[] connected = new boolean[4];
    private boolean anyPad;
    private final Prefs prefs;
    private Runnable onPadChanged;

    public GamepadMonitor(Context ctx, Prefs prefs) {
        this.ctx = ctx;
        this.prefs = prefs;
        for (InputDevice d : allDevices()) if (isPad(d)) connect(d.getId() & 3, true);
    }

    private static InputDevice[] allDevices() {
        int[] ids = InputDevice.getDeviceIds();
        InputDevice[] out = new InputDevice[ids.length];
        for (int i = 0; i < ids.length; i++) out[i] = InputDevice.getDevice(ids[i]);
        return out;
    }

    public void setOnPadChanged(Runnable r) { onPadChanged = r; }

    public static boolean isPad(InputDevice d) {
        if (d == null) return false;
        int s = d.getSources();
        return (s & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
                || (s & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK
                || (s & InputDevice.SOURCE_DPAD) == InputDevice.SOURCE_DPAD;
    }

    public boolean hasPad() { return anyPad; }

    /** Mascara PAD_* de Android (KEYCODE_BUTTON_A = 96...). */
    private static int maskOf(int keyCode) {
        switch (keyCode) {
            case KeyEvent.KEYCODE_BUTTON_A: case KeyEvent.KEYCODE_SPACE: return A;
            case KeyEvent.KEYCODE_BUTTON_B: case KeyEvent.KEYCODE_DEL: return B;
            case KeyEvent.KEYCODE_BUTTON_X: return X;
            case KeyEvent.KEYCODE_BUTTON_Y: return Y;
            case KeyEvent.KEYCODE_BUTTON_L1: return LB;
            case KeyEvent.KEYCODE_BUTTON_R1: return RB;
            case KeyEvent.KEYCODE_BUTTON_START: return START;
            case KeyEvent.KEYCODE_BUTTON_SELECT: return BACK;
            case KeyEvent.KEYCODE_DPAD_UP: return DUP;
            case KeyEvent.KEYCODE_DPAD_DOWN: return DDOWN;
            case KeyEvent.KEYCODE_DPAD_LEFT: return DLEFT;
            case KeyEvent.KEYCODE_DPAD_RIGHT: return DRIGHT;
            default: return 0;
        }
    }

    public boolean onKey(KeyEvent e, boolean down) {
        int m = maskOf(e.getKeyCode());
        if (m == 0) return false;
        InputDevice d = e.getDevice();
        int idx = d != null ? Math.max(0, Math.min(3, d.getId() & 3)) : 0;
        if (d != null) connect(idx, true);
        if (down) buttons[idx] |= m; else buttons[idx] &= ~m;
        push(idx);
        return true;
    }

    public boolean onMotion(MotionEvent e) {
        InputDevice d = e.getDevice();
        if (d == null || !isPad(d)) return false;
        int idx = Math.max(0, Math.min(3, d.getId() & 3));
        connect(idx, true);
        sticks[idx][0] = dead(e.getAxisValue(MotionEvent.AXIS_X));
        sticks[idx][1] = dead(-e.getAxisValue(MotionEvent.AXIS_Y));  // XInput: arriba es +
        sticks[idx][2] = dead(e.getAxisValue(MotionEvent.AXIS_Z));
        sticks[idx][3] = dead(-e.getAxisValue(MotionEvent.AXIS_RZ));
        float l = e.getAxisValue(MotionEvent.AXIS_LTRIGGER), r = e.getAxisValue(MotionEvent.AXIS_RTRIGGER);
        if (l == 0 && r == 0) {  // algunos mandos usan los ejes Z/RZ para los gatillos
            l = e.getAxisValue(MotionEvent.AXIS_BRAKE);
            r = e.getAxisValue(MotionEvent.AXIS_GAS);
        }
        triggers[idx][0] = l;
        triggers[idx][1] = r;
        push(idx);
        return true;
    }

    private static float dead(float v) { return Math.abs(v) < 0.12f ? 0 : v; }

    private void connect(int idx, boolean on) {
        if (connected[idx] == on) return;
        connected[idx] = on;
        if (on) anyPad = true;
        boolean any = false;
        for (boolean b : connected) any |= b;
        anyPad = any;
        NativeBridge.setPad(idx, on, buttons[idx], sticks[idx][0], sticks[idx][1],
                sticks[idx][2], sticks[idx][3], triggers[idx][0], triggers[idx][1]);
        NativeBridge.setTouchEnabled(prefs.touch() && !(any && prefs.autoHide()));
        if (onPadChanged != null) onPadChanged.run();
    }

    private void push(int idx) {
        if (!connected[idx]) return;
        NativeBridge.setPad(idx, true, buttons[idx], sticks[idx][0], sticks[idx][1],
                sticks[idx][2], sticks[idx][3], triggers[idx][0], triggers[idx][1]);
    }

    /** Vuelve a aplicar el ocultado automatico cuando el usuario cambia los ajustes. */
    public void applyAutoHide() {
        boolean on = prefs.touch() && !(anyPad && prefs.autoHide());
        NativeBridge.setTouchEnabled(on);
    }
}
