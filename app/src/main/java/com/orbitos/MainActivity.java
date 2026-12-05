package com.orbitos;

import android.app.Activity;
import android.content.pm.ActivityInfo;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.RectF;
import android.hardware.Sensor;
import android.hardware.SensorEvent;
import android.hardware.SensorEventListener;
import android.hardware.SensorManager;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.KeyEvent;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowManager;
import android.widget.FrameLayout;


/**
 * OrbitOS first native build: side-by-side Vulkan stereo preview + device rotation vector.
 * This is a renderer smoke test, not yet a lens-corrected Cardboard runtime.
 */
public final class MainActivity extends Activity implements
        SurfaceHolder.Callback, SensorEventListener {

    private final String[] tabs = {"HOME", "APPS", "GAMES", "AUDIO", "SETTINGS"};
    private SurfaceView surfaceView;
    private OverlayView overlayView;
    private SensorManager sensorManager;
    private Sensor rotationSensor;
    private boolean rendererStarted = false;
    private int selectedTab = 0;
    private final Handler handler = new Handler(Looper.getMainLooper());

    private final Runnable statusPoll = new Runnable() {
        @Override public void run() {
            if (overlayView != null) {
                overlayView.setStatus(NativeBridge.getStatus());
            }
            handler.postDelayed(this, 750);
        }
    };

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_LANDSCAPE);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        enterImmersiveMode();

        sensorManager = (SensorManager) getSystemService(SENSOR_SERVICE);
        rotationSensor = sensorManager.getDefaultSensor(Sensor.TYPE_ROTATION_VECTOR);

        FrameLayout root = new FrameLayout(this);
        surfaceView = new SurfaceView(this);
        surfaceView.getHolder().addCallback(this);
        root.addView(surfaceView, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.MATCH_PARENT));

        overlayView = new OverlayView();
        root.addView(overlayView, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.MATCH_PARENT));

        setContentView(root);
    }

    private void enterImmersiveMode() {
        getWindow().getDecorView().setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                        | View.SYSTEM_UI_FLAG_FULLSCREEN
                        | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                        | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                        | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                        | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
    }

    private void startRendererIfReady() {
        if (!rendererStarted && surfaceView != null
                && surfaceView.getHolder().getSurface().isValid()) {
            NativeBridge.start(surfaceView.getHolder().getSurface());
            rendererStarted = true;
        }
    }

    private void stopRenderer() {
        if (rendererStarted) {
            NativeBridge.stop();
            rendererStarted = false;
        }
    }

    @Override protected void onResume() {
        super.onResume();
        enterImmersiveMode();
        if (rotationSensor != null) {
            sensorManager.registerListener(this, rotationSensor, SensorManager.SENSOR_DELAY_GAME);
        }
        startRendererIfReady();
        handler.post(statusPoll);
    }

    @Override protected void onPause() {
        handler.removeCallbacks(statusPoll);
        sensorManager.unregisterListener(this);
        stopRenderer();
        super.onPause();
    }

    @Override protected void onDestroy() {
        handler.removeCallbacks(statusPoll);
        stopRenderer();
        super.onDestroy();
    }

    @Override public void surfaceCreated(SurfaceHolder holder) {
        startRendererIfReady();
    }

    @Override public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        // The surface dimensions are queried by the native swapchain at creation.
    }

    @Override public void surfaceDestroyed(SurfaceHolder holder) {
        stopRenderer();
    }

    @Override public void onSensorChanged(SensorEvent event) {
        if (event.sensor.getType() != Sensor.TYPE_ROTATION_VECTOR) return;
        float[] q = new float[4];
        SensorManager.getQuaternionFromVector(q, event.values); // w, x, y, z
        NativeBridge.setHeadPose(q[1], q[2], q[3], q[0]);
    }

    @Override public void onAccuracyChanged(Sensor sensor, int accuracy) { }

    @Override public boolean onKeyDown(int keyCode, KeyEvent event) {
        if (keyCode == KeyEvent.KEYCODE_VOLUME_UP || keyCode == KeyEvent.KEYCODE_DPAD_RIGHT) {
            setSelectedTab((selectedTab + 1) % tabs.length);
            return true;
        }
        if (keyCode == KeyEvent.KEYCODE_VOLUME_DOWN || keyCode == KeyEvent.KEYCODE_DPAD_LEFT) {
            setSelectedTab((selectedTab + tabs.length - 1) % tabs.length);
            return true;
        }
        if (keyCode == KeyEvent.KEYCODE_DPAD_CENTER || keyCode == KeyEvent.KEYCODE_ENTER) {
            overlayView.flashSelectedTab();
            return true;
        }
        return super.onKeyDown(keyCode, event);
    }

    private void setSelectedTab(int index) {
        selectedTab = index;
        NativeBridge.setMenuIndex(index);
        if (overlayView != null) overlayView.setSelectedTab(index);
    }

    private final class OverlayView extends View {
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private int currentTab = 0;
        private String status = "Starting native Vulkan renderer…";
        private long flashUntil = 0;

        OverlayView() {
            super(MainActivity.this);
            setLayerType(View.LAYER_TYPE_SOFTWARE, null);
            setClickable(true);
        }

        void setStatus(String value) {
            if (value != null && !value.equals(status)) {
                status = value;
                invalidate();
            }
        }

        void setSelectedTab(int index) {
            currentTab = index;
            invalidate();
        }

        void flashSelectedTab() {
            flashUntil = System.currentTimeMillis() + 180;
            invalidate();
            postDelayed(this::invalidate, 200);
        }

        @Override protected void onDraw(Canvas canvas) {
            super.onDraw(canvas);
            float w = getWidth();
            float h = getHeight();
            float eyeW = w / 2f;

            for (int eye = 0; eye < 2; eye++) {
                float base = eye * eyeW;
                drawText(canvas, "ORBITOS", base + eyeW * 0.085f, h * 0.105f,
                        h * 0.040f, Color.WHITE, true);
                drawText(canvas, "VULKAN STEREO PREVIEW", base + eyeW * 0.085f,
                        h * 0.145f, h * 0.020f, 0xFF9BB5D1, false);
                drawText(canvas, fitStatus(status), base + eyeW * 0.085f,
                        h * 0.185f, h * 0.015f,
                        status.startsWith("RUNNING") ? 0xFF74E0B0 : 0xFFFFCF84, false);

                float navW = eyeW * 0.82f;
                float navX = base + (eyeW - navW) / 2f;
                float navY = h * 0.825f;
                float gap = eyeW * 0.012f;
                float itemW = (navW - gap * (tabs.length - 1)) / tabs.length;
                for (int i = 0; i < tabs.length; i++) {
                    float left = navX + i * (itemW + gap);
                    RectF r = new RectF(left, navY, left + itemW, navY + h * 0.075f);
                    paint.setStyle(Paint.Style.FILL);
                    paint.setColor(i == currentTab ? 0xDD286F9D : 0xAA18283A);
                    canvas.drawRoundRect(r, h * 0.018f, h * 0.018f, paint);
                    paint.setStyle(Paint.Style.STROKE);
                    paint.setStrokeWidth(Math.max(1f, h * 0.0015f));
                    paint.setColor(i == currentTab ? 0xFF91D8FF : 0x665D7894);
                    canvas.drawRoundRect(r, h * 0.018f, h * 0.018f, paint);
                    paint.setStyle(Paint.Style.FILL);
                    drawCenteredText(canvas, tabs[i], r.centerX(), r.centerY() + h * 0.006f,
                            h * 0.017f, Color.WHITE, i == currentTab);
                }

                drawCenteredText(canvas, "Use volume keys to change tabs",
                        base + eyeW / 2f, h * 0.94f, h * 0.014f, 0xFF92A7BD, false);
            }

            drawCenteredText(canvas, "PREVIEW ONLY — LENS DISTORTION / AR PASSTHROUGH NOT IN THIS BUILD",
                    w / 2f, h * 0.985f, h * 0.0105f, 0xFFFFC77A, true);
        }

        private String fitStatus(String input) {
            if (input == null || input.isEmpty()) return "NATIVE STATUS: WAITING";
            return input.length() > 40 ? input.substring(0, 40) : input;
        }

        private void drawText(Canvas c, String text, float x, float y, float size,
                              int color, boolean bold) {
            paint.setStyle(Paint.Style.FILL);
            paint.setColor(color);
            paint.setTextSize(size);
            paint.setTypeface(bold ? android.graphics.Typeface.create(
                    "sans-serif", android.graphics.Typeface.BOLD) :
                    android.graphics.Typeface.create("sans-serif", android.graphics.Typeface.NORMAL));
            c.drawText(text, x, y, paint);
        }

        private void drawCenteredText(Canvas c, String text, float x, float y, float size,
                                      int color, boolean bold) {
            paint.setTextSize(size);
            paint.setTypeface(bold ? android.graphics.Typeface.create(
                    "sans-serif", android.graphics.Typeface.BOLD) :
                    android.graphics.Typeface.create("sans-serif", android.graphics.Typeface.NORMAL));
            paint.setStyle(Paint.Style.FILL);
            paint.setColor(color);
            c.drawText(text, x - paint.measureText(text) / 2f, y, paint);
        }

        @Override public boolean onTouchEvent(android.view.MotionEvent event) {
            if (event.getAction() == android.view.MotionEvent.ACTION_UP) {
                float eyeW = getWidth() / 2f;
                float localX = event.getX() % eyeW;
                float y = event.getY();
                if (y >= getHeight() * 0.80f && y <= getHeight() * 0.93f) {
                    float navW = eyeW * 0.82f;
                    float navX = (eyeW - navW) / 2f;
                    if (localX >= navX && localX <= navX + navW) {
                        int index = Math.min(tabs.length - 1,
                                (int) ((localX - navX) / navW * tabs.length));
                        setSelectedTab(index);
                        return true;
                    }
                }
            }
            return true;
        }
    }
}
