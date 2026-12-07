package com.auroracraft.core;

import android.content.Context;
import android.content.SharedPreferences;

/** Tiny typed wrapper over SharedPreferences; no third party dependency. */
public final class Prefs {

    public static final int THEME_SYSTEM = 0;

    /** Render engine selection, mirrored by engine_set_mode() on the C side. */
    public static final int RENDER_AUTO = 0;        /* native GLES, adapts */
    public static final int RENDER_NATIVE = 1;      /* native GLES, locked fast */
    public static final int RENDER_MOBILEGLUES = 2; /* external GL drop-in */
    public static final int RENDER_SOFTWARE = 3;    /* cpu scanline */
    public static final int THEME_LIGHT = 1;
    public static final int THEME_DARK = 2;

    private static final String FILE = "aurora";
    private final SharedPreferences sp;

    public Prefs(Context ctx) {
        sp = ctx.getApplicationContext().getSharedPreferences(FILE, Context.MODE_PRIVATE);
    }

    public String host() {
        return sp.getString("host", "mc.hypixel.net");
    }

    public void setHost(String v) {
        sp.edit().putString("host", v).apply();
    }

    public int port() {
        return sp.getInt("port", 25565);
    }

    public void setPort(int v) {
        sp.edit().putInt("port", v).apply();
    }

    public String player() {
        return sp.getString("player", "Aurora");
    }

    public void setPlayer(String v) {
        sp.edit().putString("player", v).apply();
    }

    public int themeMode() {
        return sp.getInt("theme", THEME_SYSTEM);
    }

    public void setThemeMode(int v) {
        sp.edit().putInt("theme", v).apply();
    }

    public int renderDistance() {
        return sp.getInt("render_distance", 4);
    }

    public void setRenderDistance(int v) {
        sp.edit().putInt("render_distance", v).apply();
    }

    public float dayTime() {
        return sp.getFloat("day_time", 0.32f);
    }

    public void setDayTime(float v) {
        sp.edit().putFloat("day_time", v).apply();
    }

    public int renderMode() {
        return sp.getInt("render_mode", RENDER_AUTO);
    }

    public void setRenderMode(int v) {
        sp.edit().putInt("render_mode", v).apply();
    }

    public String skinName() {
        return sp.getString("skin_name", "");
    }

    public void setSkinName(String v) {
        sp.edit().putString("skin_name", v).apply();
    }

    public String skinPath() {
        return sp.getString("skin_path", "");
    }

    public void setSkinPath(String v) {
        sp.edit().putString("skin_path", v).apply();
    }
}
