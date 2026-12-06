package com.auroracraft.launcher.core;

import android.content.Context;
import android.content.SharedPreferences;

public final class Prefs {
    private final SharedPreferences sp;

    public Prefs(Context c) {
        sp = c.getSharedPreferences("auroracraft", Context.MODE_PRIVATE);
    }

    public int memoryMb() { return sp.getInt("memory", 2048); }
    public void memoryMb(int v) { sp.edit().putInt("memory", v).apply(); }

    public int renderDistance() { return sp.getInt("render_distance", 6); }
    public void renderDistance(int v) { sp.edit().putInt("render_distance", v).apply(); }

    public int fpsLimit() { return sp.getInt("fps_limit", 60); }
    public void fpsLimit(int v) { sp.edit().putInt("fps_limit", v).apply(); }

    public boolean vsync() { return sp.getBoolean("vsync", true); }
    public void vsync(boolean v) { sp.edit().putBoolean("vsync", v).apply(); }

    public long seed() { return sp.getLong("seed", 2603L); }
    public void seed(long v) { sp.edit().putLong("seed", v).apply(); }

    public String jdkPath() { return sp.getString("jdk_path", ""); }
    public void jdkPath(String v) { sp.edit().putString("jdk_path", v).apply(); }

    public boolean javaDetected() { return sp.getBoolean("java_detected", false); }
    public void javaDetected(boolean v) { sp.edit().putBoolean("java_detected", v).apply(); }
}
