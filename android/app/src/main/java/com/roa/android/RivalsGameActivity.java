package com.roa.android;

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
                    .setTitle("Falta el motor")
                    .setMessage("Este APK se compiló sin el juego dentro.\n\nCompila con:\n  bash tools/android_run/build.sh --datos \"<carpeta de Rivals of Aether>\"\n\nEl motor deriva de tu copia de Steam y no se puede compartir.")
                    .setPositiveButton("Cerrar", (d, w) -> finish())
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
        String t = "PASOS " + steps + "  DIBUJOS " + draws + "  RAM " + NativeBridge.memUsedMb() + " MiB";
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
        String[] opts = {"Seguir", "Ajustes rápidos", "Salir al Launcher"};
        new androidx.appcompat.app.AlertDialog.Builder(this)
                .setTitle("Pausa")
                .setItems(opts, (d, i) -> {
                    if (i == 1) quickSettings();
                    if (i == 2) { NativeBridge.stop(); finish(); }
                }).show();
    }

    private void quickSettings() {
        String[] items = {"Controles táctiles: " + (prefs.touch() ? "sí" : "no"),
                "Contador de fps: " + (prefs.showFps() ? "sí" : "no"),
                "Efectos reducidos: " + (prefs.reducedFx() ? "sí" : "no"),
                "Editar posición de controles"};
        new androidx.appcompat.app.AlertDialog.Builder(this)
                .setTitle("Ajustes rápidos")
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
                .setMessage("Arrastra cada control a su sitio. Dos dedos sobre un control cambian su tamaño.")
                .setPositiveButton("Guardar", (d, w) -> {
                    prefs.setLayoutJson(overlay.toJson());
                    prefs.setTouchOpacity(Math.round(overlayOpacityBack()));
                    overlay.setEditor(false);
                    showOverlayAgain();
                })
                .setNegativeButton("Cancelar", (d, w) -> {
                    overlay.fromJson(prefs.layoutJson());
                    overlay.setEditor(false);
                    showOverlayAgain();
                }).show();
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
