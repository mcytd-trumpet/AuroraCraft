package com.auroracraft.launcher.core;

import android.view.Surface;

/** Thin JNI bridge to the Rust core (libauroracraft_core.so). */
public final class NativeBridge {
    static {
        System.loadLibrary("auroracraft_core");
    }

    private NativeBridge() {}

    public static native boolean startGame(Surface surface, String instancePath,
                                           int memMb, int renderDist, long seed,
                                           int width, int height);

    public static native void stopGame();

    public static native boolean isRunning();

    public static native String stats();

    public static native void setMove(float x, float z);

    public static native void addLook(float dx, float dy);

    public static native void setJump(boolean down);

    public static native void setPaused(boolean paused);

    public static native void setMemory(int mb);

    public static native String glVersion();

    public static native int workerCount();

    public static native String coreVersion();
}
