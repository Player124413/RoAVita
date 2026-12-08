package com.roa.android;

import android.content.Context;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.FrameLayout;
import android.widget.Toast;

import androidx.appcompat.app.AppCompatActivity;

/**
 * El juego en si: un SurfaceView con el contexto GLES3 del motor y encima los controles tactiles.
 * El hilo de juego y el contexto EGL son del motor (main_jni.c); aqui solo se le pasa la superficie y
 * la configuracion, y se le reenvian mando fisico y toques.
 */
public class RivalsGameActivity extends AppCompatActivity implements SurfaceHolder.Callback {
    private SurfaceView surfaceView;
    private RivalsTouchOverlayView overlay;
    private GamepadMonitor pads;
    private Prefs prefs;
    private final Handler ui = new Handler(Looper.getMainLooper());
    private boolean statsOn;
    private Toast toast;

    static boolean nativeOk = true;

    @Override protected void attachBaseContext(Context base) {
        super.attachBaseContext(LocaleHelper.wrap(base));
    }

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        prefs = new Prefs(this);
        if (!loadNative()) { finish(); return; }
        FrameLayout root = new FrameLayout(this);
        surfaceView = new SurfaceView(this);
        surfaceView.getHolder().addCallback(this);
        root.addView(surfaceView, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        overlay = new RivalsTouchOverlayView(this);
        overlay.fromJson(prefs.layoutJson());
        overlay.setOpacity(prefs.touchOpacity() / 100f);
        overlay.setVisibility(prefs.touch() ? android.view.View.VISIBLE : android.view.View.GONE);
        root.addView(overlay, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        setContentView(root);
        hideSystemUi();

        sendConfig();
        pads = new GamepadMonitor(this, prefs);
        pads.setOnPadChanged(this::updateOverlayPadState);
    }

    private boolean loadNative() {
        if (!nativeOk) return false;
        try {
            System.loadLibrary("rivals");
            return true;
        } catch (UnsatisfiedLinkError e) {
            nativeOk = false;
            new androidx.appcompat.app.AlertDialog.Builder(this)
                    .setTitle(R.string.no_engine_title)
                    .setMessage(getString(R.string.no_engine_body, "<carpeta de Rivals of Aether>"))
                    .setPositiveButton(R.string.close, (d, w) -> finish())
                    .setCancelable(false).show();
            return false;
        }
    }

    private void sendConfig() {
        NativeBridge.configure(prefs.gameDirPath(this), prefs.saveDir(this).getAbsolutePath(),
                prefs.modsDir(this).getAbsolutePath(), prefs.frameSkip(), prefs.reducedFx(),
                prefs.showFps(), prefs.texMode(), prefs.audio(), prefs.keepAspect(),
                prefs.pixelFilter(), prefs.touch(), prefs.autoHide(), prefs.enabledMods());
        NativeBridge.refreshMods();
        java.io.File ws = prefs.workshopDir(this);
        if (ws.isDirectory()) NativeBridge.mountWorkshop(ws.getAbsolutePath());
        NativeBridge.setTouchEnabled(prefs.touch());
    }

    private void hideSystemUi() {
        getWindow().getDecorView().setSystemUiVisibility(
                android.view.View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                        | android.view.View.SYSTEM_UI_FLAG_FULLSCREEN
                        | android.view.View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                        | android.view.View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                        | android.view.View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                        | android.view.View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN);
    }

    private void updateOverlayPadState() {
        boolean show = prefs.touch() && !(pads != null && pads.hasPad() && prefs.autoHide());
        overlay.setVisibility(show ? android.view.View.VISIBLE : android.view.View.GONE);
    }

    @Override public void surfaceCreated(SurfaceHolder h) {
        NativeBridge.setSurface(h.getSurface(), surfaceView.getWidth(), surfaceView.getHeight());
        NativeBridge.start();
        statsOn = prefs.showFps();
        if (statsOn) ui.post(stats);
    }

    @Override public void surfaceChanged(SurfaceHolder h, int f, int w, int hh) {
        NativeBridge.setSurface(h.getSurface(), w, hh);
    }

    @Override public void surfaceDestroyed(SurfaceHolder h) {
        NativeBridge.pause();
        NativeBridge.setSurface(null, 0, 0);
    }

    private final Runnable stats = new Runnable() {
        @Override public void run() {
            if (!statsOn) return;
            int s = NativeBridge.stepCount(), d = NativeBridge.drawCount();
            toastStats(s, d);
            ui.postDelayed(this, 1000);
        }
    };

    private void toastStats(int steps, int draws) {
        String t = getString(R.string.stats_line, steps, draws, NativeBridge.memUsedMb());
        if (toast == null) toast = Toast.makeText(this, t, Toast.LENGTH_SHORT);
        else toast.setText(t);
        toast.show();
    }

    @Override protected void onPause() {
        super.onPause();
        NativeBridge.pause();
    }

    @Override protected void onResume() {
        super.onResume();
        hideSystemUi();
        NativeBridge.resume();
        if (pads != null) pads.applyAutoHide();
    }

    @Override protected void onDestroy() {
        if (nativeOk) NativeBridge.stop();
        super.onDestroy();
    }

    @Override public boolean onKeyDown(int code, KeyEvent e) {
        if (pads != null && pads.onKey(e, true)) return true;
        if (code == KeyEvent.KEYCODE_BUTTON_START || code == KeyEvent.KEYCODE_MENU) {
            openMenu(); return true;
        }
        return super.onKeyDown(code, e);
    }

    @Override public boolean onKeyUp(int code, KeyEvent e) {
        return (pads != null && pads.onKey(e, false)) || super.onKeyUp(code, e);
    }

    @Override public boolean onGenericMotionEvent(MotionEvent e) {
        if (pads != null && pads.onMotion(e)) return true;
        return super.onGenericMotionEvent(e);
    }

    /** START del mando con el dedo en el borde derecho: menu de pausa del port. */
    private void openMenu() {
        String[] opts = {getString(R.string.resume), getString(R.string.quick_settings),
                getString(R.string.exit_launcher)};
        new androidx.appcompat.app.AlertDialog.Builder(this)
                .setTitle(R.string.pause)
                .setItems(opts, (d, i) -> {
                    if (i == 1) quickSettings();
                    if (i == 2) { NativeBridge.stop(); finish(); }
                }).show();
    }

    private void quickSettings() {
        String[] items = {getString(R.string.quick_touch) + yesNo(prefs.touch()),
                getString(R.string.quick_fps) + yesNo(prefs.showFps()),
                getString(R.string.quick_fx) + yesNo(prefs.reducedFx()),
                getString(R.string.quick_edit)};
        new androidx.appcompat.app.AlertDialog.Builder(this)
                .setTitle(R.string.quick_settings)
                .setItems(items, (d, i) -> {
                    switch (i) {
                        case 0: prefs.setTouch(!prefs.touch()); break;
                        case 1: prefs.setShowFps(!prefs.showFps()); break;
                        case 2: prefs.setReducedFx(!prefs.reducedFx()); break;
                        case 3: editLayout(); return;
                    }
                    sendConfig(); statsOn = prefs.showFps();
                    if (statsOn) ui.post(stats);
                    updateOverlayPadState();
                }).show();
    }

    private void editLayout() {
        overlay.setEditor(true);
        overlay.setOpacity(0.9f);
        new androidx.appcompat.app.AlertDialog.Builder(this)
                .setMessage(R.string.drawer_hint)
                .setPositiveButton(R.string.save, (d, w) -> {
                    prefs.setLayoutJson(overlay.toJson());
                    prefs.setTouchOpacity(Math.round(overlayOpacityBack()));
                    overlay.setEditor(false);
                    showOverlayAgain();
                })
                .setNegativeButton(R.string.cancel, (d, w) -> {
                    overlay.fromJson(prefs.layoutJson());
                    overlay.setEditor(false);
                    showOverlayAgain();
                }).show();
    }

    private String yesNo(boolean v) {
        return getString(v ? R.string.yes : R.string.no);
    }

    private float overlayOpacityBack() {
        float v = prefs.touchOpacity() / 100f;
        overlay.setOpacity(v);
        return v * 100f;
    }

    private void showOverlayAgain() {
        boolean show = prefs.touch() && !(pads != null && pads.hasPad() && prefs.autoHide());
        overlay.setVisibility(show ? android.view.View.VISIBLE : android.view.View.GONE);
    }
}
