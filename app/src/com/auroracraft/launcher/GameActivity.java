package com.auroracraft.launcher;

import android.content.Intent;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.View;
import android.view.WindowManager;

import android.app.Activity;

import com.auroracraft.R;
import com.auroracraft.core.NativeBridge;
import com.auroracraft.core.Prefs;
import com.auroracraft.ui.ThemeManager;

/** Hosts the native surface, the in-game HUD and the server login handshake. */
public class GameActivity extends Activity {

    private GameView gameView;
    private Prefs prefs;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        ThemeManager.apply(this);
        super.onCreate(savedInstanceState);
        prefs = new Prefs(this);
        setContentView(R.layout.activity_game);

        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        hideSystemBars();

        gameView = findViewById(R.id.game_view);
        final View loading = findViewById(R.id.loading_panel);
        gameView.setOnFirstFrame(new Runnable() {
            @Override
            public void run() {
                loading.animate().alpha(0f).setDuration(220).withEndAction(new Runnable() {
                    @Override
                    public void run() {
                        loading.setVisibility(View.GONE);
                    }
                }).start();
            }
        });

        findViewById(R.id.btn_exit).setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                finish();
            }
        });

        final Intent intent = getIntent();
        final boolean connect = intent.getBooleanExtra("connect", false);
        final String host = intent.getStringExtra("host");
        final int port = intent.getIntExtra("port", 25565);
        final String player = intent.getStringExtra("player");
        if (connect && host != null && !host.isEmpty()) {
            new Thread(new Runnable() {
                @Override
                public void run() {
                    final String result = NativeBridge.nativeLogin(host, port,
                            player == null ? "Aurora" : player);
                    NativeBridge.nativeSetStatus(result);
                    new Handler(Looper.getMainLooper()).post(new Runnable() {
                        @Override
                        public void run() {
                            String text = result.startsWith("1|") ? result.substring(2) : "连接失败：" + result;
                            ((android.widget.TextView) findViewById(R.id.tv_loading)).setText(text);
                        }
                    });
                }
            }, "aurora-login").start();
        }
    }

    private void hideSystemBars() {
        View decor = getWindow().getDecorView();
        decor.setSystemUiVisibility(View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                | View.SYSTEM_UI_FLAG_FULLSCREEN
                | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
    }

    @Override
    protected void onResume() {
        super.onResume();
        hideSystemBars();
        gameView.onResume();
    }

    @Override
    protected void onPause() {
        gameView.onPause();
        super.onPause();
    }

    @Override
    protected void onDestroy() {
        if (gameView != null) {
            gameView.shutdown();
        }
        super.onDestroy();
    }
}
