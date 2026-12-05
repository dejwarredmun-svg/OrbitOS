package com.orbitos;

import android.view.Surface;

/** JNI entry points for the native Vulkan preview renderer. */
public final class NativeBridge {
    static {
        System.loadLibrary("orbit_native");
    }

    private NativeBridge() { }

    public static native void start(Surface surface);
    public static native void stop();
    public static native void setHeadPose(float x, float y, float z, float w);
    public static native void setMenuIndex(int index);
    public static native String getStatus();
}
