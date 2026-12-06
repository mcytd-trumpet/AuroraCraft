package com.auroracraft.launcher.ui;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.RadialGradient;
import android.graphics.Shader;
import android.view.MotionEvent;
import android.view.View;

/** Virtual thumb stick, drawn entirely with Canvas. */
public class Joystick extends View {
    public interface Listener {
        void onMove(float x, float y);
    }

    private final Paint ring = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint knob = new Paint(Paint.ANTI_ALIAS_FLAG);
    private Listener listener;
    private float kx, ky;
    private int pointer = -1;
    private float cx, cy, baseR, knobR;
    private float startX, startY;

    public Joystick(Context c) {
        super(c);
        ring.setStyle(Paint.Style.STROKE);
        ring.setStrokeWidth(Theme.dpf(c, 1.5f));
        ring.setColor(0x66FFFFFF);
        fill.setColor(0x22101820);
        knob.setColor(0xFFFFFFFF);
    }

    public void setListener(Listener l) { listener = l; }

    @Override
    protected void onSizeChanged(int w, int h, int ow, int oh) {
        super.onSizeChanged(w, h, ow, oh);
        cx = w / 2f;
        cy = h / 2f;
        baseR = Math.min(w, h) / 2f - Theme.dpf(getContext(), 2);
        knobR = baseR * 0.42f;
        knob.setShader(new RadialGradient(cx - knobR * 0.3f, cy - knobR * 0.3f, knobR * 1.5f,
                new int[]{0xFFFFFFFF, 0xFFD9E7F2, 0xFF9FB2C4},
                new float[]{0f, 0.55f, 1f}, Shader.TileMode.CLAMP));
    }

    @Override
    protected void onDraw(Canvas canvas) {
        float r = baseR;
        canvas.drawCircle(cx, cy, r, fill);
        canvas.drawCircle(cx, cy, r, ring);
        canvas.drawCircle(cx, cy, r * 0.66f, ring);
        float tx = cx + kx * r;
        float ty = cy + ky * r;
        knob.setAlpha(235);
        canvas.drawCircle(tx, ty, knobR, knob);
        ring.setColor(0x884ADE80);
        canvas.drawCircle(tx, ty, knobR, ring);
        ring.setColor(0x66FFFFFF);
    }

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN: {
                int idx = e.getActionIndex();
                if (pointer == -1) {
                    pointer = e.getPointerId(idx);
                    startX = e.getX(idx);
                    startY = e.getY(idx);
                    update(e.getX(idx), e.getY(idx));
                }
                return true;
            }
            case MotionEvent.ACTION_MOVE: {
                int idx = e.findPointerIndex(pointer);
                if (idx >= 0) update(e.getX(idx), e.getY(idx));
                return true;
            }
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP: {
                int idx = e.getActionIndex();
                if (e.getPointerId(idx) == pointer) reset();
                return true;
            }
            case MotionEvent.ACTION_CANCEL:
                reset();
                return true;
        }
        return super.onTouchEvent(e);
    }

    private void update(float x, float y) {
        float dx = x - startX;
        float dy = y - startY;
        float len = (float) Math.hypot(dx, dy);
        float max = baseR * 0.78f;
        if (len > max) {
            dx = dx / len * max;
            dy = dy / len * max;
        }
        kx = dx / baseR;
        ky = dy / baseR;
        float nx = Math.max(-1f, Math.min(1f, kx / 0.72f));
        float ny = Math.max(-1f, Math.min(1f, ky / 0.72f));
        if (listener != null) listener.onMove(nx, -ny);
        invalidate();
    }

    private void reset() {
        pointer = -1;
        kx = 0;
        ky = 0;
        if (listener != null) listener.onMove(0f, 0f);
        invalidate();
    }
}
