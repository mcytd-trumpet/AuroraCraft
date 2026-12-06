package com.auroracraft.launcher;

import android.app.Activity;
import android.os.Bundle;
import android.view.View;
import android.widget.Button;
import android.widget.SeekBar;
import android.widget.TextView;

import com.auroracraft.R;
import com.auroracraft.core.Prefs;
import com.auroracraft.ui.ThemeManager;

/** Appearance settings: theme mode and time of day preview. */
public class SettingsActivity extends Activity {

    private Prefs prefs;
    private TextView tvDay;
    private Button bSystem, bLight, bDark;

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

        highlight(prefs.themeMode());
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
    }
}
