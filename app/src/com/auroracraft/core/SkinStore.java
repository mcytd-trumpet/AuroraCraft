package com.auroracraft.core;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Rect;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.net.URLEncoder;

/**
 * Fetches 64x64 skins from LittleSkin and normalises legacy 64x32 skins.
 *
 * Endpoint: https://littleskin.cn/skin/{name}.png (verified against the live
 * service). The decoded bitmap is cached as filesDir/skin.png and later uploaded
 * to the GL thread by GameView, so the UI never touches a GL texture.
 */
public final class SkinStore {

    private static final String[] ENDPOINTS = {
            "https://littleskin.cn/skin/%s.png",
            "https://littleskin.cn/skin/%s",
    };

    private SkinStore() {
    }

    public static File cacheFile(Context ctx) {
        return new File(ctx.getFilesDir(), "skin.png");
    }

    public static Bitmap loadCached(Context ctx) {
        File f = cacheFile(ctx);
        if (!f.exists()) {
            return null;
        }
        Bitmap b = BitmapFactory.decodeFile(f.getAbsolutePath());
        return b == null ? null : normalize(b);
    }

    /** Downloads and stores the skin, returning the normalised 64x64 bitmap. */
    public static Bitmap fetch(Context ctx, String playerName) throws Exception {
        String encoded = URLEncoder.encode(playerName, "UTF-8");
        Exception last = null;
        for (String pattern : ENDPOINTS) {
            HttpURLConnection conn = null;
            try {
                URL url = new URL(String.format(pattern, encoded));
                conn = (HttpURLConnection) url.openConnection();
                conn.setConnectTimeout(8000);
                conn.setReadTimeout(10000);
                conn.setRequestProperty("User-Agent", "AuroraCraft/0.1 (Android)");
                conn.setInstanceFollowRedirects(true);
                int code = conn.getResponseCode();
                if (code != 200) {
                    last = new Exception("HTTP " + code);
                    continue;
                }
                ByteArrayOutputStream bos = new ByteArrayOutputStream();
                try (InputStream in = conn.getInputStream()) {
                    byte[] buf = new byte[8192];
                    int n;
                    while ((n = in.read(buf)) > 0) {
                        bos.write(buf, 0, n);
                    }
                }
                byte[] data = bos.toByteArray();
                Bitmap raw = BitmapFactory.decodeByteArray(data, 0, data.length);
                if (raw == null) {
                    last = new Exception("解码失败");
                    continue;
                }
                Bitmap normalized = normalize(raw);
                save(ctx, normalized);
                return normalized;
            } catch (Exception e) {
                last = e;
            } finally {
                if (conn != null) {
                    conn.disconnect();
                }
            }
        }
        throw last != null ? last : new Exception("未知错误");
    }

    public static void save(Context ctx, Bitmap bitmap) throws Exception {
        File f = cacheFile(ctx);
        try (FileOutputStream out = new FileOutputStream(f)) {
            bitmap.compress(Bitmap.CompressFormat.PNG, 100, out);
        }
    }

    /**
     * Converts a legacy 64x32 skin to the modern 64x64 layout by mirroring the
     * right arm/leg onto the lower half, which is what the client expects.
     */
    public static Bitmap normalize(Bitmap src) {
        if (src.getWidth() == 64 && src.getHeight() == 64) {
            return src;
        }
        Bitmap out = Bitmap.createBitmap(64, 64, Bitmap.Config.ARGB_8888);
        Canvas c = new Canvas(out);
        c.drawBitmap(src, 0, 0, null);
        if (src.getWidth() >= 64 && src.getHeight() == 32) {
            // right leg (0,16,16,32) -> (16,48); right arm (40,16,56,32) -> (32,48)
            copyFlip(c, src, new Rect(0, 16, 16, 32), 16, 48, false);
            copyFlip(c, src, new Rect(40, 16, 56, 32), 32, 48, true);
        }
        return out;
    }

    private static void copyFlip(Canvas c, Bitmap src, Rect r, int dx, int dy, boolean flip) {
        Bitmap part = Bitmap.createBitmap(src, r.left, r.top, r.width(), r.height());
        android.graphics.Matrix m = new android.graphics.Matrix();
        if (flip) {
            m.preScale(-1f, 1f);
        }
        Bitmap drawn = Bitmap.createBitmap(part, 0, 0, part.getWidth(), part.getHeight(), m, false);
        c.drawBitmap(drawn, dx, dy, null);
    }
}
