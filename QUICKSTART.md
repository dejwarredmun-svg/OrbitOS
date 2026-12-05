# OrbitOS — quick build guide

## On your computer

1. Install Android Studio (recent stable release).
2. In Android Studio → **SDK Manager**, install **Android SDK Platform 36**, **NDK (Side by side)** and **CMake 3.22.1**.
3. Set the Gradle JDK to Android Studio's embedded **JDK 17**.
4. Extract this ZIP.
5. Android Studio → **File → Open** → choose the extracted `OrbitOS_Vulkan_OnePlus13R` folder.
6. If Android Studio says the Gradle wrapper is missing, install Gradle 8.13 from <https://gradle.org/install/> and run `gradle wrapper --gradle-version 8.13` in the project folder, then reopen the project.
7. Sync the project using the embedded JDK 17. The project uses Android Gradle Plugin 8.13.2.
8. Connect the OnePlus 13R with USB debugging enabled, approve the prompt on the phone, then press **Run ▶**.

## On the phone

1. Open **OrbitOS Vulkan Preview**.
2. Hold the phone landscape.
3. Wait for the status label `RUNNING: Vulkan stereo preview`.
4. Move the phone gently to see the sensor-driven preview parallax.
5. Tap the menu tabs, or use volume-up/down to change the highlighted tab.

## Important

This first APK is a Vulkan stereo-layout smoke test, **not yet a fully calibrated Cardboard headset**. Cardboard QR calibration/lens distortion, ARCore passthrough, 6DoF and hand tracking are later milestones. Do not use this preview for extended headset viewing or while moving around.

For troubleshooting and the full roadmap, see `README.md` and `docs/NEXT_MILESTONE.md`.
