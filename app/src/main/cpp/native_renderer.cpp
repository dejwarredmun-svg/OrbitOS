#include <jni.h>
#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <android/log.h>
#define VK_USE_PLATFORM_ANDROID_KHR 1
#include <vulkan/vulkan.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#define LOG_TAG "OrbitOS-Vulkan"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace {

constexpr int kFramesInFlight = 1;

struct Pose {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 1.0f;
};

class Renderer {
public:
    explicit Renderer(ANativeWindow* window) : window_(window) { }

    ~Renderer() {
        Stop();
        if (window_ != nullptr) {
            ANativeWindow_release(window_);
            window_ = nullptr;
        }
    }

    void Start() {
        if (thread_.joinable()) return;
        running_.store(true);
        thread_ = std::thread(&Renderer::ThreadMain, this);
    }

    void Stop() {
        running_.store(false);
        if (thread_.joinable()) thread_.join();
    }

    void SetPose(float x, float y, float z, float w) {
        std::lock_guard<std::mutex> lock(dataMutex_);
        pose_ = {x, y, z, w};
    }

    void SetMenuIndex(int index) {
        std::lock_guard<std::mutex> lock(dataMutex_);
        menuIndex_ = std::max(0, std::min(4, index));
    }

    std::string Status() {
        std::lock_guard<std::mutex> lock(statusMutex_);
        return status_;
    }

private:
    ANativeWindow* window_ = nullptr;
    std::thread thread_;
    std::atomic<bool> running_{false};

    mutable std::mutex dataMutex_;
    Pose pose_{};
    int menuIndex_ = 0;

    mutable std::mutex statusMutex_;
    std::string status_ = "NATIVE STATUS: STARTING";

    VkInstance instance_ = VK_NULL_HANDLE;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    VkQueue queue_ = VK_NULL_HANDLE;
    uint32_t queueFamily_ = 0;
    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
    VkFormat surfaceFormat_ = VK_FORMAT_UNDEFINED;
    VkExtent2D extent_{};
    std::vector<VkImage> images_;
    std::vector<VkImageView> imageViews_;
    VkRenderPass renderPass_ = VK_NULL_HANDLE;
    std::vector<VkFramebuffer> framebuffers_;
    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    std::vector<VkCommandBuffer> commandBuffers_;
    VkSemaphore imageAvailable_ = VK_NULL_HANDLE;
    std::vector<VkSemaphore> renderFinishedSemaphores_;
    VkFence inFlightFence_ = VK_NULL_HANDLE;

    void SetStatus(const std::string& value) {
        std::lock_guard<std::mutex> lock(statusMutex_);
        status_ = value;
    }

    static bool HasDeviceExtension(VkPhysicalDevice device, const char* name) {
        uint32_t count = 0;
        if (vkEnumerateDeviceExtensionProperties(device, nullptr, &count, nullptr) != VK_SUCCESS) {
            return false;
        }
        std::vector<VkExtensionProperties> extensions(count);
        if (vkEnumerateDeviceExtensionProperties(device, nullptr, &count, extensions.data()) != VK_SUCCESS) {
            return false;
        }
        for (const auto& extension : extensions) {
            if (std::strcmp(extension.extensionName, name) == 0) return true;
        }
        return false;
    }

    bool InitializeVulkan() {
        VkApplicationInfo appInfo{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        appInfo.pApplicationName = "OrbitOS";
        appInfo.applicationVersion = VK_MAKE_VERSION(0, 1, 0);
        appInfo.pEngineName = "OrbitOS Native Renderer";
        appInfo.engineVersion = VK_MAKE_VERSION(0, 1, 0);
        appInfo.apiVersion = VK_API_VERSION_1_0;

        const char* instanceExtensions[] = {
            VK_KHR_SURFACE_EXTENSION_NAME,
            VK_KHR_ANDROID_SURFACE_EXTENSION_NAME
        };

        VkInstanceCreateInfo instanceInfo{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        instanceInfo.pApplicationInfo = &appInfo;
        instanceInfo.enabledExtensionCount = 2;
        instanceInfo.ppEnabledExtensionNames = instanceExtensions;

        VkResult result = vkCreateInstance(&instanceInfo, nullptr, &instance_);
        if (result != VK_SUCCESS) {
            SetStatus("ERROR: vkCreateInstance " + std::to_string(result));
            return false;
        }

        VkAndroidSurfaceCreateInfoKHR surfaceInfo{VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR};
        surfaceInfo.window = window_;
        result = vkCreateAndroidSurfaceKHR(instance_, &surfaceInfo, nullptr, &surface_);
        if (result != VK_SUCCESS) {
            SetStatus("ERROR: Android surface " + std::to_string(result));
            return false;
        }

        uint32_t physicalCount = 0;
        result = vkEnumeratePhysicalDevices(instance_, &physicalCount, nullptr);
        if (result != VK_SUCCESS || physicalCount == 0) {
            SetStatus("ERROR: no Vulkan physical device");
            return false;
        }
        std::vector<VkPhysicalDevice> devices(physicalCount);
        vkEnumeratePhysicalDevices(instance_, &physicalCount, devices.data());

        for (VkPhysicalDevice candidate : devices) {
            if (!HasDeviceExtension(candidate, VK_KHR_SWAPCHAIN_EXTENSION_NAME)) continue;
            uint32_t familyCount = 0;
            vkGetPhysicalDeviceQueueFamilyProperties(candidate, &familyCount, nullptr);
            std::vector<VkQueueFamilyProperties> families(familyCount);
            vkGetPhysicalDeviceQueueFamilyProperties(candidate, &familyCount, families.data());
            for (uint32_t i = 0; i < familyCount; ++i) {
                VkBool32 presentSupported = VK_FALSE;
                vkGetPhysicalDeviceSurfaceSupportKHR(candidate, i, surface_, &presentSupported);
                if ((families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && presentSupported) {
                    physicalDevice_ = candidate;
                    queueFamily_ = i;
                    break;
                }
            }
            if (physicalDevice_ != VK_NULL_HANDLE) break;
        }

        if (physicalDevice_ == VK_NULL_HANDLE) {
            SetStatus("ERROR: no graphics + present queue / swapchain");
            return false;
        }

        VkPhysicalDeviceProperties properties{};
        vkGetPhysicalDeviceProperties(physicalDevice_, &properties);
        LOGI("Using Vulkan GPU: %s, API %u.%u.%u", properties.deviceName,
             VK_VERSION_MAJOR(properties.apiVersion),
             VK_VERSION_MINOR(properties.apiVersion),
             VK_VERSION_PATCH(properties.apiVersion));

        float queuePriority = 1.0f;
        VkDeviceQueueCreateInfo queueInfo{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        queueInfo.queueFamilyIndex = queueFamily_;
        queueInfo.queueCount = 1;
        queueInfo.pQueuePriorities = &queuePriority;

        const char* deviceExtensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
        VkDeviceCreateInfo deviceInfo{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        deviceInfo.queueCreateInfoCount = 1;
        deviceInfo.pQueueCreateInfos = &queueInfo;
        deviceInfo.enabledExtensionCount = 1;
        deviceInfo.ppEnabledExtensionNames = deviceExtensions;

        result = vkCreateDevice(physicalDevice_, &deviceInfo, nullptr, &device_);
        if (result != VK_SUCCESS) {
            SetStatus("ERROR: vkCreateDevice " + std::to_string(result));
            return false;
        }
        vkGetDeviceQueue(device_, queueFamily_, 0, &queue_);

        if (!CreateSwapchain() || !CreateRenderPass() || !CreateFramebuffers() ||
            !CreateCommandBuffers() || !CreateSyncObjects()) {
            return false;
        }

        SetStatus("RUNNING: Vulkan stereo preview");
        return true;
    }

    bool CreateSwapchain() {
        VkSurfaceCapabilitiesKHR caps{};
        VkResult result = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(
            physicalDevice_, surface_, &caps);
        if (result != VK_SUCCESS) {
            SetStatus("ERROR: surface capabilities " + std::to_string(result));
            return false;
        }
        if ((caps.supportedUsageFlags & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) == 0) {
            SetStatus("ERROR: surface lacks color-attachment support");
            return false;
        }

        uint32_t formatCount = 0;
        vkGetPhysicalDeviceSurfaceFormatsKHR(physicalDevice_, surface_, &formatCount, nullptr);
        if (formatCount == 0) {
            SetStatus("ERROR: no surface formats");
            return false;
        }
        std::vector<VkSurfaceFormatKHR> formats(formatCount);
        vkGetPhysicalDeviceSurfaceFormatsKHR(physicalDevice_, surface_, &formatCount, formats.data());
        VkSurfaceFormatKHR chosen = formats[0];
        for (const auto& format : formats) {
            if (format.format == VK_FORMAT_R8G8B8A8_UNORM ||
                format.format == VK_FORMAT_B8G8R8A8_UNORM) {
                chosen = format;
                break;
            }
        }
        surfaceFormat_ = chosen.format;

        if (caps.currentExtent.width != UINT32_MAX) {
            extent_ = caps.currentExtent;
        } else {
            extent_.width = static_cast<uint32_t>(ANativeWindow_getWidth(window_));
            extent_.height = static_cast<uint32_t>(ANativeWindow_getHeight(window_));
            extent_.width = std::max(caps.minImageExtent.width,
                                     std::min(caps.maxImageExtent.width, extent_.width));
            extent_.height = std::max(caps.minImageExtent.height,
                                      std::min(caps.maxImageExtent.height, extent_.height));
        }
        if (extent_.width < 2 || extent_.height < 2) {
            SetStatus("ERROR: invalid surface dimensions");
            return false;
        }

        uint32_t imageCount = caps.minImageCount + 1;
        if (caps.maxImageCount > 0 && imageCount > caps.maxImageCount) {
            imageCount = caps.maxImageCount;
        }

        VkCompositeAlphaFlagBitsKHR composite = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        if ((caps.supportedCompositeAlpha & composite) == 0) {
            const VkCompositeAlphaFlagBitsKHR choices[] = {
                VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
                VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR,
                VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR
            };
            for (auto choice : choices) {
                if (caps.supportedCompositeAlpha & choice) {
                    composite = choice;
                    break;
                }
            }
        }

        VkSwapchainCreateInfoKHR createInfo{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        createInfo.surface = surface_;
        createInfo.minImageCount = imageCount;
        createInfo.imageFormat = chosen.format;
        createInfo.imageColorSpace = chosen.colorSpace;
        createInfo.imageExtent = extent_;
        createInfo.imageArrayLayers = 1;
        createInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        createInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        createInfo.preTransform = caps.currentTransform;
        createInfo.compositeAlpha = composite;
        createInfo.presentMode = VK_PRESENT_MODE_FIFO_KHR;
        createInfo.clipped = VK_TRUE;

        result = vkCreateSwapchainKHR(device_, &createInfo, nullptr, &swapchain_);
        if (result != VK_SUCCESS) {
            SetStatus("ERROR: vkCreateSwapchainKHR " + std::to_string(result));
            return false;
        }

        uint32_t actualCount = 0;
        vkGetSwapchainImagesKHR(device_, swapchain_, &actualCount, nullptr);
        images_.resize(actualCount);
        vkGetSwapchainImagesKHR(device_, swapchain_, &actualCount, images_.data());
        imageViews_.resize(actualCount, VK_NULL_HANDLE);

        for (uint32_t i = 0; i < actualCount; ++i) {
            VkImageViewCreateInfo viewInfo{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            viewInfo.image = images_[i];
            viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
            viewInfo.format = surfaceFormat_;
            viewInfo.components = {VK_COMPONENT_SWIZZLE_IDENTITY,
                                   VK_COMPONENT_SWIZZLE_IDENTITY,
                                   VK_COMPONENT_SWIZZLE_IDENTITY,
                                   VK_COMPONENT_SWIZZLE_IDENTITY};
            viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            viewInfo.subresourceRange.baseMipLevel = 0;
            viewInfo.subresourceRange.levelCount = 1;
            viewInfo.subresourceRange.baseArrayLayer = 0;
            viewInfo.subresourceRange.layerCount = 1;
            result = vkCreateImageView(device_, &viewInfo, nullptr, &imageViews_[i]);
            if (result != VK_SUCCESS) {
                SetStatus("ERROR: image view " + std::to_string(result));
                return false;
            }
        }
        return true;
    }

    bool CreateRenderPass() {
        VkAttachmentDescription color{};
        color.format = surfaceFormat_;
        color.samples = VK_SAMPLE_COUNT_1_BIT;
        color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        color.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        color.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        color.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

        VkAttachmentReference colorRef{};
        colorRef.attachment = 0;
        colorRef.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

        VkSubpassDescription subpass{};
        subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        subpass.colorAttachmentCount = 1;
        subpass.pColorAttachments = &colorRef;

        VkSubpassDependency dependency{};
        dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
        dependency.dstSubpass = 0;
        dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

        VkRenderPassCreateInfo info{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        info.attachmentCount = 1;
        info.pAttachments = &color;
        info.subpassCount = 1;
        info.pSubpasses = &subpass;
        info.dependencyCount = 1;
        info.pDependencies = &dependency;

        VkResult result = vkCreateRenderPass(device_, &info, nullptr, &renderPass_);
        if (result != VK_SUCCESS) {
            SetStatus("ERROR: render pass " + std::to_string(result));
            return false;
        }
        return true;
    }

    bool CreateFramebuffers() {
        framebuffers_.resize(imageViews_.size(), VK_NULL_HANDLE);
        for (size_t i = 0; i < imageViews_.size(); ++i) {
            VkFramebufferCreateInfo info{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
            info.renderPass = renderPass_;
            info.attachmentCount = 1;
            info.pAttachments = &imageViews_[i];
            info.width = extent_.width;
            info.height = extent_.height;
            info.layers = 1;
            VkResult result = vkCreateFramebuffer(device_, &info, nullptr, &framebuffers_[i]);
            if (result != VK_SUCCESS) {
                SetStatus("ERROR: framebuffer " + std::to_string(result));
                return false;
            }
        }
        return true;
    }

    bool CreateCommandBuffers() {
        VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        poolInfo.queueFamilyIndex = queueFamily_;
        VkResult result = vkCreateCommandPool(device_, &poolInfo, nullptr, &commandPool_);
        if (result != VK_SUCCESS) {
            SetStatus("ERROR: command pool " + std::to_string(result));
            return false;
        }

        commandBuffers_.resize(framebuffers_.size(), VK_NULL_HANDLE);
        VkCommandBufferAllocateInfo alloc{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        alloc.commandPool = commandPool_;
        alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        alloc.commandBufferCount = static_cast<uint32_t>(commandBuffers_.size());
        result = vkAllocateCommandBuffers(device_, &alloc, commandBuffers_.data());
        if (result != VK_SUCCESS) {
            SetStatus("ERROR: command buffers " + std::to_string(result));
            return false;
        }
        return true;
    }

    bool CreateSyncObjects() {
        VkSemaphoreCreateInfo semaphoreInfo{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        VkResult result = vkCreateSemaphore(device_, &semaphoreInfo, nullptr, &imageAvailable_);
        if (result != VK_SUCCESS) {
            SetStatus("ERROR: acquire semaphore " + std::to_string(result));
            return false;
        }
        renderFinishedSemaphores_.resize(images_.size(), VK_NULL_HANDLE);
        for (auto& semaphore : renderFinishedSemaphores_) {
            result = vkCreateSemaphore(device_, &semaphoreInfo, nullptr, &semaphore);
            if (result != VK_SUCCESS) {
                SetStatus("ERROR: present semaphore " + std::to_string(result));
                return false;
            }
        }
        VkFenceCreateInfo fenceInfo{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        result = vkCreateFence(device_, &fenceInfo, nullptr, &inFlightFence_);
        if (result != VK_SUCCESS) {
            SetStatus("ERROR: render fence " + std::to_string(result));
            return false;
        }
        return true;
    }

    static VkClearColorValue Color(float r, float g, float b, float a = 1.0f) {
        VkClearColorValue value{};
        value.float32[0] = r;
        value.float32[1] = g;
        value.float32[2] = b;
        value.float32[3] = a;
        return value;
    }

    void FillRect(VkCommandBuffer commandBuffer, int x, int y, int width, int height,
                  const VkClearColorValue& color) {
        if (width <= 0 || height <= 0) return;
        const int maxW = static_cast<int>(extent_.width);
        const int maxH = static_cast<int>(extent_.height);
        x = std::max(0, std::min(maxW, x));
        y = std::max(0, std::min(maxH, y));
        width = std::max(0, std::min(maxW - x, width));
        height = std::max(0, std::min(maxH - y, height));
        if (width == 0 || height == 0) return;

        VkClearAttachment attachment{};
        attachment.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        attachment.colorAttachment = 0;
        attachment.clearValue.color = color;

        VkClearRect rect{};
        rect.rect.offset = {x, y};
        rect.rect.extent = {static_cast<uint32_t>(width), static_cast<uint32_t>(height)};
        rect.baseArrayLayer = 0;
        rect.layerCount = 1;
        vkCmdClearAttachments(commandBuffer, 1, &attachment, 1, &rect);
    }

    void DrawEye(VkCommandBuffer cmd, int eye, int xOffset, int eyeWidth,
                 float yaw, float pitch, int selected) {
        const int h = static_cast<int>(extent_.height);
        const float eyeSign = eye == 0 ? -1.0f : 1.0f;
        const int parallax = static_cast<int>(eyeSign * 7.0f + yaw * 9.0f);
        const int verticalShift = static_cast<int>(pitch * 5.0f);

        // Horizon and floor bands provide an immediate stereo-view sanity check.
        FillRect(cmd, xOffset, 0, eyeWidth, h,
                 Color(0.018f, 0.035f, 0.065f));
        FillRect(cmd, xOffset, h / 2, eyeWidth, h / 2,
                 Color(0.025f, 0.055f, 0.078f));
        FillRect(cmd, xOffset, h * 48 / 100, eyeWidth, h / 150,
                 Color(0.16f, 0.48f, 0.67f));

        const int margin = eyeWidth / 10;
        const int topY = h / 9 + verticalShift;
        const int panelX = xOffset + margin + parallax;
        const int panelW = eyeWidth - 2 * margin;
        const int panelH = h * 48 / 100;

        FillRect(cmd, panelX, topY, panelW, panelH,
                 Color(0.045f, 0.085f, 0.135f));
        FillRect(cmd, panelX, topY, panelW, std::max(2, h / 220),
                 Color(0.18f, 0.54f, 0.75f));

        // Three floating content cards.
        const int cardGap = std::max(4, eyeWidth / 55);
        const int cardY = topY + h * 15 / 100;
        const int cardH = h * 20 / 100;
        const int cardW = (panelW - 2 * cardGap) / 3;
        for (int i = 0; i < 3; ++i) {
            const bool active = (i == selected % 3);
            const float blue = active ? 0.24f : 0.10f;
            FillRect(cmd, panelX + i * (cardW + cardGap), cardY,
                     cardW, cardH, Color(blue, 0.20f + (active ? 0.13f : 0.0f),
                                         0.29f + (active ? 0.20f : 0.0f)));
            FillRect(cmd, panelX + i * (cardW + cardGap), cardY,
                     cardW, std::max(2, h / 260),
                     active ? Color(0.40f, 0.78f, 0.98f) : Color(0.20f, 0.36f, 0.48f));
        }

        // Bottom navigation strip; one of five positions is highlighted.
        const int navY = h * 74 / 100;
        const int navX = xOffset + eyeWidth / 12 + parallax / 2;
        const int navW = eyeWidth * 5 / 6;
        const int navH = h * 9 / 100;
        const int navGap = std::max(2, eyeWidth / 100);
        const int itemW = (navW - navGap * 4) / 5;
        FillRect(cmd, navX, navY, navW, navH, Color(0.035f, 0.070f, 0.105f));
        for (int i = 0; i < 5; ++i) {
            const bool active = i == selected;
            FillRect(cmd, navX + i * (itemW + navGap), navY + h / 180,
                     itemW, navH - h / 90,
                     active ? Color(0.08f, 0.32f, 0.48f)
                            : Color(0.075f, 0.12f, 0.17f));
        }
    }

    void RecordCommandBuffer(VkCommandBuffer commandBuffer, uint32_t imageIndex) {
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(commandBuffer, &begin);

        VkClearValue clear{};
        clear.color = Color(0.015f, 0.025f, 0.045f);
        VkRenderPassBeginInfo renderBegin{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        renderBegin.renderPass = renderPass_;
        renderBegin.framebuffer = framebuffers_[imageIndex];
        renderBegin.renderArea.offset = {0, 0};
        renderBegin.renderArea.extent = extent_;
        renderBegin.clearValueCount = 1;
        renderBegin.pClearValues = &clear;
        vkCmdBeginRenderPass(commandBuffer, &renderBegin, VK_SUBPASS_CONTENTS_INLINE);

        Pose pose;
        int selected;
        {
            std::lock_guard<std::mutex> lock(dataMutex_);
            pose = pose_;
            selected = menuIndex_;
        }

        const float norm = std::max(0.0001f,
            std::sqrt(pose.x * pose.x + pose.y * pose.y + pose.z * pose.z + pose.w * pose.w));
        const float qx = pose.x / norm;
        const float qy = pose.y / norm;
        const float qz = pose.z / norm;
        const float qw = pose.w / norm;
        const float sinPitch = std::max(-1.0f, std::min(1.0f, 2.0f * (qw * qx - qz * qy)));
        const float pitch = std::asin(sinPitch);
        const float yaw = std::atan2(2.0f * (qw * qy + qx * qz),
                                     1.0f - 2.0f * (qx * qx + qy * qy));

        const int leftWidth = static_cast<int>(extent_.width / 2);
        const int rightWidth = static_cast<int>(extent_.width) - leftWidth;
        DrawEye(commandBuffer, 0, 0, leftWidth, yaw, pitch, selected);
        DrawEye(commandBuffer, 1, leftWidth, rightWidth, yaw, pitch, selected);

        vkCmdEndRenderPass(commandBuffer);
        vkEndCommandBuffer(commandBuffer);
    }

    void RenderLoop() {
        while (running_.load()) {
            VkResult result = vkWaitForFences(device_, 1, &inFlightFence_, VK_TRUE, UINT64_MAX);
            if (result != VK_SUCCESS) {
                SetStatus("ERROR: wait fence " + std::to_string(result));
                break;
            }

            uint32_t imageIndex = 0;
            result = vkAcquireNextImageKHR(device_, swapchain_, UINT64_MAX,
                                           imageAvailable_, VK_NULL_HANDLE, &imageIndex);
            if (result == VK_ERROR_OUT_OF_DATE_KHR) {
                SetStatus("SURFACE CHANGED: restart the app");
                break;
            }
            if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
                SetStatus("ERROR: acquire image " + std::to_string(result));
                break;
            }

            vkResetFences(device_, 1, &inFlightFence_);
            vkResetCommandBuffer(commandBuffers_[imageIndex], 0);
            RecordCommandBuffer(commandBuffers_[imageIndex], imageIndex);

            VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
            VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
            submit.waitSemaphoreCount = 1;
            submit.pWaitSemaphores = &imageAvailable_;
            submit.pWaitDstStageMask = &waitStage;
            submit.commandBufferCount = 1;
            submit.pCommandBuffers = &commandBuffers_[imageIndex];
            submit.signalSemaphoreCount = 1;
            submit.pSignalSemaphores = &renderFinishedSemaphores_[imageIndex];
            result = vkQueueSubmit(queue_, 1, &submit, inFlightFence_);
            if (result != VK_SUCCESS) {
                SetStatus("ERROR: queue submit " + std::to_string(result));
                break;
            }

            VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
            present.waitSemaphoreCount = 1;
            present.pWaitSemaphores = &renderFinishedSemaphores_[imageIndex];
            present.swapchainCount = 1;
            present.pSwapchains = &swapchain_;
            present.pImageIndices = &imageIndex;
            result = vkQueuePresentKHR(queue_, &present);
            if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR) {
                SetStatus("SURFACE CHANGED: restart the app");
                break;
            }
            if (result != VK_SUCCESS) {
                SetStatus("ERROR: present " + std::to_string(result));
                break;
            }
        }
        if (device_ != VK_NULL_HANDLE) vkDeviceWaitIdle(device_);
    }

    void DestroyVulkan() {
        if (device_ != VK_NULL_HANDLE) vkDeviceWaitIdle(device_);
        if (device_ != VK_NULL_HANDLE) {
            if (inFlightFence_ != VK_NULL_HANDLE) vkDestroyFence(device_, inFlightFence_, nullptr);
            if (imageAvailable_ != VK_NULL_HANDLE) vkDestroySemaphore(device_, imageAvailable_, nullptr);
            for (VkSemaphore semaphore : renderFinishedSemaphores_) {
                if (semaphore != VK_NULL_HANDLE) vkDestroySemaphore(device_, semaphore, nullptr);
            }
            for (VkFramebuffer framebuffer : framebuffers_) {
                if (framebuffer != VK_NULL_HANDLE) vkDestroyFramebuffer(device_, framebuffer, nullptr);
            }
            if (commandPool_ != VK_NULL_HANDLE) vkDestroyCommandPool(device_, commandPool_, nullptr);
            if (renderPass_ != VK_NULL_HANDLE) vkDestroyRenderPass(device_, renderPass_, nullptr);
            for (VkImageView view : imageViews_) {
                if (view != VK_NULL_HANDLE) vkDestroyImageView(device_, view, nullptr);
            }
            if (swapchain_ != VK_NULL_HANDLE) vkDestroySwapchainKHR(device_, swapchain_, nullptr);
            vkDestroyDevice(device_, nullptr);
        }
        if (surface_ != VK_NULL_HANDLE && instance_ != VK_NULL_HANDLE) {
            vkDestroySurfaceKHR(instance_, surface_, nullptr);
        }
        if (instance_ != VK_NULL_HANDLE) vkDestroyInstance(instance_, nullptr);

        device_ = VK_NULL_HANDLE;
        surface_ = VK_NULL_HANDLE;
        instance_ = VK_NULL_HANDLE;
        swapchain_ = VK_NULL_HANDLE;
        renderPass_ = VK_NULL_HANDLE;
        commandPool_ = VK_NULL_HANDLE;
        imageAvailable_ = VK_NULL_HANDLE;
        renderFinishedSemaphores_.clear();
        inFlightFence_ = VK_NULL_HANDLE;
        images_.clear();
        imageViews_.clear();
        framebuffers_.clear();
        commandBuffers_.clear();
    }

    void ThreadMain() {
        if (!InitializeVulkan()) {
            LOGE("Vulkan initialization failed: %s", Status().c_str());
            DestroyVulkan();
            return;
        }
        LOGI("Vulkan renderer started (%ux%u)", extent_.width, extent_.height);
        RenderLoop();
        DestroyVulkan();
        LOGI("Vulkan renderer stopped");
    }
};

std::mutex gRendererMutex;
Renderer* gRenderer = nullptr;

} // namespace

extern "C" JNIEXPORT void JNICALL
Java_com_orbitos_NativeBridge_start(JNIEnv* env, jclass, jobject surface) {
    std::lock_guard<std::mutex> lock(gRendererMutex);
    if (gRenderer != nullptr) {
        gRenderer->Stop();
        delete gRenderer;
        gRenderer = nullptr;
    }
    ANativeWindow* window = ANativeWindow_fromSurface(env, surface);
    if (window == nullptr) {
        LOGE("ANativeWindow_fromSurface returned null");
        return;
    }
    gRenderer = new Renderer(window);
    gRenderer->Start();
}

extern "C" JNIEXPORT void JNICALL
Java_com_orbitos_NativeBridge_stop(JNIEnv*, jclass) {
    Renderer* renderer = nullptr;
    {
        std::lock_guard<std::mutex> lock(gRendererMutex);
        renderer = gRenderer;
        gRenderer = nullptr;
    }
    if (renderer != nullptr) {
        renderer->Stop();
        delete renderer;
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_orbitos_NativeBridge_setHeadPose(JNIEnv*, jclass, jfloat x, jfloat y, jfloat z, jfloat w) {
    std::lock_guard<std::mutex> lock(gRendererMutex);
    if (gRenderer != nullptr) gRenderer->SetPose(x, y, z, w);
}

extern "C" JNIEXPORT void JNICALL
Java_com_orbitos_NativeBridge_setMenuIndex(JNIEnv*, jclass, jint index) {
    std::lock_guard<std::mutex> lock(gRendererMutex);
    if (gRenderer != nullptr) gRenderer->SetMenuIndex(index);
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_orbitos_NativeBridge_getStatus(JNIEnv* env, jclass) {
    std::string status = "NATIVE STATUS: NOT STARTED";
    {
        std::lock_guard<std::mutex> lock(gRendererMutex);
        if (gRenderer != nullptr) status = gRenderer->Status();
    }
    return env->NewStringUTF(status.c_str());
}
