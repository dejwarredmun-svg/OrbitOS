# Next milestone: Cardboard optical integration

The current APK is a Vulkan surface/swapchain test. It is not yet a correctly calibrated phone headset.

The next implementation should integrate Google's Cardboard SDK from its Android NDK sample, retaining the native Vulkan renderer. The work items are:

1. Add Cardboard SDK as a pinned source dependency and build its Android native libraries.
2. Add the Cardboard QR-scanning / viewer-profile flow on the Java side.
3. Feed the Cardboard viewer parameters into the native engine.
4. Use the Cardboard Vulkan distortion renderer and its left/right eye meshes.
5. Replace the approximate panel offset with per-eye view and projection matrices.
6. Use Cardboard's native head tracker (or define one authoritative pose source and avoid double-applying the Android sensor rotation).
7. Re-test on the OnePlus 13R with the actual viewer profile.

Official resources:

- Cardboard Android NDK quickstart: https://developers.google.com/cardboard/develop/c/quickstart
- Cardboard SDK repository: https://github.com/googlevr/cardboard
- ARCore supported devices: https://developers.google.com/ar/devices

Do not start passthrough until the calibrated stereo display is working. ARCore's camera session, pose convention and camera-to-head transform need to be planned together with the Cardboard renderer.
