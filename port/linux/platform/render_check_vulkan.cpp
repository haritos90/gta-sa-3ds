// $GTASA_PORT_RENDER_CHECK for the Vulkan backend (#4718): window_sdl2.cpp's PortWindowRenderCheck with
// $GTASA_RENDERER=vulkan in a build that has the backend. The game's window made for Vulkan, the instance with the window's extensions, the
// device the renderer would take (Vulkan 1.3, a queue that draws and presents, VK_KHR_push_descriptor, dynamic
// rendering: rq/vulkan/RQVKDevice.cpp's Open), its swapchain, and one frame cleared and presented; exits with 0 if all
// of it worked. No game files needed. CI runs it on Mesa's lavapipe (.github/workflows/linux-port.yml).
#include "platform.h"

#include <vulkan/vulkan.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <vector>
#include "portlog.h"  // PortLog: the ports' log, written by its own thread (#5733)

namespace {

bool Ok(VkResult result, const char *what)
{
    if (result == VK_SUCCESS)
        return true;
    PortLogError("render check: %s failed (%d)\n", what, (int)result);
    return false;
}

struct Check
{
    VkInstance instance;
    VkSurfaceKHR surface;
    VkPhysicalDevice physical;
    VkDevice device;
    VkSwapchainKHR swapchain;
    VkCommandPool pool;
    VkSemaphore acquired, drawn;
    VkFence fence;
    std::vector<VkImageView> views;
    uint32_t family;

    Check()
        : instance(0), surface(0), physical(0), device(0),
          swapchain(0), pool(0), acquired(0), drawn(0),
          fence(0), family(0)
    {
    }

    ~Check()
    {
        if (device)
        {
            vkDeviceWaitIdle(device);
            for (size_t i = 0; i < views.size(); i++)
                vkDestroyImageView(device, views[i], NULL);
            if (fence)
                vkDestroyFence(device, fence, NULL);
            if (acquired)
                vkDestroySemaphore(device, acquired, NULL);
            if (drawn)
                vkDestroySemaphore(device, drawn, NULL);
            if (pool)
                vkDestroyCommandPool(device, pool, NULL);
            if (swapchain)
                vkDestroySwapchainKHR(device, swapchain, NULL);
            vkDestroyDevice(device, NULL);
        }
        if (surface)
            vkDestroySurfaceKHR(instance, surface, NULL);
        if (instance)
            vkDestroyInstance(instance, NULL);
    }

    bool HasExtension(VkPhysicalDevice candidate, const char *name)
    {
        uint32_t count = 0;
        vkEnumerateDeviceExtensionProperties(candidate, NULL, &count, NULL);
        std::vector<VkExtensionProperties> extensions(count);
        vkEnumerateDeviceExtensionProperties(candidate, NULL, &count, extensions.data());
        for (uint32_t i = 0; i < count; i++)
        {
            if (!strcmp(extensions[i].extensionName, name))
                return true;
        }
        return false;
    }

    bool Run()
    {
        unsigned numExtensions = 0;
        if (!PortWindowVulkanInstanceExtensions(&numExtensions, NULL))
        {
            PortLogInfo("render check: the window has no Vulkan instance extensions\n");
            return false;
        }
        std::vector<const char *> extensions(numExtensions);
        PortWindowVulkanInstanceExtensions(&numExtensions, extensions.data());
        VkApplicationInfo application = {VK_STRUCTURE_TYPE_APPLICATION_INFO};
        application.pApplicationName = "gta_sa render check";
        application.apiVersion = VK_API_VERSION_1_3;
        VkInstanceCreateInfo instanceInfo = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        instanceInfo.pApplicationInfo = &application;
        instanceInfo.enabledExtensionCount = numExtensions;
        instanceInfo.ppEnabledExtensionNames = extensions.data();
        if (!Ok(vkCreateInstance(&instanceInfo, NULL, &instance), "vkCreateInstance"))
            return false;
        if (!PortWindowCreateVulkanSurface(instance, &surface))
            return false;

        // as the renderer's Open: the first device with Vulkan 1.3, a queue that draws and presents, and
        // VK_KHR_push_descriptor ($GTASA_PORT_VULKAN_DEVICE picks one by its number); each listed
        uint32_t numDevices = 0;
        vkEnumeratePhysicalDevices(instance, &numDevices, NULL);
        std::vector<VkPhysicalDevice> devices(numDevices);
        vkEnumeratePhysicalDevices(instance, &numDevices, devices.data());
        const char *wanted = getenv("GTASA_PORT_VULKAN_DEVICE");
        VkPhysicalDeviceProperties properties;
        memset(&properties, 0, sizeof(properties));
        for (uint32_t i = 0; i < numDevices; i++)
        {
            VkPhysicalDeviceProperties candidate;
            vkGetPhysicalDeviceProperties(devices[i], &candidate);
            PortLogInfo("render check: Vulkan device %u: %s, Vulkan %u.%u.%u\n", i, candidate.deviceName,
                        VK_API_VERSION_MAJOR(candidate.apiVersion), VK_API_VERSION_MINOR(candidate.apiVersion),
                        VK_API_VERSION_PATCH(candidate.apiVersion));
            if (physical || (wanted && (uint32_t)atoi(wanted) != i) || candidate.apiVersion < VK_API_VERSION_1_3 ||
                !HasExtension(devices[i], VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME))
                continue;
            uint32_t numFamilies = 0;
            vkGetPhysicalDeviceQueueFamilyProperties(devices[i], &numFamilies, NULL);
            std::vector<VkQueueFamilyProperties> families(numFamilies);
            vkGetPhysicalDeviceQueueFamilyProperties(devices[i], &numFamilies, families.data());
            for (uint32_t f = 0; f < numFamilies && !physical; f++)
            {
                VkBool32 presents = VK_FALSE;
                vkGetPhysicalDeviceSurfaceSupportKHR(devices[i], f, surface, &presents);
                if ((families[f].queueFlags & VK_QUEUE_GRAPHICS_BIT) && presents)
                {
                    physical = devices[i];
                    family = f;
                    properties = candidate;
                }
            }
        }
        if (!physical)
        {
            PortLogInfo("render check: no Vulkan 1.3 device with push descriptors that draws to the window\n");
            return false;
        }
        VkPhysicalDeviceDriverProperties driver = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
        VkPhysicalDeviceProperties2 properties2 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
        properties2.pNext = &driver;
        vkGetPhysicalDeviceProperties2(physical, &properties2);
        PortLogInfo("render check: Vulkan renderer: %s\n", properties.deviceName);
        PortLogInfo("render check: Vulkan version: %u.%u.%u, driver %s %s\n",
                    VK_API_VERSION_MAJOR(properties.apiVersion), VK_API_VERSION_MINOR(properties.apiVersion),
                    VK_API_VERSION_PATCH(properties.apiVersion), driver.driverName, driver.driverInfo);

        float priority = 1.0f;
        VkDeviceQueueCreateInfo queueInfo = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        queueInfo.queueFamilyIndex = family;
        queueInfo.queueCount = 1;
        queueInfo.pQueuePriorities = &priority;
        VkPhysicalDeviceVulkan13Features features13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
        features13.dynamicRendering = VK_TRUE;
        const char *deviceExtensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME, VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME};
        VkDeviceCreateInfo deviceInfo = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        deviceInfo.pNext = &features13;
        deviceInfo.queueCreateInfoCount = 1;
        deviceInfo.pQueueCreateInfos = &queueInfo;
        deviceInfo.enabledExtensionCount = 2;
        deviceInfo.ppEnabledExtensionNames = deviceExtensions;
        if (!Ok(vkCreateDevice(physical, &deviceInfo, NULL, &device), "vkCreateDevice"))
            return false;
        VkQueue queue;
        vkGetDeviceQueue(device, family, 0, &queue);

        VkSurfaceCapabilitiesKHR caps;
        if (!Ok(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical, surface, &caps), "surface capabilities"))
            return false;
        uint32_t numFormats = 0;
        vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface, &numFormats, NULL);
        if (!numFormats)
        {
            PortLogInfo("render check: the surface has no formats\n");
            return false;
        }
        std::vector<VkSurfaceFormatKHR> formats(numFormats);
        vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface, &numFormats, formats.data());
        VkExtent2D extent = caps.currentExtent;
        if (extent.width == 0xffffffff)
        {
            int width, height;
            PortWindowGetDrawableSize(&width, &height);
            extent.width = width;
            extent.height = height;
        }
        VkSwapchainCreateInfoKHR swapInfo = {VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        swapInfo.surface = surface;
        swapInfo.minImageCount = caps.maxImageCount && caps.minImageCount + 1 > caps.maxImageCount
                                     ? caps.maxImageCount
                                     : caps.minImageCount + 1;
        swapInfo.imageFormat = formats[0].format;
        swapInfo.imageColorSpace = formats[0].colorSpace;
        swapInfo.imageExtent = extent;
        swapInfo.imageArrayLayers = 1;
        swapInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        swapInfo.preTransform = caps.currentTransform;
        swapInfo.compositeAlpha = (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR)
                                      ? VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR
                                      : VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
        swapInfo.presentMode = VK_PRESENT_MODE_FIFO_KHR;
        swapInfo.clipped = VK_TRUE;
        if (!Ok(vkCreateSwapchainKHR(device, &swapInfo, NULL, &swapchain), "vkCreateSwapchainKHR"))
            return false;
        uint32_t numImages = 0;
        vkGetSwapchainImagesKHR(device, swapchain, &numImages, NULL);
        std::vector<VkImage> images(numImages);
        vkGetSwapchainImagesKHR(device, swapchain, &numImages, images.data());
        for (uint32_t i = 0; i < numImages; i++)
        {
            VkImageViewCreateInfo view = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            view.image = images[i];
            view.viewType = VK_IMAGE_VIEW_TYPE_2D;
            view.format = swapInfo.imageFormat;
            view.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            view.subresourceRange.levelCount = 1;
            view.subresourceRange.layerCount = 1;
            VkImageView imageView;
            if (!Ok(vkCreateImageView(device, &view, NULL, &imageView), "vkCreateImageView"))
                return false;
            views.push_back(imageView);
        }

        // one frame: the image cleared to black by a dynamic rendering's load, and presented
        VkCommandPoolCreateInfo poolInfo = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        poolInfo.queueFamilyIndex = family;
        VkSemaphoreCreateInfo semaphoreInfo = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        VkFenceCreateInfo fenceInfo = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        if (!Ok(vkCreateCommandPool(device, &poolInfo, NULL, &pool), "vkCreateCommandPool") ||
            !Ok(vkCreateSemaphore(device, &semaphoreInfo, NULL, &acquired), "vkCreateSemaphore") ||
            !Ok(vkCreateSemaphore(device, &semaphoreInfo, NULL, &drawn), "vkCreateSemaphore") ||
            !Ok(vkCreateFence(device, &fenceInfo, NULL, &fence), "vkCreateFence"))
            return false;
        VkCommandBufferAllocateInfo allocate = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        allocate.commandPool = pool;
        allocate.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocate.commandBufferCount = 1;
        VkCommandBuffer cmd;
        if (!Ok(vkAllocateCommandBuffers(device, &allocate, &cmd), "vkAllocateCommandBuffers"))
            return false;
        uint32_t index;
        if (!Ok(vkAcquireNextImageKHR(device, swapchain, UINT64_MAX, acquired, 0, &index),
                "vkAcquireNextImageKHR"))
            return false;
        VkCommandBufferBeginInfo begin = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(cmd, &begin);
        VkImageMemoryBarrier barrier = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        barrier.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        barrier.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = images[index];
        barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        barrier.subresourceRange.levelCount = 1;
        barrier.subresourceRange.layerCount = 1;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                             VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 0, NULL, 0, NULL, 1, &barrier);
        VkRenderingAttachmentInfo color = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        color.imageView = views[index];
        color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        color.clearValue.color.float32[3] = 1.0f;
        VkRenderingInfo rendering = {VK_STRUCTURE_TYPE_RENDERING_INFO};
        rendering.renderArea.extent = extent;
        rendering.layerCount = 1;
        rendering.colorAttachmentCount = 1;
        rendering.pColorAttachments = &color;
        vkCmdBeginRendering(cmd, &rendering);
        vkCmdEndRendering(cmd);
        barrier.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        barrier.dstAccessMask = 0;
        barrier.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                             0, 0, NULL, 0, NULL, 1, &barrier);
        if (!Ok(vkEndCommandBuffer(cmd), "vkEndCommandBuffer"))
            return false;
        VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkSubmitInfo submit = {VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.waitSemaphoreCount = 1;
        submit.pWaitSemaphores = &acquired;
        submit.pWaitDstStageMask = &waitStage;
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &cmd;
        submit.signalSemaphoreCount = 1;
        submit.pSignalSemaphores = &drawn;
        if (!Ok(vkQueueSubmit(queue, 1, &submit, fence), "vkQueueSubmit"))
            return false;
        VkPresentInfoKHR present = {VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        present.waitSemaphoreCount = 1;
        present.pWaitSemaphores = &drawn;
        present.swapchainCount = 1;
        present.pSwapchains = &swapchain;
        present.pImageIndices = &index;
        VkResult presented = vkQueuePresentKHR(queue, &present);
        if (presented != VK_SUBOPTIMAL_KHR && !Ok(presented, "vkQueuePresentKHR"))
            return false;
        if (!Ok(vkWaitForFences(device, 1, &fence, VK_TRUE, 10000000000ull), "vkWaitForFences"))
            return false;
        int pixelWidth, pixelHeight;
        PortWindowGetDrawableSize(&pixelWidth, &pixelHeight);
        PortLogInfo("render check: swapchain %ux%u of %u images (format %d), drawable %dx%d\n", extent.width,
                    extent.height, numImages, (int)swapInfo.imageFormat, pixelWidth, pixelHeight);
        return true;
    }
};

}  // namespace

int PortWindowVulkanRenderCheck()
{
    if (!PortWindowInitialise())
        return 1;
    bool ok = false;
    if (PortWindowCreate("gtasa-pc render check", 640, 480, false))
    {
        Check check;
        ok = check.Run();
    }
    PortWindowDestroy();
    PortWindowShutdown();
    PortLogInfo("render check: %s\n", ok ? "ok" : "failed");
    return ok ? 0 : 1;
}
