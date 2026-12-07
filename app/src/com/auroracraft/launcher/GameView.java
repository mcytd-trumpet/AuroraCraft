package com.auroracraft.launcher;

import android.content.Context;
import android.opengl.GLSurfaceView;
import android.util.AttributeSet;
import android.view.MotionEvent;

import com.auroracraft.core.NativeBridge;
import com.auroracraft.core.Prefs;

import javax.microedition.khronos.egl.EGLConfig;
import javax.microedition.khronos.opengles.GL10;

/**
 * GLSurfaceView that owns the C engine lifetime.
 *
 * The view does no drawing itself: onDrawFrame hands the delta time to the C
 * frame loop, which draws sky, chunks, the skin model and the HUD in one pass.
 * Touch events are forwarded as raw pointer streams so the native HUD can do its
 * own hit testing (joystick / jump / camera buttons).
 */
public class GameView extends GLSurfaceView implements GLSurfaceView.Renderer {

    private static final int TOUCH_DOWN = 0;
    private static final int TOUCH_MOVE = 1;
    private static final int TOUCH_UP = 2;

    private final Prefs prefs;
    private long lastFrameNs;
    private boolean firstFrameNotified;
    private Runnable onFirstFrame;

    public GameView(Context context, AttributeSet attrs) {
        super(context, attrs);
        prefs = new Prefs(context);
        setEGLContextClientVersion(3);
        setEGLConfigChooser(8, 8, 8, 8, 24, 0);
        setPreserveEGLContextOnPause(true);
        setRenderer(this);
        setRenderMode(RENDERMODE_CONTINUOUSLY);
        setFocusable(true);
    }

    public void setOnFirstFrame(Runnable r) {
        onFirstFrame = r;
    }

    @Override
    public void onSurfaceCreated(GL10 gl, EGLConfig config) {
        /* A lost EGL context invalidates every texture, so always rebuild the
         * engine state from scratch; nativeShutdown is a no-op on first run. */
        NativeBridge.nativeShutdown();
        NativeBridge.nativeInit(getContext().getAssets());
        NativeBridge.nativeSetMode(prefs.renderMode());
        NativeBridge.nativeSetRenderDistance(prefs.renderDistance());
        NativeBridge.nativeSetDayTime(prefs.dayTime());
        NativeBridge.nativeSetTheme(com.auroracraft.ui.ThemeManager.isDark(getContext()));
        String skin = prefs.skinPath();
        if (skin != null && !skin.isEmpty()) {
            NativeBridge.nativeLoadSkinFile(skin);
        }
        lastFrameNs = System.nanoTime();
    }

    @Override
    public void onSurfaceChanged(GL10 gl, int width, int height) {
        NativeBridge.nativeResize(width, height);
        lastFrameNs = System.nanoTime();
    }

    @Override
    public void onDrawFrame(GL10 gl) {
        long now = System.nanoTime();
        float dt = (now - lastFrameNs) / 1_000_000_000f;
        lastFrameNs = now;
        if (dt > 0.25f) {
            dt = 0.25f;
        }
        NativeBridge.nativeFrame(dt);
        if (!firstFrameNotified) {
            firstFrameNotified = true;
            final Runnable r = onFirstFrame;
            if (r != null) {
                post(new Runnable() {
                    @Override
                    public void run() {
                        r.run();
                    }
                });
            }
        }
    }

    @Override
    public boolean onTouchEvent(MotionEvent ev) {
        final int action = ev.getActionMasked();
        switch (action) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN: {
                int idx = ev.getActionIndex();
                push(TOUCH_DOWN, ev.getPointerId(idx), ev.getX(idx), ev.getY(idx));
                break;
            }
            case MotionEvent.ACTION_MOVE: {
                for (int i = 0; i < ev.getPointerCount(); i++) {
                    push(TOUCH_MOVE, ev.getPointerId(i), ev.getX(i), ev.getY(i));
                }
                break;
            }
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP: {
                int idx = ev.getActionIndex();
                push(TOUCH_UP, ev.getPointerId(idx), ev.getX(idx), ev.getY(idx));
                break;
            }
            case MotionEvent.ACTION_CANCEL: {
                for (int i = 0; i < ev.getPointerCount(); i++) {
                    push(TOUCH_UP, ev.getPointerId(i), ev.getX(i), ev.getY(i));
                }
                break;
            }
            default:
                break;
        }
        return true;
    }

    private void push(final int action, final int id, final float x, final float y) {
        queueEvent(new Runnable() {
            @Override
            public void run() {
                NativeBridge.nativeTouch(action, id, x, y);
            }
        });
    }

    public void shutdown() {
        queueEvent(new Runnable() {
            @Override
            public void run() {
                NativeBridge.nativeShutdown();
            }
        });
    }
}
