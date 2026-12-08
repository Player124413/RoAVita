package com.roa.android;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.PorterDuff;
import android.util.SparseArray;
import android.view.MotionEvent;
import android.view.View;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.util.LinkedHashMap;
import java.util.Map;

/**
 * Controles tactiles del juego: stick izquierdo con puerta octogonal, stick C (derecho), botones A B
 * (salto y ataque), gatillos y START. El editor de la app escribe el mismo JSON (touch_layout) que lee
 * esta vista: cada control tiene centro (x,y en 0..1 de la superficie), radio, opacidad y visibilidad.
 * No bloquea nada: cada dedo se asigna al control que empezo en su zona y el resto del tiempo solo manda
 * el estado a NativeBridge.setTouch.
 */
public class RivalsTouchOverlayView extends View {
    public static final class Ctrl {
        public String id;
        public float x = 0.5f, y = 0.5f, r = 0.09f;   // posicion y radio relativos al lado corto
        public boolean visible = true;
        public boolean analog;                         // stick (true) o boton (false)
        public int buttonMask;                          // boton o boton del stick al empujar
    }

    private static final String[] DEFAULT_IDS = {"stick", "cstick", "btn_a", "btn_b", "btn_lb", "btn_rb", "btn_start"};
    private final Map<String, Ctrl> ctrls = new LinkedHashMap<>();
    private final SparseArray<String> fingerCtrl = new SparseArray<>();
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint gatePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path gatePath = new Path();
    private float opacity = 0.55f;
    private boolean editor;
    private int activeCtrl = -1;   // editor: control que se esta arrastrando con el dedo
    private float dragDX, dragDY;
    private int buttons;
    private float lx, ly, rx, ry, lt, rt;
    private float w, h, unit;

    public RivalsTouchOverlayView(Context ctx) {
        super(ctx);
        setLayerType(LAYER_TYPE_HARDWARE, null);
        setWillNotDraw(false);
        defaults();
        paint.setStyle(Paint.Style.STROKE);
        gatePaint.setStyle(Paint.Style.STROKE);
    }

    private void defaults() {
        ctrls.clear();
        Ctrl s = new Ctrl(); s.id = "stick"; s.x = 0.11f; s.y = 0.72f; s.r = 0.085f; s.analog = true; ctrls.put(s.id, s);
        Ctrl c = new Ctrl(); c.id = "cstick"; c.x = 0.89f; c.y = 0.72f; c.r = 0.07f; c.analog = true; ctrls.put(c.id, c);
        Ctrl a = new Ctrl(); a.id = "btn_a"; a.x = 0.83f; a.y = 0.62f; a.r = 0.075f; a.buttonMask = GamepadMonitor.A; ctrls.put(a.id, a);
        Ctrl b = new Ctrl(); b.id = "btn_b"; b.x = 0.925f; b.y = 0.42f; b.r = 0.075f; b.buttonMask = GamepadMonitor.B; ctrls.put(b.id, b);
        Ctrl lb = new Ctrl(); lb.id = "btn_lb"; lb.x = 0.055f; lb.y = 0.36f; lb.r = 0.045f; lb.buttonMask = GamepadMonitor.LB; ctrls.put(lb.id, lb);
        Ctrl rb = new Ctrl(); rb.id = "btn_rb"; rb.x = 0.055f; rb.y = 0.50f; rb.r = 0.045f; rb.buttonMask = GamepadMonitor.RB; ctrls.put(rb.id, rb);
        Ctrl st = new Ctrl(); st.id = "btn_start"; st.x = 0.97f; st.y = 0.10f; st.r = 0.03f; st.buttonMask = GamepadMonitor.START; ctrls.put(st.id, st);
    }

    public void setOpacity(float v) { opacity = v; invalidate(); }
    public void setEditor(boolean on) { editor = on; invalidate(); }
    public boolean isEditor() { return editor; }
    public Map<String, Ctrl> controls() { return ctrls; }

    public Ctrl newCtrl(String id) {
        Ctrl c = new Ctrl();
        c.id = uniqueId(id);
        c.x = 0.5f; c.y = 0.3f; c.r = 0.05f;
        if (id.startsWith("stick") || id.startsWith("cstick")) { c.analog = true; c.r = 0.07f; }
        else if (id.startsWith("btn")) c.buttonMask = GamepadMonitor.A;
        ctrls.put(c.id, c);
        invalidate();
        return c;
    }
    private String uniqueId(String base) {
        String id = base; int k = 2;
        while (ctrls.containsKey(id)) id = base + "_" + (k++);
        return id;
    }
    public void removeCtrl(String id) {
        if (DEFAULT_IDS.length == 0) return;
        ctrls.remove(id); invalidate();
    }

    @Override protected void onSizeChanged(int ww, int hh, int ow, int oh) {
        w = ww; h = hh; unit = Math.min(w, h);
        super.onSizeChanged(ww, hh, ow, oh);
    }

    private float cx(Ctrl c) { return c.x * w; }
    private float cy(Ctrl c) { return c.y * h; }
    private float rad(Ctrl c) { return c.r * unit; }

    @Override protected void onDraw(Canvas cv) {
        super.onDraw(cv);
        boolean show = editor || NativeBridge.hasPad() == false;
        if (!show && !editor) return;
        gatePath.reset();  // circulo guia de los sticks
        int alpha = (int) (opacity * 255);
        for (Ctrl c : ctrls.values()) {
            if (!c.visible && !editor) continue;
            float x = cx(c), y = cy(c), r = rad(c);
            boolean pressed = false;
            for (int i = 0; i < fingerCtrl.size(); i++) {
                if (c.id.equals(fingerCtrl.valueAt(i))) { pressed = true; break; }
            }
            int col = c.analog ? Color.rgb(76, 194, 255) : Color.rgb(255, 122, 26);
            if (pressed) col = Color.rgb(255, 255, 255);
            paint.setStyle(Paint.Style.FILL);
            paint.setColor(colorWithAlpha(col, alpha / 3));
            cv.drawCircle(x, y, r, paint);
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(Math.max(2f, unit * 0.004f));
            paint.setColor(colorWithAlpha(col, alpha));
            if (c.analog) cv.drawCircle(x, y, r, paint);
            else {
                gatePath.reset();
                gatePath.addCircle(x, y, r, Path.Direction.CW);
                cv.drawPath(gatePath, paint);
            }
            if (editor) {
                paint.setStyle(Paint.Style.FILL);
                paint.setColor(colorWithAlpha(Color.WHITE, 200));
                Paint txt = new Paint(Paint.ANTI_ALIAS_FLAG);
                txt.setColor(Color.WHITE);
                txt.setTextSize(unit * 0.03f);
                txt.setTextAlign(Paint.Align.CENTER);
                cv.drawText(c.id, x, y - r - unit * 0.01f, txt);
            }
            if (c.analog) drawStick(cv, c, x, y, r, alpha);
        }
    }

    private void drawStick(Canvas cv, Ctrl c, float x, float y, float r, int alpha) {
        float kx = x, ky = y;
        if ("stick".equals(c.id)) { kx = x + lx * r; ky = y - ly * r; }
        else if ("cstick".equals(c.id)) { kx = x + rx * r; ky = y - ry * r; }
        // puerta octogonal: 8 lados a 45 grados, como la de GameCube (y de Rivals)
        gatePath.reset();
        float inR = r * 0.86f, outR = r * 1.06f;
        for (int i = 0; i <= 8; i++) {
            double a = Math.PI / 8 + i * Math.PI / 4;
            float px = (float) (x + Math.cos(a) * inR), py = (float) (y + Math.sin(a) * inR);
            if (i == 0) gatePath.moveTo(px, py); else gatePath.lineTo(px, py);
        }
        for (int i = 8; i >= 0; i--) {
            double a = Math.PI / 8 + i * Math.PI / 4;
            gatePath.lineTo((float) (x + Math.cos(a) * outR), (float) (y + Math.sin(a) * outR));
        }
        gatePath.close();
        gatePaint.setStyle(Paint.Style.STROKE);
        gatePaint.setStrokeWidth(Math.max(2f, unit * 0.003f));
        gatePaint.setColor(colorWithAlpha(Color.WHITE, alpha / 2));
        cv.drawPath(gatePath, gatePaint);
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(colorWithAlpha(Color.WHITE, alpha));
        cv.drawCircle(kx, ky, r * 0.34f, paint);
    }

    private static int colorWithAlpha(int col, int a) {
        return Color.argb(Math.max(0, Math.min(255, a)), Color.red(col), Color.green(col), Color.blue(col));
    }

    @Override public boolean onTouchEvent(MotionEvent e) {
        int action = e.getActionMasked();
        if (editor) return editorTouch(e, action);
        switch (action) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN: {
                int i = e.getActionIndex();
                int id = e.getPointerId(i);
                Ctrl c = hit(e.getX(i), e.getY(i));
                if (c != null) {
                    fingerCtrl.put(id, c.id);
                    apply();
                }
                break;
            }
            case MotionEvent.ACTION_MOVE: {
                for (int i = 0; i < e.getPointerCount(); i++) {
                    Ctrl c = byId(fingerCtrl.get(e.getPointerId(i)));
                    if (c != null && c.analog) setStick(c, e.getX(i), e.getY(i));
                }
                apply();
                break;
            }
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP:
            case MotionEvent.ACTION_CANCEL: {
                int i = e.getActionIndex();
                Ctrl c = byId(fingerCtrl.get(e.getPointerId(i)));
                if (c != null) {
                    if (c.analog) setStick(c, cx(c), cy(c));
                    fingerCtrl.remove(e.getPointerId(i));
                }
                apply();
                break;
            }
        }
        invalidate();
        return true;
    }

    private Ctrl byId(String id) { return id == null ? null : ctrls.get(id); }

    private Ctrl hit(float x, float y) {
        Ctrl best = null; float bestD = Float.MAX_VALUE;
        for (Ctrl c : ctrls.values()) {
            if (!c.visible) continue;
            float d = (float) Math.hypot(x - cx(c), y - cy(c));
            if (d <= rad(c) * 1.25f && d < bestD) { best = c; bestD = d; }
        }
        return best;
    }

    private void setStick(Ctrl c, float px, float py) {
        float r = rad(c);
        float dx = (px - cx(c)) / r, dy = -(py - cy(c)) / r;
        // puerta octogonal: recorta el vector al lado del octogono
        float m = Math.max(Math.abs(dx), Math.abs(dy)) * 0.7654f + Math.min(Math.abs(dx), Math.abs(dy)) * 0.4142f;
        if (m > 1f) { dx /= m; dy /= m; }
        if ("stick".equals(c.id)) { lx = dx; ly = dy; }
        else { rx = dx; ry = dy; }
    }

    private void apply() {
        buttons = 0;
        for (int i = 0; i < fingerCtrl.size(); i++) {
            Ctrl c = byId(fingerCtrl.valueAt(i));
            if (c != null && !c.analog) buttons |= c.buttonMask;
        }
        NativeBridge.setTouch(buttons, lx, ly, rx, ry, lt, rt);
    }

    // --- editor: arrastrar (y con dos dedos, cambiar el radio) ---
    private boolean editorTouch(MotionEvent e, int action) {
        int i = e.getActionIndex();
        switch (action) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN: {
                Ctrl c = hit(e.getX(i), e.getY(i));
                if (c != null) {
                    activeCtrl = ctrls.values().stream().toList().indexOf(c);
                    dragDX = e.getX(i) - cx(c);
                    dragDY = e.getY(i) - cy(c);
                }
                if (listener != null && c != null) listener.onSelect(c.id);
                break;
            }
            case MotionEvent.ACTION_MOVE: {
                if (activeCtrl >= 0 && e.getPointerCount() == 1) {
                    Ctrl c = ctrls.values().stream().toList().get(activeCtrl);
                    c.x = Math.max(0.02f, Math.min(0.98f, (e.getX(i) - dragDX) / w));
                    c.y = Math.max(0.02f, Math.min(0.98f, (e.getY(i) - dragDY) / h));
                } else if (activeCtrl >= 0 && e.getPointerCount() >= 2) {
                    Ctrl c = ctrls.values().stream().toList().get(activeCtrl);
                    float d = (float) Math.hypot(e.getX(0) - e.getX(1), e.getY(0) - e.getY(1));
                    c.r = Math.max(0.02f, Math.min(0.20f, d * 0.5f / unit));
                }
                invalidate();
                break;
            }
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP:
                if (action == MotionEvent.ACTION_UP) activeCtrl = -1;
                break;
        }
        return true;
    }

    public interface Listener { void onSelect(String id); }
    private Listener listener;
    public void setListener(Listener l) { listener = l; }

    // --- JSON del diseno (mismo formato que guarda el Launcher) ---
    public String toJson() {
        JSONObject o = new JSONObject();
        try {
            o.put("v", 1);
            o.put("opacity", opacity);
            JSONArray a = new JSONArray();
            for (Ctrl c : ctrls.values()) {
                JSONObject j = new JSONObject();
                j.put("id", c.id);
                j.put("x", c.x); j.put("y", c.y); j.put("r", c.r);
                j.put("visible", c.visible);
                j.put("analog", c.analog);
                j.put("mask", c.buttonMask);
                a.put(j);
            }
            o.put("controls", a);
        } catch (JSONException ignored) {
        }
        return o.toString();
    }

    public void fromJson(String s) {
        if (s == null) return;
        try {
            JSONObject o = new JSONObject(s);
            opacity = (float) o.optDouble("opacity", opacity);
            JSONArray a = o.optJSONArray("controls");
            if (a == null) return;
            ctrls.clear();
            for (int i = 0; i < a.length(); i++) {
                JSONObject j = a.getJSONObject(i);
                Ctrl c = new Ctrl();
                c.id = j.optString("id", "btn");
                c.x = (float) j.optDouble("x", 0.5);
                c.y = (float) j.optDouble("y", 0.5);
                c.r = (float) j.optDouble("r", 0.05);
                c.visible = j.optBoolean("visible", true);
                c.analog = j.optBoolean("analog", false);
                c.buttonMask = j.optInt("mask", 0);
                ctrls.put(c.id, c);
            }
            invalidate();
        } catch (JSONException ignored) {
        }
    }
}
