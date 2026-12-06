package com.auroracraft.launcher.ui;

import android.content.Context;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.util.TypedValue;
import android.widget.TextView;

/** Small design system shared by every screen. */
public final class Theme {
    public static final int BG = 0xFF0A0C10;
    public static final int SURFACE = 0xFF13171F;
    public static final int SURFACE_2 = 0xFF1A1F29;
    public static final int STROKE = 0xFF252B37;
    public static final int TEXT = 0xFFF3F6FB;
    public static final int MUTED = 0xFF8B93A5;
    public static final int ACCENT = 0xFF4ADE80;
    public static final int ACCENT_2 = 0xFF22D3EE;
    public static final int WARN = 0xFFFFB454;
    public static final int DANGER = 0xFFFF6B6B;

    private Theme() {}

    public static float dpf(Context c, float v) {
        return TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v,
                c.getResources().getDisplayMetrics());
    }

    public static int dp(Context c, float v) {
        return Math.round(dpf(c, v));
    }

    public static GradientDrawable round(Context c, int color, float radiusDp) {
        GradientDrawable d = new GradientDrawable();
        d.setColor(color);
        d.setCornerRadius(dpf(c, radiusDp));
        return d;
    }

    public static GradientDrawable stroke(Context c, int fill, int stroke, float radiusDp, float widthDp) {
        GradientDrawable d = round(c, fill, radiusDp);
        d.setStroke(Math.max(1, dp(c, widthDp)), stroke);
        return d;
    }

    public static GradientDrawable gradient(Context c, int a, int b, float radiusDp, boolean horizontal) {
        GradientDrawable d = new GradientDrawable(
                horizontal ? GradientDrawable.Orientation.LEFT_RIGHT : GradientDrawable.Orientation.TOP_BOTTOM,
                new int[]{a, b});
        d.setCornerRadius(dpf(c, radiusDp));
        return d;
    }

    public static Typeface sans(boolean bold) {
        return Typeface.create(bold ? "sans-serif-medium" : "sans-serif", Typeface.NORMAL);
    }

    public static TextView label(Context c, CharSequence text, float sp, int color, boolean bold) {
        TextView t = new TextView(c);
        t.setText(text);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, sp);
        t.setTextColor(color);
        t.setTypeface(sans(bold));
        t.setIncludeFontPadding(false);
        return t;
    }

    public static int alpha(int color, float a) {
        return Color.argb(Math.round(255 * a), Color.red(color), Color.green(color), Color.blue(color));
    }

    public static int mix(int a, int b, float t) {
        return Color.rgb(
                (int) (Color.red(a) + (Color.red(b) - Color.red(a)) * t),
                (int) (Color.green(a) + (Color.green(b) - Color.green(a)) * t),
                (int) (Color.blue(a) + (Color.blue(b) - Color.blue(a)) * t));
    }
}
