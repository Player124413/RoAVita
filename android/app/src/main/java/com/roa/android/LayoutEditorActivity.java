package com.roa.android;

import android.content.Context;
import android.os.Bundle;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.SeekBar;
import android.widget.Switch;
import android.widget.TextView;

import androidx.appcompat.app.AppCompatActivity;

/**
 * Editor del diseno de los controles: la misma vista que se usa en el juego, a pantalla completa, con
 * una barra para elegir el control (o anadir uno), ocultarlo, cambiar su tamano y guardar el JSON.
 */
public class LayoutEditorActivity extends AppCompatActivity {
    private RivalsTouchOverlayView view;
    private Prefs prefs;
    private SeekBar size;
    private TextView sel;
    private String selected;

    @Override protected void attachBaseContext(Context base) {
        super.attachBaseContext(LocaleHelper.wrap(base));
    }

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        prefs = new Prefs(this);
        FrameLayout root = new FrameLayout(this);
        view = new RivalsTouchOverlayView(this);
        view.fromJson(prefs.layoutJson());
        view.setEditor(true);
        view.setOpacity(Math.max(0.35f, prefs.touchOpacity() / 100f));
        view.setListener(id -> { selected = id; refreshSel(); });
        root.addView(view, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        LinearLayout bar = new LinearLayout(this);
        bar.setOrientation(LinearLayout.HORIZONTAL);
        bar.setAlpha(0.92f);
        bar.setBackgroundColor(0xFF202020);
        sel = new TextView(this);
        sel.setTextSize(12);
        sel.setPadding(16, 8, 16, 8);
        bar.addView(sel, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1.2f));
        size = new SeekBar(this);
        size.setMax(100);
        size.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar s, int p, boolean u) {
                RivalsTouchOverlayView.Ctrl c = view.controls().get(selected);
                if (c != null) { c.r = 0.02f + p / 100f * 0.18f; view.invalidate(); }
            }
            @Override public void onStartTrackingTouch(SeekBar s) {}
            @Override public void onStopTrackingTouch(SeekBar s) {}
        });
        bar.addView(size, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        Switch vis = new Switch(this);
        vis.setText(R.string.visible);
        vis.setOnCheckedChangeListener((v, on) -> {
            RivalsTouchOverlayView.Ctrl c = view.controls().get(selected);
            if (c != null) { c.visible = on; view.invalidate(); }
        });
        bar.addView(vis);
        Button add = new Button(this);
        add.setText("+");
        add.setOnClickListener(v -> addMenu());
        bar.addView(add);
        Button del = new Button(this);
        del.setText("−");
        del.setOnClickListener(v -> {
            if (selected != null) { view.removeCtrl(selected); selected = null; refreshSel(); }
        });
        bar.addView(del);
        Button save = new Button(this);
        save.setText(R.string.save);
        save.setOnClickListener(v -> {
            prefs.setLayoutJson(view.toJson());
            finish();
        });
        bar.addView(save);

        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.gravity = android.view.Gravity.BOTTOM;
        root.addView(bar, lp);
        setContentView(root);
        refreshSel();
    }

    private void addMenu() {
        String[] ids = {"stick", "cstick", "btn_a", "btn_b", "btn_lb", "btn_rb", "btn_start"};
        new androidx.appcompat.app.AlertDialog.Builder(this)
                .setTitle(R.string.lee_add)
                .setItems(ids, (d, i) -> {
                    RivalsTouchOverlayView.Ctrl c = view.newCtrl(ids[i]);
                    if (ids[i].startsWith("btn_")) c.buttonMask = maskFor(ids[i]);
                    selected = c.id;
                    refreshSel();
                }).show();
    }

    private static int maskFor(String id) {
        switch (id) {
            case "btn_a": return GamepadMonitor.A;
            case "btn_b": return GamepadMonitor.B;
            case "btn_lb": return GamepadMonitor.LB;
            case "btn_rb": return GamepadMonitor.RB;
            case "btn_start": return GamepadMonitor.START;
            default: return GamepadMonitor.A;
        }
    }

    private void refreshSel() {
        RivalsTouchOverlayView.Ctrl c = selected == null ? null : view.controls().get(selected);
        sel.setText(c == null ? getString(R.string.lee_pick) : getString(R.string.lee_selected, c.id));
        if (c != null) size.setProgress(Math.round((c.r - 0.02f) / 0.18f * 100f));
    }
}
