package com.auroracraft.core;

import android.content.res.AssetManager;

/**
 * The only bridge between the Android shell and the C engine.
 *
 * Every method maps 1:1 to a JNI export in app/jni/src/engine.c. The frame loop
 * calls exactly one of these per frame (nativeFrame), so there is no per-frame
 * JNI chatter and no object allocation in the hot path.
 */
public final class NativeBridge {

    static {
        System.loadLibrary("aurora");
    }

    private NativeBridge() {
    }

    public static native int nativeInit(AssetManager assets);

    public static native void nativeResize(int width, int height);

    public static native void nativeFrame(float dtSeconds);

    public static native void nativeTouch(int action, int pointerId, float x, float y);

    public static native void nativeSetSkinRgba(int[] argb, int width, int height, boolean slim);

    public static native int nativeLoadSkinFile(String path);

    public static native String nativePing(String host, int port);

    public static native String nativeLogin(String host, int port, String name);

    public static native void nativeSetStatus(String status);

    /** 0 auto, 1 native locked, 2 external GL, 3 software scanline. */
    public static native void nativeSetMode(int mode);

    /** "level|selfcheck|fps|frameMs|pending|downgrades|reason" */
    public static native String nativeRenderReport();

    /** Scans ':' separated dirs for a MobileGlues drop-in. */
    public static native String nativeProbeBackend(String dirs);

    public static native void nativeSetRenderDistance(int distance);

    public static native void nativeSetDayTime(float time);

    public static native void nativeSetTheme(boolean dark);

    public static native void nativeToggleCamera();

    public static native void nativeToggleFly();

    public static native String nativeStats();

    public static native void nativeShutdown();
}
