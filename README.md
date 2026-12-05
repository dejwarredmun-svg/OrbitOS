# OrbitOS 0.1 — OnePlus 13R Vulkan stereo preview

OrbitOS is an experimental Android application foundation for a phone-based Cardboard-style VR viewer. This first native build is deliberately small: it creates a real Vulkan Android surface/swapchain, renders a side-by-side left/right preview, reads the phone's rotation-vector sensor, and provides a duplicated five-item menu overlay.

It is **not yet a complete VR headset operating system** and is not a Meta Horizon OS remake. The UI is an original prototype.

## What this build actually implements

- Java Android Activity with immersive landscape mode and screen-awake handling.
- Java `SensorManager` rotation-vector input.
- JNI bridge from Java to C++.
- Native C++17 Vulkan renderer using the Android NDK Vulkan loader.
- Vulkan instance, Android surface, physical-device selection, swapchain, render pass, framebuffers, command buffers and frame synchronization.
- A side-by-side stereo *preview layout* with slightly different left/right scene offsets.
- Five menu tabs: Home, Apps, Games, Audio and Settings.
- Tab selection by tapping the on-screen preview controls or using the phone's volume keys.
- Runtime Vulkan initialization status and error messages.

The preview renderer uses Vulkan attachment clears to draw simple panels. It intentionally avoids shader/toolchain complexity in the first smoke test.

## Not implemented yet

- Cardboard QR viewer-profile loading and lens-distortion correction.
- Cardboard's native head-tracker integration, per-eye projection matrices or timewarp.
- ARCore camera passthrough or camera-to-head calibration.
- ARCore 6DoF world tracking and depth occlusion.
- MediaPipe hand tracking or hand interaction.
- A real 3D home environment, spatial audio or native Android app launching.
- PC streaming, SteamVR/OpenXR drivers or PC VR game launching.

**Important:** Although this app renders two side-by-side eye regions, the current scene is only a stereo-layout smoke test. It is not optically calibrated for a Cardboard viewer. Do not use this build for extended headset viewing. The next milestone is integrating Google's Cardboard Vulkan distortion renderer before treating the display as a proper headset view.

## Target device profile

The project is configured for the OnePlus 13R's 64-bit ARM Android environment:

- ABI: `arm64-v8a`
- Native language: C++17
- Graphics: Vulkan 1.0 surface/swapchain path
- Android minimum: API 28
- Compile SDK: API 36
- Target SDK: API 35

Google's ARCore supported-device list currently lists the OnePlus 13R as supporting the Depth API. That is useful for the next passthrough milestone; ARCore is not included in this first build. See <https://developers.google.com/ar/devices>.

## Requirements on your computer

Install:

1. A recent Android Studio release.
2. Android SDK Platform 36 and Android SDK Build-Tools.
3. Android NDK (Side by side), preferably `27.2.12479018` or a newer NDK supported by your installed Android Gradle Plugin.
4. CMake `3.22.1`.
5. Android Studio's embedded JDK 17 (or another JDK 17 installation).
6. Gradle `8.13` (or generate the Gradle wrapper with the command below).

The project uses Android Gradle Plugin `8.13.2`. Use a Gradle 8.13-compatible Android Studio setup.

## Easiest build method — Android Studio

1. Download and extract `OrbitOS_Vulkan_OnePlus13R.zip`.
2. Open Android Studio.
3. Choose **File → Open** and select the extracted `OrbitOS_Vulkan_OnePlus13R` folder (the folder containing `settings.gradle.kts`).
4. If this folder opens but Android Studio reports that the Gradle wrapper is missing, install Gradle 8.13 from <https://gradle.org/install/> and run `gradle wrapper --gradle-version 8.13` in the project folder. This creates the standard wrapper files.
5. Let Android Studio import the Gradle project. If asked for a Gradle JDK, choose the embedded JDK 17.
6. Open **Tools → SDK Manager**.
6. Under **SDK Platforms**, install **Android 16 / API 36**.
7. Under **SDK Tools**, enable **NDK (Side by side)** and **CMake**. Install NDK `27.2.12479018` if offered, and CMake `3.22.1`.
8. Press **Sync Project with Gradle Files**.
9. On the OnePlus 13R, enable Developer options and USB debugging. Connect the phone and approve the computer's debugging prompt.
10. Select the phone in Android Studio's device selector and press **Run ▶**.

Android Studio may ask to install additional SDK components during the first sync/build. Allow it to do so.

## Build from a terminal

If Gradle is installed locally at version 8.13, open a terminal in this folder and run:

```bash
gradle :app:assembleDebug
```

The debug APK will be written to:

```text
app/build/outputs/apk/debug/app-debug.apk
```

Install it with Android Platform Tools (`adb`) if desired:

```bash
adb install -r app/build/outputs/apk/debug/app-debug.apk
```

This source archive does not bundle the Android SDK, NDK, CMake, or a Gradle wrapper JAR. The one-time `gradle wrapper` command above is needed if your Android Studio import requires wrapper files.

## Using the preview

1. Launch **OrbitOS Vulkan Preview**.
2. Hold the phone in landscape orientation.
3. The upper status line should change to `RUNNING: Vulkan stereo preview` after native initialization.
4. Move the phone gently and observe the slight panel parallax driven by the rotation-vector sensor.
5. Tap one of the duplicated menu items, or use volume-up/volume-down to change the selected tab.
6. Use the Android Back gesture/button to leave the preview.

If the status starts with `ERROR:`, the numeric Vulkan result code is shown. Capture Android Studio Logcat with the `OrbitOS-Vulkan` tag for further diagnosis.

## Safety and comfort

This version is a renderer smoke test, not a finished headset. It has no lens correction and no real passthrough. Do not walk around while viewing through a phone headset. Keep testing stationary, in a clear area, and stop if you notice eye strain, headache, nausea or dizziness. Do not use camera passthrough as a safety view in later prototypes; it can have delay, distortion and a limited field of view.

## Next implementation milestones

1. **Cardboard Vulkan integration:** viewer QR/profile, lens distortion mesh, eye projection and native head pose.
2. **ARCore passthrough:** GPU camera texture/hardware-buffer import, camera calibration and session lifecycle.
3. **6DoF:** ARCore camera pose transformed into calibrated headset-centre coordinates.
4. **Hand tracking:** MediaPipe live-stream landmarks, depth-aware placement where possible, and gesture smoothing.
5. **OrbitOS shell:** Vulkan-rendered 3D panels, app launcher, Games library, settings and audio controls.
6. **PC bridge:** separate project for low-latency video/pose transport and a PC-side OpenXR/SteamVR integration. PC VR games will not run natively on the phone.

## Project structure

```text
OrbitOS_Vulkan_OnePlus13R/
├── app/
│   ├── build.gradle.kts
│   └── src/main/
│       ├── AndroidManifest.xml
│       ├── java/com/orbitos/
│       │   ├── MainActivity.java
│       │   └── NativeBridge.java
│       └── cpp/
│           ├── CMakeLists.txt
│           └── native_renderer.cpp
├── build.gradle.kts
├── gradle.properties
├── settings.gradle.kts
└── README.md
```
