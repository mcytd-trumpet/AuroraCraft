package com.auroracraft.launcher;

import android.app.Activity;
import android.os.Bundle;
import android.view.View;
import android.widget.Button;
import android.widget.SeekBar;
import android.widget.TextView;

import com.auroracraft.R;
import com.auroracraft.core.NativeBridge;
import com.auroracraft.core.Prefs;
import com.auroracraft.ui.ThemeManager;

/** Appearance settings: theme mode and time of day preview. */
public class SettingsActivity extends Activity {

    private Prefs prefs;
    private TextView tvDay;
    private TextView tvRender;
    private Button bSystem, bLight, bDark;
    private Button bAuto, bNative, bMg, bSoft;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        ThemeManager.apply(this);
        super.onCreate(savedInstanceState);
        setContentView(R.layout.activity_settings);
        prefs = new Prefs(this);

        tvDay = findViewById(R.id.tv_day);
        bSystem = findViewById(R.id.btn_theme_system);
        bLight = findViewById(R.id.btn_theme_light);
        bDark = findViewById(R.id.btn_theme_dark);
        tvRender = findViewById(R.id.tv_render_state);
        bAuto = findViewById(R.id.btn_render_auto);
        bNative = findViewById(R.id.btn_render_native);
        bMg = findViewById(R.id.btn_render_mg);
        bSoft = findViewById(R.id.btn_render_software);

        findViewById(R.id.btn_back).setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                finish();
            }
        });

        bSystem.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                setThemeMode(Prefs.THEME_SYSTEM);
            }
        });
        bLight.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                setThemeMode(Prefs.THEME_LIGHT);
            }
        });
        bDark.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                setThemeMode(Prefs.THEME_DARK);
            }
        });

        SeekBar sbDay = findViewById(R.id.sb_day);
        sbDay.setProgress((int) (prefs.dayTime() * 100));
        updateDay(prefs.dayTime());
        sbDay.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onProgressChanged(SeekBar seekBar, int progress, boolean fromUser) {
                float t = progress / 100f;
                prefs.setDayTime(t);
                updateDay(t);
            }

            @Override
            public void onStartTrackingTouch(SeekBar seekBar) {
            }

            @Override
            public void onStopTrackingTouch(SeekBar seekBar) {
            }
        });

        bAuto.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                setRenderMode(Prefs.RENDER_AUTO);
            }
        });
        bNative.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                setRenderMode(Prefs.RENDER_NATIVE);
            }
        });
        bMg.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                setRenderMode(Prefs.RENDER_MOBILEGLUES);
            }
        });
        bSoft.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                setRenderMode(Prefs.RENDER_SOFTWARE);
            }
        });

        highlight(prefs.themeMode());
        highlightRender(prefs.renderMode());
        reportRender();
    }

    private void setRenderMode(int mode) {
        prefs.setRenderMode(mode);
        highlightRender(mode);
        reportRender();
    }

    private void highlightRender(int mode) {
        bAuto.setBackgroundResource(mode == Prefs.RENDER_AUTO
                ? R.drawable.bg_chip_selected : R.drawable.bg_chip);
        bNative.setBackgroundResource(mode == Prefs.RENDER_NATIVE
                ? R.drawable.bg_chip_selected : R.drawable.bg_chip);
        bMg.setBackgroundResource(mode == Prefs.RENDER_MOBILEGLUES
                ? R.drawable.bg_chip_selected : R.drawable.bg_chip);
        bSoft.setBackgroundResource(mode == Prefs.RENDER_SOFTWARE
                ? R.drawable.bg_chip_selected : R.drawable.bg_chip);
        android.util.TypedValue tv = new android.util.TypedValue();
        getTheme().resolveAttribute(R.attr.auroraOnPrimary, tv, true);
        int onPrimary = tv.data;
        getTheme().resolveAttribute(R.attr.auroraOnSurface, tv, true);
        int onSurface = tv.data;
        bAuto.setTextColor(mode == Prefs.RENDER_AUTO ? onPrimary : onSurface);
        bNative.setTextColor(mode == Prefs.RENDER_NATIVE ? onPrimary : onSurface);
        bMg.setTextColor(mode == Prefs.RENDER_MOBILEGLUES ? onPrimary : onSurface);
        bSoft.setTextColor(mode == Prefs.RENDER_SOFTWARE ? onPrimary : onSurface);
    }

    /** Directories a user can drop the MobileGlues libraries into. */
    private String mgDirs() {
        StringBuilder sb = new StringBuilder();
        java.io.File ext = getExternalFilesDir(null);
        if (ext != null) {
            sb.append(new java.io.File(ext, "mg").getAbsolutePath()).append(':');
        }
        sb.append(new java.io.File(getFilesDir(), "mg").getAbsolutePath());
        sb.append(":/sdcard/MG");
        return sb.toString();
    }

    private void reportRender() {
        int mode = prefs.renderMode();
        if (mode == Prefs.RENDER_SOFTWARE) {
            tvRender.setText(getString(R.string.render_state, getString(R.string.render_software),
                    "CPU 逐行光线投射，分辨率自动降采样"));
            return;
        }
        if (mode == Prefs.RENDER_NATIVE) {
            tvRender.setText(getString(R.string.render_state, getString(R.string.render_native),
                    "锁定完整画质，不自动降档"));
            return;
        }
        if (mode == Prefs.RENDER_MOBILEGLUES) {
            String r = NativeBridge.nativeProbeBackend(mgDirs());
            String[] parts = r.split("\\|", -1);
            if (parts.length >= 4 && "found".equals(parts[0])) {
                tvRender.setText(getString(R.string.render_mg_found, parts[3], parts[1]));
            } else {
                String first = mgDirs().split(":")[0];
                tvRender.setText(getString(R.string.render_mg_missing, first));
            }
            return;
        }
        String rep = NativeBridge.nativeRenderReport();
        String[] p = rep.split("\\|", -1);
        String level = p.length > 0 ? p[0] : "auto";
        String detail = p.length > 6 && p[6].length() > 0 ? p[6] : "按帧时间自动选择档位";
        tvRender.setText(getString(R.string.render_state, level, detail));
    }

    private void setThemeMode(int mode) {
        prefs.setThemeMode(mode);
        highlight(mode);
        recreate();
    }

    private void highlight(int mode) {
        bSystem.setBackgroundResource(mode == Prefs.THEME_SYSTEM
                ? R.drawable.bg_chip_selected : R.drawable.bg_chip);
        bLight.setBackgroundResource(mode == Prefs.THEME_LIGHT
                ? R.drawable.bg_chip_selected : R.drawable.bg_chip);
        bDark.setBackgroundResource(mode == Prefs.THEME_DARK
                ? R.drawable.bg_chip_selected : R.drawable.bg_chip);
        android.util.TypedValue tv = new android.util.TypedValue();
        getTheme().resolveAttribute(R.attr.auroraOnPrimary, tv, true);
        int onPrimary = tv.data;
        getTheme().resolveAttribute(R.attr.auroraOnSurface, tv, true);
        int onSurface = tv.data;
        bSystem.setTextColor(mode == Prefs.THEME_SYSTEM ? onPrimary : onSurface);
        bLight.setTextColor(mode == Prefs.THEME_LIGHT ? onPrimary : onSurface);
        bDark.setTextColor(mode == Prefs.THEME_DARK ? onPrimary : onSurface);
    }

    private void updateDay(float t) {
        // 0.0 = midnight, 0.25 = sunrise, 0.5 = noon, 0.75 = sunset
        int hours = (int) ((t * 24f + 6f) % 24f);
        int minutes = (int) (((t * 24f + 6f) % 1f) * 60f);
        tvDay.setText(String.format("%02d:%02d", hours, minutes));
    }

    @Override
    protected void onResume() {
        super.onResume();
        highlight(prefs.themeMode());
        highlightRender(prefs.renderMode());
        reportRender();
    }
}
