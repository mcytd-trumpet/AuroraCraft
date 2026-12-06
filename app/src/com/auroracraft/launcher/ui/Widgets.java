package com.auroracraft.launcher.ui;

import android.animation.ValueAnimator;
import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RadialGradient;
import android.graphics.RectF;
import android.graphics.Shader;
import android.os.SystemClock;
import android.view.MotionEvent;
import android.view.View;
import android.view.animation.DecelerateInterpolator;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;

/** Hand-drawn widgets: no image assets, everything renders with Canvas. */
public final class Widgets {
    private Widgets() {}

    // ---------------------------------------------------------------- background
    public static class Bg extends View {
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint grid = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint vignette = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final long t0 = SystemClock.uptimeMillis();
        private float radius;
        private RadialGradient green;
        private RadialGradient cyan;
        private RadialGradient violet;

        public Bg(Context c) {
            super(c);
            grid.setColor(0x08FFFFFF);
            grid.setStrokeWidth(Theme.dpf(c, 1));
            setLayerType(LAYER_TYPE_HARDWARE, null);
        }

        @Override
        protected void onSizeChanged(int w, int h, int ow, int oh) {
            super.onSizeChanged(w, h, ow, oh);
            radius = Math.max(w, h) * 0.62f;
            green = new RadialGradient(0, 0, radius,
                    new int[]{0x334ADE80, 0x124ADE80, 0x004ADE80}, new float[]{0f, 0.5f, 1f}, Shader.TileMode.CLAMP);
            cyan = new RadialGradient(0, 0, radius,
                    new int[]{0x2E22D3EE, 0x0E22D3EE, 0x0022D3EE}, new float[]{0f, 0.5f, 1f}, Shader.TileMode.CLAMP);
            violet = new RadialGradient(0, 0, radius,
                    new int[]{0x266366F1, 0x0A6366F1, 0x006366F1}, new float[]{0f, 0.5f, 1f}, Shader.TileMode.CLAMP);
            vignette.setShader(new RadialGradient(w / 2f, h / 2f, Math.max(w, h) * 0.85f,
                    new int[]{0x00000000, 0x00000000, 0xAA000000}, new float[]{0f, 0.55f, 1f},
                    Shader.TileMode.CLAMP));
        }

        private void blob(Canvas canvas, RadialGradient sh, float cx, float cy, float scale) {
            if (sh == null) return;
            paint.setShader(sh);
            canvas.save();
            canvas.translate(cx, cy);
            canvas.scale(scale, scale);
            canvas.drawCircle(0, 0, radius, paint);
            canvas.restore();
        }

        @Override
        protected void onDraw(Canvas canvas) {
            float w = getWidth(), h = getHeight();
            canvas.drawColor(Theme.BG);
            float s = (SystemClock.uptimeMillis() - t0) / 1000f;
            blob(canvas, green, w * 0.14f + (float) Math.sin(s * 0.13) * w * 0.06f,
                    h * 0.10f + (float) Math.cos(s * 0.11) * h * 0.05f, 0.75f);
            blob(canvas, cyan, w * 0.92f + (float) Math.cos(s * 0.09) * w * 0.05f,
                    h * 0.32f + (float) Math.sin(s * 0.15) * h * 0.06f, 0.55f);
            blob(canvas, violet, w * 0.55f + (float) Math.sin(s * 0.07) * w * 0.09f,
                    h * 0.95f, 0.7f);

            int step = Theme.dp(getContext(), 56);
            for (int x = 0; x < w; x += step) canvas.drawLine(x, 0, x, h, grid);
            for (int y = 0; y < h; y += step) canvas.drawLine(0, y, w, y, grid);

            canvas.drawRect(0, 0, w, h, vignette);
            postInvalidateOnAnimation();
        }
    }

    // --------------------------------------------------------------------- card
    public static class Card extends FrameLayout {
        public Card(Context c, float radiusDp, int fill, int stroke) {
            super(c);
            setBackground(Theme.stroke(c, fill, stroke, radiusDp, 1));
            setClipToPadding(false);
        }

        public Card(Context c, int fill) {
            this(c, 18, fill, Theme.STROKE);
        }

        public Card(Context c) {
            this(c, 18, 0xCC171C25, Theme.STROKE);
        }
    }

    // --------------------------------------------------------------------- icon
    public static class Icon extends View {
        public static final int HOME = 0, MODS = 1, SETTINGS = 2, PLAY = 3, BACK = 4,
                CPU = 5, MEM = 6, GPU = 7, JAVA = 8, SCAN = 9, PLUS = 10, FOLDER = 11,
                BLOCK = 12, CHEVRON = 13, CLOSE = 14, WORLD = 15;
        private int type = HOME;
        private int color = Theme.TEXT;
        private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Path path = new Path();

        public Icon(Context c) {
            super(c);
            p.setStyle(Paint.Style.STROKE);
            p.setStrokeCap(Paint.Cap.ROUND);
            p.setStrokeJoin(Paint.Join.ROUND);
        }

        public Icon type(int t) { type = t; invalidate(); return this; }
        public Icon color(int c) { color = c; invalidate(); return this; }
        public Icon size(int dp) {
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                    Theme.dp(getContext(), dp), Theme.dp(getContext(), dp));
            setLayoutParams(lp);
            return this;
        }

        @Override
        protected void onDraw(Canvas canvas) {
            float w = getWidth(), h = getHeight();
            float size = Math.min(w, h);
            float scale = size / 24f;
            canvas.save();
            canvas.translate((w - size) / 2f, (h - size) / 2f);
            canvas.scale(scale, scale);
            p.setColor(color);
            p.setStrokeWidth(1.75f);
            p.setStyle(Paint.Style.STROKE);
            path.reset();
            switch (type) {
                case HOME:
                    path.moveTo(3.5f, 10.5f); path.lineTo(12f, 3.5f); path.lineTo(20.5f, 10.5f);
                    path.lineTo(20.5f, 20f); path.lineTo(14.5f, 20f); path.lineTo(14.5f, 14f);
                    path.lineTo(9.5f, 14f); path.lineTo(9.5f, 20f); path.lineTo(3.5f, 20f);
                    path.close();
                    canvas.drawPath(path, p);
                    break;
                case MODS:
                    for (int i = 0; i < 4; i++) {
                        float x = 4 + (i % 2) * 9;
                        float y = 4 + (i / 2) * 9;
                        canvas.drawRoundRect(new RectF(x, y, x + 7, y + 7), 1.6f, 1.6f, p);
                    }
                    break;
                case SETTINGS:
                    canvas.drawCircle(12, 12, 3.2f, p);
                    canvas.drawCircle(12, 12, 7.2f, p);
                    for (int i = 0; i < 8; i++) {
                        float a = (float) (Math.PI * 2 * i / 8);
                        float x1 = 12 + (float) Math.cos(a) * 8.2f;
                        float y1 = 12 + (float) Math.sin(a) * 8.2f;
                        float x2 = 12 + (float) Math.cos(a) * 9.8f;
                        float y2 = 12 + (float) Math.sin(a) * 9.8f;
                        canvas.drawLine(x1, y1, x2, y2, p);
                    }
                    break;
                case PLAY:
                    p.setStyle(Paint.Style.FILL);
                    path.moveTo(8f, 5f); path.lineTo(19f, 12f); path.lineTo(8f, 19f);
                    path.close();
                    canvas.drawPath(path, p);
                    break;
                case BACK:
                    path.moveTo(14.5f, 5f); path.lineTo(8f, 12f); path.lineTo(14.5f, 19f);
                    canvas.drawPath(path, p);
                    break;
                case CLOSE:
                    canvas.drawLine(6, 6, 18, 18, p);
                    canvas.drawLine(18, 6, 6, 18, p);
                    break;
                case CPU:
                    canvas.drawRoundRect(new RectF(5, 5, 19, 19), 2, 2, p);
                    canvas.drawRoundRect(new RectF(9, 9, 15, 15), 1, 1, p);
                    for (int i = 0; i < 3; i++) {
                        float v = 8 + i * 4;
                        canvas.drawLine(v, 2, v, 5, p);
                        canvas.drawLine(v, 19, v, 22, p);
                        canvas.drawLine(2, v, 5, v, p);
                        canvas.drawLine(19, v, 22, v, p);
                    }
                    break;
                case MEM:
                    canvas.drawRoundRect(new RectF(4, 7, 20, 17), 2, 2, p);
                    canvas.drawLine(6.5f, 10.5f, 6.5f, 13.5f, p);
                    canvas.drawLine(10.5f, 10.5f, 10.5f, 13.5f, p);
                    canvas.drawLine(14.5f, 10.5f, 14.5f, 13.5f, p);
                    canvas.drawLine(18f, 10.5f, 18f, 13.5f, p);
                    break;
                case GPU:
                    canvas.drawRoundRect(new RectF(3, 5, 21, 16), 2, 2, p);
                    canvas.drawLine(9, 20, 15, 20, p);
                    canvas.drawLine(12, 16, 12, 20, p);
                    break;
                case JAVA:
                    path.moveTo(6.5f, 4.5f);
                    path.cubicTo(9.5f, 7.5f, 4.5f, 9.5f, 7.5f, 12.5f);
                    canvas.drawPath(path, p);
                    canvas.drawRoundRect(new RectF(5, 13, 19, 19), 2, 2, p);
                    canvas.drawLine(9.5f, 21, 9.5f, 19, p);
                    canvas.drawLine(14.5f, 21, 14.5f, 19, p);
                    break;
                case SCAN:
                    canvas.drawCircle(10.5f, 10.5f, 6.0f, p);
                    canvas.drawLine(15f, 15f, 20.5f, 20.5f, p);
                    break;
                case PLUS:
                    canvas.drawLine(12, 5, 12, 19, p);
                    canvas.drawLine(5, 12, 19, 12, p);
                    break;
                case FOLDER:
                    path.moveTo(3.5f, 7f); path.lineTo(9f, 7f); path.lineTo(11f, 9.5f);
                    path.lineTo(20.5f, 9.5f); path.lineTo(20.5f, 19f); path.lineTo(3.5f, 19f);
                    path.close();
                    canvas.drawPath(path, p);
                    break;
                case WORLD:
                    canvas.drawCircle(12, 12, 8.5f, p);
                    canvas.drawLine(3.5f, 12, 20.5f, 12, p);
                    path.addOval(new RectF(7.5f, 3.5f, 16.5f, 20.5f), Path.Direction.CW);
                    canvas.drawPath(path, p);
                    break;
                case BLOCK:
                default:
                    p.setStyle(Paint.Style.FILL);
                    Path top = new Path();
                    top.moveTo(12, 2.5f); top.lineTo(21, 7.5f); top.lineTo(12, 12.5f); top.lineTo(3, 7.5f);
                    top.close();
                    p.setColor(Theme.ACCENT);
                    canvas.drawPath(top, p);
                    p.setColor(Theme.ACCENT_2);
                    Path left = new Path();
                    left.moveTo(3, 7.5f); left.lineTo(12, 12.5f); left.lineTo(12, 22f); left.lineTo(3, 17f);
                    left.close();
                    canvas.drawPath(left, p);
                    p.setColor(Theme.alpha(Theme.ACCENT_2, 0.55f));
                    Path right = new Path();
                    right.moveTo(21, 7.5f); right.lineTo(12, 12.5f); right.lineTo(12, 22f); right.lineTo(21, 17f);
                    right.close();
                    canvas.drawPath(right, p);
                    break;
            }
            canvas.restore();
        }
    }

    // ------------------------------------------------------------- primary button
    public static class PrimaryButton extends View {
        private final Paint bg = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint shim = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint txt = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint tri = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Path clip = new Path();
        private final RectF rect = new RectF();
        private String text = "启动游戏";
        private float phase = -1f;
        private ValueAnimator anim;
        private Runnable onClick;

        public PrimaryButton(Context c) {
            super(c);
            txt.setTypeface(Theme.sans(true));
            txt.setTextSize(Theme.dpf(c, 16));
            txt.setTextAlign(Paint.Align.CENTER);
            txt.setColor(0xFF07130B);
            tri.setColor(0xFF07130B);
            setClickable(true);
            setLayerType(LAYER_TYPE_HARDWARE, null);
        }

        public void setText(String s) { text = s; invalidate(); }
        public void onClick(Runnable r) { onClick = r; }

        private void startShimmer() {
            if (anim != null) anim.cancel();
            anim = ValueAnimator.ofFloat(-0.4f, 1.4f);
            anim.setDuration(2600);
            anim.setStartDelay(700);
            anim.setRepeatCount(ValueAnimator.INFINITE);
            anim.setInterpolator(new DecelerateInterpolator(1.4f));
            anim.addUpdateListener(a -> { phase = (float) a.getAnimatedValue(); invalidate(); });
            anim.start();
        }

        @Override
        protected void onAttachedToWindow() {
            super.onAttachedToWindow();
            startShimmer();
        }

        @Override
        protected void onDetachedFromWindow() {
            if (anim != null) anim.cancel();
            super.onDetachedFromWindow();
        }

        @Override
        protected void onDraw(Canvas canvas) {
            float w = getWidth(), h = getHeight();
            float r = h / 2f;
            rect.set(0, 0, w, h);
            bg.setShader(new LinearGradient(0, 0, w, h,
                    new int[]{Theme.ACCENT, 0xFF7BE495, Theme.ACCENT_2},
                    new float[]{0f, 0.45f, 1f}, Shader.TileMode.CLAMP));
            canvas.drawRoundRect(rect, r, r, bg);
            clip.reset();
            clip.addRoundRect(rect, r, r, Path.Direction.CW);
            canvas.save();
            canvas.clipPath(clip);
            float sx = phase * w;
            shim.setShader(new LinearGradient(sx, 0, sx + w * 0.35f, h,
                    new int[]{0x00FFFFFF, 0x55FFFFFF, 0x00FFFFFF}, null, Shader.TileMode.CLAMP));
            canvas.drawRect(rect, shim);
            canvas.restore();
            float ty = h / 2f - (txt.descent() + txt.ascent()) / 2f;
            canvas.drawText(text, w / 2f + Theme.dpf(getContext(), 9), ty, txt);
            float cy = h / 2f;
            float cx = w / 2f - txt.measureText(text) / 2f - Theme.dpf(getContext(), 6);
            Path p = new Path();
            p.moveTo(cx - Theme.dpf(getContext(), 5), cy - Theme.dpf(getContext(), 7));
            p.lineTo(cx + Theme.dpf(getContext(), 7), cy);
            p.lineTo(cx - Theme.dpf(getContext(), 5), cy + Theme.dpf(getContext(), 7));
            p.close();
            canvas.drawPath(p, tri);
        }

        @Override
        public boolean onTouchEvent(MotionEvent e) {
            switch (e.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                    animate().scaleX(0.97f).scaleY(0.97f).setDuration(90).start();
                    return true;
                case MotionEvent.ACTION_CANCEL:
                case MotionEvent.ACTION_UP:
                    animate().scaleX(1f).scaleY(1f).setDuration(120).start();
                    if (e.getActionMasked() == MotionEvent.ACTION_UP) performClick();
                    return true;
            }
            return super.onTouchEvent(e);
        }

        @Override
        public boolean performClick() {
            super.performClick();
            if (onClick != null) onClick.run();
            return true;
        }
    }

    // ------------------------------------------------------------------- slider
    public static class Slider extends View {
        public interface OnChange { void onChange(int value, boolean fromUser); }
        private int min, max, step, value;
        private String suffix = "";
        private final Paint track = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint thumb = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint label = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final RectF rect = new RectF();
        private OnChange listener;
        private float press = 0f;

        public Slider(Context c, int min, int max, int step, int value) {
            super(c);
            this.min = min; this.max = max;
            this.step = Math.max(1, step);
            this.value = value;
            track.setColor(0xFF272D3A);
            label.setColor(Theme.ACCENT);
            label.setTypeface(Theme.sans(true));
            label.setTextSize(Theme.dpf(c, 13));
            label.setTextAlign(Paint.Align.RIGHT);
            setLayerType(LAYER_TYPE_HARDWARE, null);
        }

        public Slider suffix(String s) { suffix = s; invalidate(); return this; }
        public void onChange(OnChange l) { listener = l; }
        public int value() { return value; }
        public void value(int v) {
            value = clamp(v);
            invalidate();
        }

        private int clamp(int v) {
            int snapped = Math.round((v - min) / (float) step) * step + min;
            return Math.max(min, Math.min(max, snapped));
        }

        @Override
        protected void onMeasure(int w, int h) {
            setMeasuredDimension(MeasureSpec.getSize(w), Theme.dp(getContext(), 52));
        }

        private float trackRight() {
            return getWidth() - Theme.dpf(getContext(), 76);
        }

        @Override
        protected void onDraw(Canvas canvas) {
            float h = getHeight();
            float cy = h / 2f;
            float right = Math.max(Theme.dpf(getContext(), 40), trackRight());
            float th = Theme.dpf(getContext(), 7);
            rect.set(0, cy - th / 2, right, cy + th / 2);
            canvas.drawRoundRect(rect, th / 2, th / 2, track);
            float t = (value - min) / (float) (max - min);
            float fx = right * t;
            if (fx > th) {
                rect.set(0, cy - th / 2, fx, cy + th / 2);
                fill.setShader(new LinearGradient(0, 0, Math.max(fx, 1), 0,
                        Theme.ACCENT, Theme.ACCENT_2, Shader.TileMode.CLAMP));
                canvas.drawRoundRect(rect, th / 2, th / 2, fill);
            }
            float r = Theme.dpf(getContext(), 9) * (1f + 0.18f * press);
            thumb.setColor(0x334ADE80);
            canvas.drawCircle(fx, cy, r + Theme.dpf(getContext(), 3), thumb);
            thumb.setColor(0xFFF4FFF8);
            canvas.drawCircle(fx, cy, r, thumb);
            canvas.drawText(value + suffix, getWidth(), cy + Theme.dpf(getContext(), 4.5f), label);
        }

        private void update(float x, boolean fromUser) {
            float right = Math.max(Theme.dpf(getContext(), 40), trackRight());
            float t = Math.max(0f, Math.min(1f, x / right));
            int nv = clamp(Math.round(min + t * (max - min)));
            if (nv != value) {
                value = nv;
                if (listener != null) listener.onChange(value, fromUser);
            }
            invalidate();
        }

        @Override
        public boolean onTouchEvent(MotionEvent e) {
            switch (e.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                    press = 1f;
                    update(e.getX(), true);
                    animate().cancel();
                    return true;
                case MotionEvent.ACTION_MOVE:
                    update(e.getX(), true);
                    return true;
                case MotionEvent.ACTION_UP:
                case MotionEvent.ACTION_CANCEL:
                    press = 0f;
                    invalidate();
                    if (e.getActionMasked() == MotionEvent.ACTION_UP) performClick();
                    return true;
            }
            return super.onTouchEvent(e);
        }
    }

    // ------------------------------------------------------------------- toggle
    public static class Toggle extends View {
        public interface OnChange { void onChange(boolean on); }
        private boolean on;
        private float pos;
        private final Paint bg = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint knob = new Paint(Paint.ANTI_ALIAS_FLAG);
        private OnChange listener;

        public Toggle(Context c, boolean on) {
            super(c);
            this.on = on;
            this.pos = on ? 1f : 0f;
        }

        public void onChange(OnChange l) { listener = l; }
        public void set(boolean v) {
            on = v;
            animate().cancel();
            ValueAnimator a = ValueAnimator.ofFloat(pos, v ? 1f : 0f);
            a.setDuration(180);
            a.addUpdateListener(x -> { pos = (float) x.getAnimatedValue(); invalidate(); });
            a.start();
        }
        public boolean isOn() { return on; }

        @Override
        protected void onMeasure(int w, int h) {
            setMeasuredDimension(Theme.dp(getContext(), 48), Theme.dp(getContext(), 28));
        }

        @Override
        protected void onDraw(Canvas canvas) {
            float w = getWidth(), h = getHeight();
            float r = h / 2f;
            bg.setColor(Theme.mix(0xFF2A303C, Theme.ACCENT, pos));
            canvas.drawRoundRect(new RectF(0, 0, w, h), r, r, bg);
            float kr = r - Theme.dpf(getContext(), 3);
            float cx = kr + Theme.dpf(getContext(), 3) + (w - 2 * (kr + Theme.dpf(getContext(), 3))) * pos;
            knob.setColor(0xFFF2FFF7);
            canvas.drawCircle(cx, r, kr, knob);
        }

        @Override
        public boolean onTouchEvent(MotionEvent e) {
            if (e.getActionMasked() == MotionEvent.ACTION_UP) {
                on = !on;
                set(on);
                if (listener != null) listener.onChange(on);
                performClick();
            }
            return true;
        }
    }

    public static TextView chip(Context c, String text, int color) {
        TextView t = Theme.label(c, text, 11, color, true);
        t.setBackground(Theme.stroke(c, Theme.alpha(color, 0.10f), Theme.alpha(color, 0.35f), 20, 1));
        t.setPadding(Theme.dp(c, 10), Theme.dp(c, 5), Theme.dp(c, 10), Theme.dp(c, 5));
        return t;
    }

    public static View divider(Context c) {
        View v = new View(c);
        v.setBackgroundColor(0x14FFFFFF);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, Math.max(1, Theme.dp(c, 1)));
        v.setLayoutParams(lp);
        return v;
    }
}
