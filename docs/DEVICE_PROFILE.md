# OnePlus 13R device notes

The project targets `arm64-v8a` and uses Android's native Vulkan loader. Before the AR milestone, verify the installed OS build, Vulkan driver and ARCore Services version on the physical phone.

Google's ARCore supported-device table lists the OnePlus 13R as supporting the Depth API. This is a useful green light for planning the ARCore milestone, but does not mean ARCore is already wired into this app.

Device-specific checks for the next milestone:

- Confirm `ArCoreApk.checkAvailability()` reports supported on the installed Android build.
- Confirm `Session.isDepthModeSupported(Config.DepthMode.AUTOMATIC)` at runtime.
- Query Vulkan physical-device properties and swapchain formats at runtime.
- Verify the viewer's QR profile and lens parameters using the actual Cardboard viewer.
- Measure display and camera latency before setting a performance target.

Official compatibility list: https://developers.google.com/ar/devices
