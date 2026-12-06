package com.auroracraft.launcher;

import android.app.Activity;
import android.content.pm.ActivityInfo;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.drawable.GradientDrawable;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.TextView;

import com.auroracraft.launcher.core.NativeBridge;
import com.auroracraft.launcher.core.Prefs;
import com.auroracraft.launcher.ui.Joystick;
import com.auroracraft.launcher.ui.Theme;
import com.auroracraft.launcher.ui.Widgets;

import java.util.Locale;

/** Full-screen native game surface with a lightweight HUD. */
public class GameActivity extends Activity implements SurfaceHolder.Callback {
    private SurfaceView surface;
    private TextView fpsText, infoText, coordText;
    private View loading;
    private boolean started = false;
    private int mem, rd;
    private long seed;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private int ticks = 0;

    private final Runnable ticker = new Runnable() {
        @Override
        public void run() {
            updateHud();
            handler.postDelayed(this, 400);
        }
    };

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        immersive();

        Prefs prefs = new Prefs(this);
        mem = getIntent().getIntExtra("mem", prefs.memoryMb());
        rd = getIntent().getIntExtra("rd", prefs.renderDistance());
        seed = getIntent().getLongExtra("seed", prefs.seed());

        FrameLayout root = new FrameLayout(this);
        surface = new SurfaceView(this);
        surface.getHolder().addCallback(this);
        root.addView(surface, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        root.addView(new LookView(this), new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        buildHud(root);
        buildLoading(root);
        setContentView(root);
    }

    private void immersive() {
        getWindow().getDecorView().setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                        | View.SYSTEM_UI_FLAG_FULLSCREEN
                        | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                        | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                        | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                        | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
    }

    private void buildHud(FrameLayout root) {
        // status card
        LinearLayout card = new LinearLayout(this);
        card.setOrientation(LinearLayout.VERTICAL);
        card.setBackground(Theme.stroke(this, 0xB30C1117, 0x66262E3C, 14, 1));
        card.setPadding(Theme.dp(this, 12), Theme.dp(this, 8),
                Theme.dp(this, 14), Theme.dp(this, 8));
        fpsText = Theme.label(this, "0 FPS", 17, Theme.ACCENT, true);
        fpsText.setTypeface(android.graphics.Typeface.MONOSPACE);
        infoText = Theme.label(this, "等待内核…", 9, 0xFF9AA6B8, false);
        infoText.setTypeface(android.graphics.Typeface.MONOSPACE);
        card.addView(fpsText);
        card.addView(infoText);
        FrameLayout.LayoutParams clp = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT,
                Gravity.TOP | Gravity.LEFT);
        clp.topMargin = Theme.dp(this, 16);
        clp.leftMargin = Theme.dp(this, 18);
        root.addView(card, clp);

        coordText = Theme.label(this, "", 9, 0xCCBFD0E2, false);
        coordText.setTypeface(android.graphics.Typeface.MONOSPACE);
        FrameLayout.LayoutParams ctlp = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT,
                Gravity.TOP | Gravity.CENTER_HORIZONTAL);
        ctlp.topMargin = Theme.dp(this, 20);
        root.addView(coordText, ctlp);

        // close
        FrameLayout close = new FrameLayout(this);
        close.setBackground(Theme.round(this, 0x9910151C, 22));
        Widgets.Icon ci = new Widgets.Icon(this).type(Widgets.Icon.CLOSE).color(Theme.TEXT);
        close.addView(ci, new FrameLayout.LayoutParams(Theme.dp(this, 17), Theme.dp(this, 17),
                Gravity.CENTER));
        close.setOnClickListener(v -> finish());
        FrameLayout.LayoutParams cl = new FrameLayout.LayoutParams(Theme.dp(this, 44),
                Theme.dp(this, 44), Gravity.TOP | Gravity.RIGHT);
        cl.topMargin = Theme.dp(this, 14);
        cl.rightMargin = Theme.dp(this, 18);
        root.addView(close, cl);

        // joystick
        Joystick stick = new Joystick(this);
        stick.setListener((x, y) -> NativeBridge.setMove(x, y));
        FrameLayout.LayoutParams jlp = new FrameLayout.LayoutParams(Theme.dp(this, 138),
                Theme.dp(this, 138), Gravity.BOTTOM | Gravity.LEFT);
        jlp.leftMargin = Theme.dp(this, 22);
        jlp.bottomMargin = Theme.dp(this, 24);
        root.addView(stick, jlp);

        // jump
        TextView jump = Theme.label(this, "跳", 15, 0xFF06140B, true);
        jump.setGravity(Gravity.CENTER);
        GradientDrawable jb = Theme.gradient(this, Theme.ACCENT, Theme.ACCENT_2, 40, true);
        jump.setBackground(jb);
        jump.setOnTouchListener((v, e) -> {
            if (e.getActionMasked() == MotionEvent.ACTION_DOWN) {
                NativeBridge.setJump(true);
                v.animate().scaleX(0.92f).scaleY(0.92f).setDuration(80).start();
            } else if (e.getActionMasked() == MotionEvent.ACTION_UP
                    || e.getActionMasked() == MotionEvent.ACTION_CANCEL) {
                NativeBridge.setJump(false);
                v.animate().scaleX(1f).scaleY(1f).setDuration(120).start();
            }
            return true;
        });
        FrameLayout.LayoutParams jpl = new FrameLayout.LayoutParams(Theme.dp(this, 72),
                Theme.dp(this, 72), Gravity.BOTTOM | Gravity.RIGHT);
        jpl.rightMargin = Theme.dp(this, 30);
        jpl.bottomMargin = Theme.dp(this, 40);
        root.addView(jump, jpl);

        root.addView(new Crosshair(this), new FrameLayout.LayoutParams(Theme.dp(this, 22),
                Theme.dp(this, 22), Gravity.CENTER));
    }

    private void buildLoading(FrameLayout root) {
        FrameLayout layer = new FrameLayout(this);
        layer.setBackgroundColor(Theme.BG);
        LinearLayout col = new LinearLayout(this);
        col.setOrientation(LinearLayout.VERTICAL);
        col.setGravity(Gravity.CENTER);
        ProgressBar pb = new ProgressBar(this);
        pb.setIndeterminateTintList(android.content.res.ColorStateList.valueOf(Theme.ACCENT));
        col.addView(pb, new LinearLayout.LayoutParams(Theme.dp(this, 34), Theme.dp(this, 34)));
        TextView t = Theme.label(this, "正在生成地形…", 12, Theme.MUTED, false);
        t.setPadding(0, Theme.dp(this, 14), 0, 0);
        col.addView(t);
        layer.addView(col, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT,
                Gravity.CENTER));
        root.addView(layer, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        loading = layer;
    }

    private void updateHud() {
        ticks++;
        String s = NativeBridge.stats();
        int fps = 0, chunks = 0, memUsed = 0, workers = 0, run = 0;
        float x = 0, y = 0, z = 0;
        for (String part : s.split(";")) {
            int eq = part.indexOf('=');
            if (eq <= 0) continue;
            String k = part.substring(0, eq);
            String v = part.substring(eq + 1);
            try {
                switch (k) {
                    case "fps": fps = (int) Float.parseFloat(v); break;
                    case "chunks": chunks = (int) Float.parseFloat(v); break;
                    case "mem": memUsed = (int) Float.parseFloat(v); break;
                    case "workers": workers = (int) Float.parseFloat(v); break;
                    case "run": run = (int) Float.parseFloat(v); break;
                    case "x": x = Float.parseFloat(v); break;
                    case "y": y = Float.parseFloat(v); break;
                    case "z": z = Float.parseFloat(v); break;
                }
            } catch (Exception ignored) {
            }
        }
        if (fpsText != null) fpsText.setText(fps + " FPS");
        if (infoText != null) {
            infoText.setText(chunks + " chunks · " + memUsed + "/" + mem + " MB · "
                    + workers + " workers");
        }
        if (coordText != null) {
            coordText.setText(String.format(Locale.US, "X %.1f   Y %.1f   Z %.1f", x, y, z));
        }
        if (loading != null && (chunks > 0 || ticks > 8)) {
            final View layer = loading;
            loading = null;
            layer.animate().alpha(0f).setDuration(320).withEndAction(
                    () -> layer.setVisibility(View.GONE)).start();
        }
        if (run == 0 && ticks > 12) {
            if (infoText != null) infoText.setText("内核已停止 · " + NativeBridge.glVersion());
        }
    }

    private void startNative() {
        if (started || surface == null) return;
        SurfaceHolder holder = surface.getHolder();
        if (holder.getSurface() == null || !holder.getSurface().isValid()) return;
        int w = surface.getWidth();
        int h = surface.getHeight();
        if (w <= 0 || h <= 0) {
            handler.postDelayed(this::startNative, 120);
            return;
        }
        started = NativeBridge.startGame(holder.getSurface(),
                com.auroracraft.launcher.core.ModManager.instanceDir(this).getAbsolutePath(),
                mem, rd, seed, w, h);
        if (!started) {
            if (infoText != null) infoText.setText("无法创建 EGL 上下文");
        }
    }

    @Override
    public void surfaceCreated(SurfaceHolder holder) {
        handler.post(this::startNative);
    }

    @Override
    public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        handler.post(this::startNative);
    }

    @Override
    public void surfaceDestroyed(SurfaceHolder holder) {
        started = false;
        NativeBridge.stopGame();
    }

    @Override
    protected void onResume() {
        super.onResume();
        immersive();
        NativeBridge.setPaused(false);
        handler.removeCallbacks(ticker);
        handler.post(ticker);
    }

    @Override
    protected void onPause() {
        NativeBridge.setPaused(true);
        handler.removeCallbacks(ticker);
        super.onPause();
    }

    @Override
    protected void onDestroy() {
        handler.removeCallbacksAndMessages(null);
        NativeBridge.stopGame();
        super.onDestroy();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) immersive();
    }

    /** Drag anywhere outside the controls to look around. */
    private static class LookView extends View {
        private float lastX, lastY;
        private int pointer = -1;

        LookView(android.content.Context c) {
            super(c);
        }

        @Override
        public boolean onTouchEvent(MotionEvent e) {
            switch (e.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                case MotionEvent.ACTION_POINTER_DOWN: {
                    int idx = e.getActionIndex();
                    if (pointer == -1) {
                        pointer = e.getPointerId(idx);
                        lastX = e.getX(idx);
                        lastY = e.getY(idx);
                    }
                    return true;
                }
                case MotionEvent.ACTION_MOVE: {
                    int idx = e.findPointerIndex(pointer);
                    if (idx >= 0) {
                        float x = e.getX(idx);
                        float y = e.getY(idx);
                        NativeBridge.addLook(x - lastX, y - lastY);
                        lastX = x;
                        lastY = y;
                    }
                    return true;
                }
                case MotionEvent.ACTION_UP:
                case MotionEvent.ACTION_POINTER_UP: {
                    if (e.getPointerId(e.getActionIndex()) == pointer) pointer = -1;
                    return true;
                }
                case MotionEvent.ACTION_CANCEL:
                    pointer = -1;
                    return true;
            }
            return true;
        }
    }

    private static class Crosshair extends View {
        private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);

        Crosshair(android.content.Context c) {
            super(c);
            p.setColor(0xCCFFFFFF);
            p.setStrokeWidth(Theme.dpf(c, 1.4f));
            p.setStrokeCap(Paint.Cap.ROUND);
            setAlpha(0.75f);
        }

        @Override
        protected void onDraw(Canvas canvas) {
            float cx = getWidth() / 2f;
            float cy = getHeight() / 2f;
            float g = Theme.dpf(getContext(), 3);
            float l = Theme.dpf(getContext(), 7);
            canvas.drawLine(cx - g - l, cy, cx - g, cy, p);
            canvas.drawLine(cx + g, cy, cx + g + l, cy, p);
            canvas.drawLine(cx, cy - g - l, cx, cy - g, p);
            canvas.drawLine(cx, cy + g, cx, cy + g + l, p);
        }
    }
}
