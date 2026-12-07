package com.auroracraft.launcher;

import android.app.Activity;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.text.TextUtils;
import android.view.View;
import android.widget.EditText;
import android.widget.ImageView;
import android.widget.SeekBar;
import android.widget.TextView;
import android.widget.Toast;

import com.auroracraft.R;
import com.auroracraft.core.NativeBridge;
import com.auroracraft.core.Prefs;
import com.auroracraft.core.SkinStore;
import com.auroracraft.ui.ThemeManager;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;

/** Home screen: server entry, skin, render distance and the entry to the world. */
public class MainActivity extends Activity {

    private static final int REQ_PICK_SKIN = 4242;

    private Prefs prefs;
    private EditText etHost, etPort, etName, etSkin;
    private TextView tvStatus, tvSkinState, tvDistance;
    private ImageView ivSkin;
    private SeekBar sbDistance;
    private final Handler ui = new Handler(Looper.getMainLooper());

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        ThemeManager.apply(this);
        super.onCreate(savedInstanceState);
        setContentView(R.layout.activity_main);
        prefs = new Prefs(this);

        etHost = findViewById(R.id.et_host);
        etPort = findViewById(R.id.et_port);
        etName = findViewById(R.id.et_name);
        etSkin = findViewById(R.id.et_skin_name);
        tvStatus = findViewById(R.id.tv_status);
        tvSkinState = findViewById(R.id.tv_skin_state);
        tvDistance = findViewById(R.id.tv_distance);
        ivSkin = findViewById(R.id.iv_skin);
        sbDistance = findViewById(R.id.sb_distance);

        etHost.setText(prefs.host());
        etPort.setText(String.valueOf(prefs.port()));
        etName.setText(prefs.player());
        etSkin.setText(prefs.skinName());
        sbDistance.setProgress(Math.max(0, prefs.renderDistance() - 2));
        updateDistanceLabel(prefs.renderDistance());

        findViewById(R.id.btn_ping).setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                doPing();
            }
        });
        findViewById(R.id.btn_connect).setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                enterWorld(true);
            }
        });
        findViewById(R.id.btn_play).setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                enterWorld(false);
            }
        });
        findViewById(R.id.btn_skin_fetch).setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                doFetchSkin();
            }
        });
        findViewById(R.id.btn_skin_pick).setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                pickSkin();
            }
        });
        findViewById(R.id.btn_settings).setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                startActivity(new Intent(MainActivity.this, SettingsActivity.class));
            }
        });
        sbDistance.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onProgressChanged(SeekBar seekBar, int progress, boolean fromUser) {
                int d = progress + 2;
                updateDistanceLabel(d);
                prefs.setRenderDistance(d);
            }

            @Override
            public void onStartTrackingTouch(SeekBar seekBar) {
            }

            @Override
            public void onStopTrackingTouch(SeekBar seekBar) {
            }
        });

        Bitmap cached = SkinStore.loadCached(this);
        if (cached != null) {
            ivSkin.setImageBitmap(cached);
            tvSkinState.setText(prefs.skinName().isEmpty() ? "本地皮肤已加载" : prefs.skinName());
        }
    }

    private void updateDistanceLabel(int d) {
        tvDistance.setText(d + " 区块");
    }

    private String host() {
        return etHost.getText().toString().trim();
    }

    private int port() {
        try {
            return Integer.parseInt(etPort.getText().toString().trim());
        } catch (Exception e) {
            return 25565;
        }
    }

    private void saveInputs() {
        prefs.setHost(host());
        prefs.setPort(port());
        String name = etName.getText().toString().trim();
        if (name.isEmpty()) {
            name = "Aurora";
        }
        prefs.setPlayer(name);
    }

    private void doPing() {
        if (TextUtils.isEmpty(host())) {
            toast(getString(R.string.toast_need_host));
            return;
        }
        saveInputs();
        tvStatus.setTextColor(getColor(R.color.status_warn));
        tvStatus.setText("正在握手 " + host() + ":" + port() + " …");
        final String h = host();
        final int p = port();
        new Thread(new Runnable() {
            @Override
            public void run() {
                final String result = NativeBridge.nativePing(h, p);
                ui.post(new Runnable() {
                    @Override
                    public void run() {
                        applyPing(result);
                    }
                });
            }
        }, "aurora-ping").start();
    }

    private void applyPing(String result) {
        String[] parts = result.split("\\|", -1);
        /* the native side always answers "ok|motd|online|max|version|latency",
         * but an unexpected payload must not take the app down */
        if (parts.length >= 6 && "ok".equals(parts[0])) {
            String motd = parts[1];
            String online = parts[2];
            String max = parts[3];
            String version = parts[4];
            String latency = parts[5];
            tvStatus.setTextColor(getColor(R.color.status_ok));
            tvStatus.setText(String.format("在线  %s/%s   延迟 %sms   版本 %s\nMOTD  %s",
                    online, max, latency, version, motd));
        } else {
            tvStatus.setTextColor(getColor(R.color.status_error));
            tvStatus.setText("无法连接：" + (parts.length > 1 ? parts[1] : result));
        }
    }

    private void enterWorld(boolean connect) {
        if (connect && TextUtils.isEmpty(host())) {
            toast(getString(R.string.toast_need_host));
            return;
        }
        saveInputs();
        Intent i = new Intent(this, GameActivity.class);
        i.putExtra("connect", connect);
        i.putExtra("host", host());
        i.putExtra("port", port());
        i.putExtra("player", prefs.player());
        startActivity(i);
    }

    private void doFetchSkin() {
        final String name = etSkin.getText().toString().trim();
        if (name.isEmpty()) {
            toast("请先输入 LittleSkin 角色名");
            return;
        }
        prefs.setSkinName(name);
        toast(getString(R.string.toast_skin_fetching));
        new Thread(new Runnable() {
            @Override
            public void run() {
                try {
                    final Bitmap skin = SkinStore.fetch(MainActivity.this, name);
                    prefs.setSkinPath(SkinStore.cacheFile(MainActivity.this).getAbsolutePath());
                    ui.post(new Runnable() {
                        @Override
                        public void run() {
                            ivSkin.setImageBitmap(skin);
                            tvSkinState.setText(name);
                            toast(getString(R.string.toast_skin_ok));
                        }
                    });
                } catch (final Exception e) {
                    ui.post(new Runnable() {
                        @Override
                        public void run() {
                            tvSkinState.setText(getString(R.string.skin_default));
                            toast(getString(R.string.toast_skin_fail) + e.getMessage());
                        }
                    });
                }
            }
        }, "aurora-skin").start();
    }

    private void pickSkin() {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType("image/*");
        startActivityForResult(i, REQ_PICK_SKIN);
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode != REQ_PICK_SKIN || resultCode != RESULT_OK || data == null) {
            return;
        }
        Uri uri = data.getData();
        if (uri == null) {
            return;
        }
        try (InputStream in = getContentResolver().openInputStream(uri)) {
            Bitmap src = BitmapFactory.decodeStream(in);
            if (src == null) {
                toast("无法读取该图片");
                return;
            }
            Bitmap normalized = SkinStore.normalize(src);
            File f = SkinStore.cacheFile(this);
            try (FileOutputStream out = new FileOutputStream(f)) {
                normalized.compress(Bitmap.CompressFormat.PNG, 100, out);
            }
            prefs.setSkinPath(f.getAbsolutePath());
            ivSkin.setImageBitmap(normalized);
            tvSkinState.setText("本地皮肤");
            toast(getString(R.string.toast_skin_ok));
        } catch (Exception e) {
            toast("导入失败：" + e.getMessage());
        }
    }

    private void toast(String msg) {
        Toast.makeText(this, msg, Toast.LENGTH_SHORT).show();
    }
}
