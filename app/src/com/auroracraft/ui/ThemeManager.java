package com.auroracraft.ui;

import android.app.Activity;
import android.content.Context;
import android.content.res.Configuration;

import com.auroracraft.R;
import com.auroracraft.core.Prefs;

/** Resolves and applies the Aurora light/dark theme (same palette as ShizukuPlus). */
public final class ThemeManager {

    private ThemeManager() {
    }

    public static boolean isDark(Context ctx) {
        int mode = new Prefs(ctx).themeMode();
        if (mode == Prefs.THEME_DARK) {
            return true;
        }
        if (mode == Prefs.THEME_LIGHT) {
            return false;
        }
        int night = ctx.getResources().getConfiguration().uiMode & Configuration.UI_MODE_NIGHT_MASK;
        return night == Configuration.UI_MODE_NIGHT_YES;
    }

    public static void apply(Activity activity) {
        activity.setTheme(isDark(activity) ? R.style.Theme_Aurora_Dark : R.style.Theme_Aurora_Light);
    }
}
