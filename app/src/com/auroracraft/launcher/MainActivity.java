package com.auroracraft.launcher;

import android.app.Activity;
import android.content.Intent;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Build;
import android.os.Bundle;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

import com.auroracraft.launcher.core.ModManager;
import com.auroracraft.launcher.core.NativeBridge;
import com.auroracraft.launcher.core.Prefs;
import com.auroracraft.launcher.ui.Theme;
import com.auroracraft.launcher.ui.Widgets;

import java.io.File;
import java.util.List;

/**
 * Launcher shell modelled on ZalithLauncher2's home: a 7:3 split between the
 * version card area and a docked action panel (skin / account / version / play).
 */
public class MainActivity extends Activity {
    private Prefs prefs;
    private FrameLayout content;
    private LinearLayout topBar;
    private TextView barTitle, barSub;
    private FrameLayout backSlot;
    private final View[] screens = new View[3];
    private int current = 0;

    private TextView coresValue, memValue, rdValue, javaStatus, instancePath;
    private LinearLayout modsContainer;
    private Widgets.Slider memSlider, rdSlider, fpsSlider;
    private Widgets.Toggle vsyncToggle;

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        prefs = new Prefs(this);
        ModManager.ensureInstance(this);
        getWindow().setStatusBarColor(Theme.BG);
        getWindow().setNavigationBarColor(Theme.BG);

        FrameLayout root = new FrameLayout(this);
        root.addView(new Widgets.Bg(this), new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        LinearLayout shell = new LinearLayout(this);
        shell.setOrientation(LinearLayout.VERTICAL);
        shell.addView(buildTopBar(), new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, Theme.dp(this, 64)));
        content = new FrameLayout(this);
        shell.addView(content, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));

        root.addView(shell, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        setContentView(root);
        show(0, false);
    }

    @Override
    protected void onResume() {
        super.onResume();
        refreshHomeStats();
    }

    // ------------------------------------------------------------------ top bar
    private View buildTopBar() {
        topBar = new LinearLayout(this);
        topBar.setOrientation(LinearLayout.HORIZONTAL);
        topBar.setGravity(Gravity.CENTER_VERTICAL);
        topBar.setPadding(Theme.dp(this, 18), Theme.dp(this, 10),
                Theme.dp(this, 14), 0);

        backSlot = new FrameLayout(this);
        Widgets.Icon back = new Widgets.Icon(this).type(Widgets.Icon.BACK).color(Theme.TEXT);
        backSlot.addView(back, new FrameLayout.LayoutParams(Theme.dp(this, 20),
                Theme.dp(this, 20), Gravity.CENTER));
        backSlot.setOnClickListener(v -> show(0, true));
        backSlot.setBackground(Theme.round(this, 0x14FFFFFF, 20));
        LinearLayout.LayoutParams blp = new LinearLayout.LayoutParams(Theme.dp(this, 38),
                Theme.dp(this, 38));
        blp.rightMargin = Theme.dp(this, 12);
        topBar.addView(backSlot, blp);

        Widgets.Icon logo = new Widgets.Icon(this).type(Widgets.Icon.BLOCK);
        LinearLayout.LayoutParams llp = new LinearLayout.LayoutParams(Theme.dp(this, 30),
                Theme.dp(this, 30));
        llp.rightMargin = Theme.dp(this, 10);
        topBar.addView(logo, llp);

        LinearLayout titles = new LinearLayout(this);
        titles.setOrientation(LinearLayout.VERTICAL);
        barTitle = Theme.label(this, "AuroraCraft", 17, Theme.TEXT, true);
        barSub = Theme.label(this, "Minecraft 26.3 · Fabric", 9, Theme.MUTED, false);
        titles.addView(barTitle);
        titles.addView(barSub);
        topBar.addView(titles, new LinearLayout.LayoutParams(0,
                ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        topBar.addView(iconButton(Widgets.Icon.MODS, () -> show(1, true), 0));
        topBar.addView(iconButton(Widgets.Icon.SETTINGS, () -> show(2, true), Theme.dp(this, 8)));
        return topBar;
    }

    private android.graphics.drawable.Drawable selectable() {
        android.util.TypedValue tv = new android.util.TypedValue();
        getTheme().resolveAttribute(android.R.attr.selectableItemBackground, tv, true);
        return getDrawable(tv.resourceId);
    }

    private View iconButton(int icon, Runnable action, int leftMargin) {
        FrameLayout box = new FrameLayout(this);
        box.setBackground(Theme.round(this, 0x12FFFFFF, 20));
        box.setClickable(true);
        box.setForeground(selectable());
        Widgets.Icon ic = new Widgets.Icon(this).type(icon).color(Theme.TEXT);
        box.addView(ic, new FrameLayout.LayoutParams(Theme.dp(this, 20),
                Theme.dp(this, 20), Gravity.CENTER));
        box.setOnClickListener(v -> action.run());
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(Theme.dp(this, 40),
                Theme.dp(this, 40));
        lp.leftMargin = leftMargin;
        box.setLayoutParams(lp);
        return box;
    }

    // --------------------------------------------------------------- screens
    private void show(int index, boolean animate) {
        current = index;
        boolean home = index == 0;
        backSlot.setVisibility(home ? View.GONE : View.VISIBLE);
        if (home) {
            barTitle.setText("AuroraCraft");
            barSub.setText("Minecraft 26.3 · Fabric");
        } else if (index == 1) {
            barTitle.setText("模组");
            barSub.setText("Fabric 元数据兼容层");
        } else {
            barTitle.setText("设置");
            barSub.setText("性能、渲染与运行时");
        }
        if (screens[index] == null) screens[index] = buildScreen(index);
        content.removeAllViews();
        View v = screens[index];
        content.addView(v, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        if (animate) {
            v.setAlpha(0f);
            v.setTranslationY(Theme.dpf(this, 14));
            v.animate().alpha(1f).translationY(0f).setDuration(240).start();
        }
        if (index == 0) refreshHomeStats();
        if (index == 2) refreshSettings();
    }

    private View buildScreen(int index) {
        switch (index) {
            case 1: return buildMods();
            case 2: return buildSettings();
            default: return buildHome();
        }
    }

    private ScrollView scroll(LinearLayout col) {
        ScrollView sv = new ScrollView(this);
        sv.setFillViewport(true);
        sv.setClipToPadding(false);
        sv.addView(col, new ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        return sv;
    }

    private LinearLayout column() {
        LinearLayout col = new LinearLayout(this);
        col.setOrientation(LinearLayout.VERTICAL);
        col.setPadding(Theme.dp(this, 18), Theme.dp(this, 8),
                Theme.dp(this, 18), Theme.dp(this, 24));
        return col;
    }

    private TextView section(String text) {
        TextView t = Theme.label(this, text, 10, Theme.MUTED, true);
        t.setLetterSpacing(0.16f);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.topMargin = Theme.dp(this, 20);
        lp.bottomMargin = Theme.dp(this, 8);
        t.setLayoutParams(lp);
        return t;
    }

    // ------------------------------------------------------------------- home
    private View buildHome() {
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setPadding(Theme.dp(this, 18), Theme.dp(this, 6),
                Theme.dp(this, 14), Theme.dp(this, 18));

        // -------- content area (7) --------
        LinearLayout left = new LinearLayout(this);
        left.setOrientation(LinearLayout.VERTICAL);
        row.addView(left, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 7f));

        LinearLayout head = new LinearLayout(this);
        head.setOrientation(LinearLayout.HORIZONTAL);
        head.setGravity(Gravity.CENTER_VERTICAL);
        TextView t = Theme.label(this, "版本", 13, Theme.TEXT, true);
        head.addView(t);
        View sp = new View(this);
        head.addView(sp, new LinearLayout.LayoutParams(0, 1, 1f));
        head.addView(Widgets.chip(this, "26.3 · FABRIC", Theme.ACCENT));
        left.addView(head);

        left.addView(versionCard());

        LinearLayout add = new LinearLayout(this);
        add.setOrientation(LinearLayout.HORIZONTAL);
        add.setGravity(Gravity.CENTER);
        add.setBackground(Theme.stroke(this, 0x0DFFFFFF, 0x2AFFFFFF, 18, 1));
        add.setClickable(true);
        add.setForeground(selectable());
        Widgets.Icon plus = new Widgets.Icon(this).type(Widgets.Icon.PLUS).color(Theme.MUTED);
        add.addView(plus, new LinearLayout.LayoutParams(Theme.dp(this, 16), Theme.dp(this, 16)));
        TextView addText = Theme.label(this, "新建实例", 12, Theme.MUTED, false);
        LinearLayout.LayoutParams atl = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        atl.leftMargin = Theme.dp(this, 8);
        add.addView(addText, atl);
        add.setOnClickListener(v -> Toast.makeText(this, "当前版本已就绪：26.3-fabric", Toast.LENGTH_SHORT).show());
        LinearLayout.LayoutParams alp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, Theme.dp(this, 54));
        alp.topMargin = Theme.dp(this, 10);
        left.addView(add, alp);

        // thin stats strip
        LinearLayout stats = new LinearLayout(this);
        stats.setOrientation(LinearLayout.HORIZONTAL);
        stats.setGravity(Gravity.CENTER_VERTICAL);
        stats.setPadding(0, Theme.dp(this, 16), 0, 0);
        coresValue = miniStat(stats, Widgets.Icon.CPU, String.valueOf(
                Runtime.getRuntime().availableProcessors()));
        memValue = miniStat(stats, Widgets.Icon.MEM, prefs.memoryMb() + "");
        rdValue = miniStat(stats, Widgets.Icon.WORLD, prefs.renderDistance() + "");
        left.addView(stats);

        TextView logTitle = section("运行状态");
        left.addView(logTitle);
        Widgets.Card logCard = new Widgets.Card(this, 16, 0xCC0B0E13, 0xFF1E2530);
        logCard.setPadding(Theme.dp(this, 12), Theme.dp(this, 10),
                Theme.dp(this, 12), Theme.dp(this, 10));
        LinearLayout logs = new LinearLayout(this);
        logs.setOrientation(LinearLayout.VERTICAL);
        logCard.addView(logs);
        String[] lines = {
                "[core] 0.1.0 · " + (Build.SUPPORTED_ABIS.length > 0 ? Build.SUPPORTED_ABIS[0] : "arm64"),
                "[gfx ] EGL + OpenGL ES 3.2",
                "[mods] " + ModManager.scan(this).size() + " 个 Fabric 模组",
                "[java] JDK 25 " + (prefs.javaDetected() ? "已找到" : "未安装（原生内核无需 JVM）")
        };
        for (String line : lines) {
            TextView lt = Theme.label(this, line, 9.5f, 0xFF8FA0B5, false);
            lt.setTypeface(Typeface.MONOSPACE);
            lt.setPadding(0, Theme.dp(this, 2), 0, Theme.dp(this, 2));
            logs.addView(lt);
        }
        left.addView(logCard);

        // -------- action panel (3) --------
        row.addView(buildActionPanel(), new LinearLayout.LayoutParams(0,
                ViewGroup.LayoutParams.MATCH_PARENT, 3f));
        return row;
    }

    private View versionCard() {
        FrameLayout card = new FrameLayout(this);
        GradientDrawable bg = new GradientDrawable(GradientDrawable.Orientation.TL_BR,
                new int[]{0xFF1B3B31, 0xFF122437, 0xFF121722});
        bg.setCornerRadius(Theme.dpf(this, 22));
        bg.setStroke(Theme.dp(this, 1), 0xFF2E423D);
        card.setBackground(bg);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, Theme.dp(this, 158));
        lp.topMargin = Theme.dp(this, 10);
        card.setLayoutParams(lp);

        TextView big = Theme.label(this, "26.3", 66, 0xFFFFFFFF, true);
        big.setAlpha(0.07f);
        FrameLayout.LayoutParams blp = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT,
                Gravity.RIGHT | Gravity.CENTER_VERTICAL);
        blp.rightMargin = Theme.dp(this, 10);
        card.addView(big, blp);

        LinearLayout inner = new LinearLayout(this);
        inner.setOrientation(LinearLayout.VERTICAL);
        inner.setPadding(Theme.dp(this, 16), Theme.dp(this, 14),
                Theme.dp(this, 16), Theme.dp(this, 14));
        card.addView(inner);
        Widgets.Icon cube = new Widgets.Icon(this).type(Widgets.Icon.BLOCK);
        inner.addView(cube, new LinearLayout.LayoutParams(Theme.dp(this, 26), Theme.dp(this, 26)));
        View flex = new View(this);
        inner.addView(flex, new LinearLayout.LayoutParams(1, 0, 1f));
        inner.addView(Theme.label(this, "Minecraft 26.3", 16, Theme.TEXT, true));
        inner.addView(Theme.label(this, "Fabric · 原生 Rust 内核", 9.5f, 0xFFA7B6C6, false));
        return card;
    }

    private TextView miniStat(LinearLayout parent, int icon, String value) {
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.HORIZONTAL);
        box.setGravity(Gravity.CENTER_VERTICAL);
        Widgets.Icon ic = new Widgets.Icon(this).type(icon).color(Theme.ACCENT_2);
        box.addView(ic, new LinearLayout.LayoutParams(Theme.dp(this, 14), Theme.dp(this, 14)));
        TextView v = Theme.label(this, value, 12, Theme.TEXT, true);
        LinearLayout.LayoutParams vlp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        vlp.leftMargin = Theme.dp(this, 6);
        box.addView(v, vlp);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0,
                ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        parent.addView(box, lp);
        return v;
    }

    private View buildActionPanel() {
        Widgets.Card panel = new Widgets.Card(this, 22, 0xCC12161E, 0xFF2A3140);
        panel.setPadding(Theme.dp(this, 10), Theme.dp(this, 10),
                Theme.dp(this, 10), Theme.dp(this, 10));

        LinearLayout col = new LinearLayout(this);
        col.setOrientation(LinearLayout.VERTICAL);
        panel.addView(col, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        SkinView skin = new SkinView(this);
        col.addView(skin, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));

        LinearLayout acc = new LinearLayout(this);
        acc.setOrientation(LinearLayout.HORIZONTAL);
        acc.setGravity(Gravity.CENTER_VERTICAL);
        acc.setPadding(0, Theme.dp(this, 8), 0, 0);
        SkinView mini = new SkinView(this);
        acc.addView(mini, new LinearLayout.LayoutParams(Theme.dp(this, 26), Theme.dp(this, 26)));
        LinearLayout accText = new LinearLayout(this);
        accText.setOrientation(LinearLayout.VERTICAL);
        accText.addView(Theme.label(this, "本地账号", 10, Theme.TEXT, true));
        accText.addView(Theme.label(this, "离线", 8.5f, Theme.MUTED, false));
        LinearLayout.LayoutParams atl = new LinearLayout.LayoutParams(0,
                ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        atl.leftMargin = Theme.dp(this, 7);
        acc.addView(accText, atl);
        col.addView(acc);

        LinearLayout ver = new LinearLayout(this);
        ver.setOrientation(LinearLayout.HORIZONTAL);
        ver.setGravity(Gravity.CENTER_VERTICAL);
        ver.setPadding(0, Theme.dp(this, 10), 0, Theme.dp(this, 8));
        Widgets.Icon vIcon = new Widgets.Icon(this).type(Widgets.Icon.BLOCK);
        ver.addView(vIcon, new LinearLayout.LayoutParams(Theme.dp(this, 18), Theme.dp(this, 18)));
        LinearLayout vt = new LinearLayout(this);
        vt.setOrientation(LinearLayout.VERTICAL);
        vt.addView(Theme.label(this, "26.3", 11, Theme.TEXT, true));
        vt.addView(Theme.label(this, "Fabric", 8, Theme.MUTED, false));
        LinearLayout.LayoutParams vtl = new LinearLayout.LayoutParams(0,
                ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        vtl.leftMargin = Theme.dp(this, 6);
        ver.addView(vt, vtl);
        col.addView(ver);

        Widgets.PrimaryButton launch = new Widgets.PrimaryButton(this);
        launch.setText("启动");
        launch.onClick(this::launchGame);
        LinearLayout.LayoutParams llp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, Theme.dp(this, 46));
        col.addView(launch, llp);
        return panel;
    }

    /** Pixel-art player bust used by the docked action panel. */
    private static class SkinView extends View {
        private final Paint p = new Paint();
        private final Path clip = new Path();
        private final RectF r = new RectF();
        private final Paint bg = new Paint(Paint.ANTI_ALIAS_FLAG);

        SkinView(android.content.Context c) {
            super(c);
            p.setFilterBitmap(false);
        }

        @Override
        protected void onDraw(Canvas canvas) {
            float w = getWidth(), h = getHeight();
            bg.setShader(new android.graphics.LinearGradient(0, 0, w, h,
                    new int[]{0x334ADE80, 0x2222D3EE}, null, android.graphics.Shader.TileMode.CLAMP));
            r.set(0, 0, w, h);
            clip.reset();
            clip.addRoundRect(r, Theme.dpf(getContext(), 14), Theme.dpf(getContext(), 14), Path.Direction.CW);
            canvas.drawRoundRect(r, Theme.dpf(getContext(), 14), Theme.dpf(getContext(), 14), bg);
            canvas.save();
            canvas.clipPath(clip);

            float size = Math.min(w * 0.72f, h * 0.78f);
            float cell = size / 8f;
            float ox = (w - size) / 2f;
            float oy = (h - size) / 2f + cell * 0.2f;

            // hair
            int hair = 0xFF4A2F1D;
            int skinC = 0xFFE0AC69;
            int dark = 0xFFC68B4E;
            int eye = 0xFF3B6EA5;
            int shirt = 0xFF2F9E6B;
            for (int y = 0; y < 8; y++) {
                for (int x = 0; x < 8; x++) {
                    int c;
                    if (y == 0) c = hair;
                    else if (y == 1 && (x < 2 || x > 5)) c = hair;
                    else if (y >= 5 && y <= 6 && x >= 2 && x <= 5) c = eye;
                    else if (y == 7 && x >= 2 && x <= 5) c = dark;
                    else c = skinC;
                    if (x == 0 || x == 7) c = dark;
                    p.setColor(c);
                    canvas.drawRect(ox + x * cell, oy + y * cell,
                            ox + (x + 1) * cell + 0.5f, oy + (y + 1) * cell + 0.5f, p);
                }
            }
            // shoulders
            p.setColor(shirt);
            canvas.drawRect(ox - cell * 0.5f, oy + size, ox + size + cell * 0.5f,
                    Math.min(h - Theme.dpf(getContext(), 2), oy + size + cell), p);
            // soft shadow under the head
            p.setColor(0x33000000);
            canvas.drawRect(ox, oy + size, ox + size, oy + size + cell * 0.25f, p);
            canvas.restore();
        }
    }

    private void refreshHomeStats() {
        if (coresValue != null) coresValue.setText(String.valueOf(
                Runtime.getRuntime().availableProcessors()));
        if (memValue != null) memValue.setText(String.valueOf(prefs.memoryMb()));
        if (rdValue != null) rdValue.setText(String.valueOf(prefs.renderDistance()));
    }

    private void launchGame() {
        if (NativeBridge.isRunning()) NativeBridge.stopGame();
        Intent i = new Intent(this, GameActivity.class);
        i.putExtra("mem", prefs.memoryMb());
        i.putExtra("rd", prefs.renderDistance());
        i.putExtra("seed", prefs.seed());
        startActivity(i);
        overridePendingTransition(android.R.anim.fade_in, android.R.anim.fade_out);
    }

    // ------------------------------------------------------------------- mods
    private View buildMods() {
        LinearLayout col = column();
        LinearLayout header = new LinearLayout(this);
        header.setOrientation(LinearLayout.HORIZONTAL);
        header.setGravity(Gravity.CENTER_VERTICAL);
        header.addView(Theme.label(this, "已安装模组", 18, Theme.TEXT, true),
                new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        TextView scan = Widgets.chip(this, "扫描", Theme.ACCENT);
        scan.setPadding(Theme.dp(this, 16), Theme.dp(this, 8), Theme.dp(this, 16), Theme.dp(this, 8));
        scan.setOnClickListener(v -> scanMods());
        header.addView(scan);
        col.addView(header);

        Widgets.Card info = new Widgets.Card(this, 16, 0xCC1A2029, 0xFF2A3240);
        info.setPadding(Theme.dp(this, 14), Theme.dp(this, 14),
                Theme.dp(this, 14), Theme.dp(this, 14));
        LinearLayout ir = new LinearLayout(this);
        ir.setOrientation(LinearLayout.HORIZONTAL);
        Widgets.Icon ic = new Widgets.Icon(this).type(Widgets.Icon.MODS).color(Theme.WARN);
        ir.addView(ic, new LinearLayout.LayoutParams(Theme.dp(this, 22), Theme.dp(this, 22)));
        TextView note = Theme.label(this,
                "读取 fabric.mod.json、解析依赖并校验 26.3 兼容性。\n"
                        + "执行 Java 字节码仍需 JVM：当前版本提供元数据兼容与原生扩展 API，"
                        + "不会伪装成能直接跑 Java 模组。",
                10.5f, 0xFFB4BECD, false);
        note.setLineSpacing(Theme.dpf(this, 3), 1f);
        LinearLayout.LayoutParams nlp = new LinearLayout.LayoutParams(0,
                ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        nlp.leftMargin = Theme.dp(this, 10);
        ir.addView(note, nlp);
        info.addView(ir);
        LinearLayout.LayoutParams ilp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        ilp.topMargin = Theme.dp(this, 14);
        col.addView(info, ilp);

        modsContainer = new LinearLayout(this);
        modsContainer.setOrientation(LinearLayout.VERTICAL);
        LinearLayout.LayoutParams mlp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        mlp.topMargin = Theme.dp(this, 12);
        col.addView(modsContainer, mlp);
        renderMods(ModManager.scan(this));
        return scroll(col);
    }

    private void scanMods() {
        Toast.makeText(this, "正在扫描 mods 目录…", Toast.LENGTH_SHORT).show();
        new Thread(() -> {
            final List<ModManager.Mod> mods = ModManager.scan(MainActivity.this);
            runOnUiThread(() -> {
                renderMods(mods);
                Toast.makeText(MainActivity.this, "找到 " + mods.size() + " 个 Fabric 模组",
                        Toast.LENGTH_SHORT).show();
            });
        }).start();
    }

    private void renderMods(List<ModManager.Mod> mods) {
        if (modsContainer == null) return;
        modsContainer.removeAllViews();
        if (mods.isEmpty()) {
            Widgets.Card empty = new Widgets.Card(this, 18, 0x99131820, 0xFF2A3240);
            empty.setPadding(Theme.dp(this, 18), Theme.dp(this, 26),
                    Theme.dp(this, 18), Theme.dp(this, 26));
            LinearLayout ec = new LinearLayout(this);
            ec.setOrientation(LinearLayout.VERTICAL);
            ec.setGravity(Gravity.CENTER);
            Widgets.Icon ic = new Widgets.Icon(this).type(Widgets.Icon.FOLDER).color(0xFF5C6878);
            ec.addView(ic, new LinearLayout.LayoutParams(Theme.dp(this, 34), Theme.dp(this, 34)));
            TextView t = Theme.label(this, "还没有模组", 13, Theme.TEXT, true);
            t.setGravity(Gravity.CENTER);
            t.setPadding(0, Theme.dp(this, 10), 0, 0);
            ec.addView(t);
            TextView p = Theme.label(this, ModManager.modsDir(this).getAbsolutePath(),
                    9.5f, Theme.MUTED, false);
            p.setGravity(Gravity.CENTER);
            p.setPadding(0, Theme.dp(this, 6), 0, 0);
            ec.addView(p);
            empty.addView(ec);
            modsContainer.addView(empty);
            return;
        }
        for (ModManager.Mod m : mods) {
            Widgets.Card card = new Widgets.Card(this, 15, 0xCC171C25, 0xFF232A36);
            card.setPadding(Theme.dp(this, 14), Theme.dp(this, 12),
                    Theme.dp(this, 14), Theme.dp(this, 12));
            LinearLayout row = new LinearLayout(this);
            row.setOrientation(LinearLayout.HORIZONTAL);
            row.setGravity(Gravity.CENTER_VERTICAL);
            LinearLayout info = new LinearLayout(this);
            info.setOrientation(LinearLayout.VERTICAL);
            LinearLayout nameRow = new LinearLayout(this);
            nameRow.setOrientation(LinearLayout.HORIZONTAL);
            nameRow.setGravity(Gravity.CENTER_VERTICAL);
            nameRow.addView(Theme.label(this, m.name, 14, Theme.TEXT, true));
            TextView ver = Widgets.chip(this, "v" + m.version, Theme.ACCENT_2);
            LinearLayout.LayoutParams vlp = new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            vlp.leftMargin = Theme.dp(this, 8);
            nameRow.addView(ver, vlp);
            info.addView(nameRow);
            info.addView(Theme.label(this, m.id + " · fabric", 10, Theme.MUTED, false));
            if (m.minecraft != null && !m.minecraft.isEmpty()) {
                info.addView(Theme.label(this, "depends minecraft " + m.minecraft, 9.5f,
                        0xFF6E7A8C, false));
            }
            row.addView(info, new LinearLayout.LayoutParams(0,
                    ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
            row.addView(Widgets.chip(this, "已载入", Theme.ACCENT));
            card.addView(row);
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            lp.bottomMargin = Theme.dp(this, 8);
            modsContainer.addView(card, lp);
        }
    }

    // --------------------------------------------------------------- settings
    private View buildSettings() {
        LinearLayout col = column();
        col.addView(Theme.label(this, "性能", 11, Theme.MUTED, true));

        Widgets.Card perf = new Widgets.Card(this);
        perf.setPadding(Theme.dp(this, 16), Theme.dp(this, 6),
                Theme.dp(this, 16), Theme.dp(this, 6));
        LinearLayout pf = new LinearLayout(this);
        pf.setOrientation(LinearLayout.VERTICAL);

        pf.addView(Theme.label(this, "内存分配", 13, Theme.TEXT, true));
        memSlider = new Widgets.Slider(this, 512, 8192, 256, prefs.memoryMb());
        memSlider.suffix(" MB");
        memSlider.onChange((v, user) -> {
            prefs.memoryMb(v);
            if (user && NativeBridge.isRunning()) NativeBridge.setMemory(v);
            refreshHomeStats();
        });
        pf.addView(memSlider);

        pf.addView(Widgets.divider(this));
        pf.addView(Theme.label(this, "渲染距离", 13, Theme.TEXT, true));
        rdSlider = new Widgets.Slider(this, 2, 12, 1, prefs.renderDistance());
        rdSlider.suffix(" 区块");
        rdSlider.onChange((v, user) -> { prefs.renderDistance(v); refreshHomeStats(); });
        pf.addView(rdSlider);

        pf.addView(Widgets.divider(this));
        pf.addView(Theme.label(this, "帧率上限", 13, Theme.TEXT, true));
        fpsSlider = new Widgets.Slider(this, 30, 120, 30, prefs.fpsLimit());
        fpsSlider.suffix(" FPS");
        fpsSlider.onChange((v, user) -> prefs.fpsLimit(v));
        pf.addView(fpsSlider);
        perf.addView(pf);
        col.addView(perf);

        col.addView(section("渲染"));
        Widgets.Card render = new Widgets.Card(this);
        render.setPadding(Theme.dp(this, 16), Theme.dp(this, 14),
                Theme.dp(this, 16), Theme.dp(this, 14));
        LinearLayout rr = new LinearLayout(this);
        rr.setOrientation(LinearLayout.HORIZONTAL);
        rr.setGravity(Gravity.CENTER_VERTICAL);
        LinearLayout rt = new LinearLayout(this);
        rt.setOrientation(LinearLayout.VERTICAL);
        rt.addView(Theme.label(this, "垂直同步", 13, Theme.TEXT, true));
        rt.addView(Theme.label(this, "跟随屏幕刷新，减少撕裂", 10, Theme.MUTED, false));
        rr.addView(rt, new LinearLayout.LayoutParams(0,
                ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        vsyncToggle = new Widgets.Toggle(this, prefs.vsync());
        vsyncToggle.onChange(prefs::vsync);
        rr.addView(vsyncToggle);
        render.addView(rr);
        render.addView(Widgets.divider(this));
        addInfoRow(render, "图形后端", "OpenGL ES 3.2 · EGL");
        addInfoRow(render, "着色器", "GLSL ES 320 · 程序化贴图");
        col.addView(render);

        col.addView(section("Java 运行时"));
        Widgets.Card java = new Widgets.Card(this);
        java.setPadding(Theme.dp(this, 16), Theme.dp(this, 14),
                Theme.dp(this, 16), Theme.dp(this, 14));
        LinearLayout jr = new LinearLayout(this);
        jr.setOrientation(LinearLayout.HORIZONTAL);
        jr.setGravity(Gravity.CENTER_VERTICAL);
        Widgets.Icon ji = new Widgets.Icon(this).type(Widgets.Icon.JAVA).color(Theme.WARN);
        jr.addView(ji, new LinearLayout.LayoutParams(Theme.dp(this, 26), Theme.dp(this, 26)));
        LinearLayout jt = new LinearLayout(this);
        jt.setOrientation(LinearLayout.VERTICAL);
        jt.addView(Theme.label(this, "JDK 25 · 64-bit", 13, Theme.TEXT, true));
        jt.addView(Theme.label(this, "Minecraft 26.3 Fabric 的最低要求", 10, Theme.MUTED, false));
        LinearLayout.LayoutParams jlp = new LinearLayout.LayoutParams(0,
                ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        jlp.leftMargin = Theme.dp(this, 12);
        jr.addView(jt, jlp);
        javaStatus = Widgets.chip(this, "未检测到", Theme.DANGER);
        jr.addView(javaStatus);
        java.addView(jr);

        TextView scanJava = Widgets.chip(this, "扫描 JDK", Theme.ACCENT_2);
        scanJava.setPadding(Theme.dp(this, 14), Theme.dp(this, 7),
                Theme.dp(this, 14), Theme.dp(this, 7));
        LinearLayout.LayoutParams sjp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        sjp.topMargin = Theme.dp(this, 12);
        scanJava.setOnClickListener(v -> scanJava());
        java.addView(scanJava, sjp);
        TextView jnote = Theme.label(this,
                "注意：AuroraCraft 的渲染/世界内核是原生 Rust，不需要 JVM。"
                        + "JDK 仅用于可选的 Java 模组桥接与外部实例，必须为 64 位 JDK 25。",
                9.5f, 0xFF7D889A, false);
        jnote.setLineSpacing(Theme.dpf(this, 2.5f), 1f);
        LinearLayout.LayoutParams jnl = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        jnl.topMargin = Theme.dp(this, 10);
        java.addView(jnote, jnl);
        col.addView(java);

        col.addView(section("实例"));
        Widgets.Card inst = new Widgets.Card(this);
        inst.setPadding(Theme.dp(this, 16), Theme.dp(this, 14),
                Theme.dp(this, 16), Theme.dp(this, 14));
        addInfoRow(inst, "版本", "26.3-fabric");
        instancePath = addInfoRow(inst, "目录", ModManager.instanceDir(this).getAbsolutePath());
        col.addView(inst);

        col.addView(section("关于"));
        Widgets.Card about = new Widgets.Card(this);
        about.setPadding(Theme.dp(this, 16), Theme.dp(this, 14),
                Theme.dp(this, 16), Theme.dp(this, 14));
        addInfoRow(about, "启动器", "AuroraCraft 0.1.0");
        addInfoRow(about, "内核", NativeBridge.coreVersion());
        addInfoRow(about, "设备 ABI", Build.SUPPORTED_ABIS[0]);
        col.addView(about);
        return scroll(col);
    }

    private TextView addInfoRow(ViewGroup card, String k, String v) {
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(0, Theme.dp(this, 8), 0, Theme.dp(this, 8));
        row.addView(Theme.label(this, k, 12, Theme.MUTED, false),
                new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        TextView val = Theme.label(this, v, 11.5f, Theme.TEXT, false);
        val.setGravity(Gravity.RIGHT);
        row.addView(val);
        card.addView(row);
        return val;
    }

    private void scanJava() {
        Toast.makeText(this, "扫描 JDK…", Toast.LENGTH_SHORT).show();
        new Thread(() -> {
            final File jdk = ModManager.findJdk(MainActivity.this);
            runOnUiThread(() -> {
                prefs.javaDetected(jdk != null);
                if (jdk != null) prefs.jdkPath(jdk.getAbsolutePath());
                if (javaStatus != null) {
                    javaStatus.setText(jdk == null ? "未检测到" : "已找到");
                    javaStatus.setTextColor(jdk == null ? Theme.DANGER : Theme.ACCENT);
                    javaStatus.setBackground(Theme.stroke(MainActivity.this,
                            Theme.alpha(jdk == null ? Theme.DANGER : Theme.ACCENT, 0.10f),
                            Theme.alpha(jdk == null ? Theme.DANGER : Theme.ACCENT, 0.35f), 20, 1));
                }
                Toast.makeText(MainActivity.this,
                        jdk == null ? "未找到 JDK 25，可放到 files/jdk" : "已找到: " + jdk.getName(),
                        Toast.LENGTH_LONG).show();
            });
        }).start();
    }

    private void refreshSettings() {
        if (memSlider != null) memSlider.value(prefs.memoryMb());
        if (rdSlider != null) rdSlider.value(prefs.renderDistance());
        if (fpsSlider != null) fpsSlider.value(prefs.fpsLimit());
        if (vsyncToggle != null) vsyncToggle.set(prefs.vsync());
        if (javaStatus != null && prefs.javaDetected()) {
            javaStatus.setText("已找到");
            javaStatus.setTextColor(Theme.ACCENT);
        }
        if (instancePath != null) instancePath.setText(ModManager.instanceDir(this).getAbsolutePath());
    }
}
