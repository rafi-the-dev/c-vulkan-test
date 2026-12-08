#pragma once

#include <volk.h>
#ifndef GLFW_INCLUDE_NONE
#define GLFW_INCLUDE_NONE
#endif
#include <GLFW/glfw3.h>
#include <stdbool.h>
#include <vk_mem_alloc.h>

// Shared renderer state. These are all available to your other .c files.
extern GLFWwindow *window;
extern VkInstance instance;
extern VkSurfaceKHR surface;
extern VkPhysicalDevice physicalDevice;
extern VkDevice device;
extern uint32_t graphicsQueueFamily;
extern VkQueue graphicsQueue;

extern VkSwapchainKHR swapchain;
extern VkFormat swapchainFormat;
extern VkExtent2D swapchainExtent;
extern uint32_t swapchainImageCount;
extern VkImage *swapchainImages;
extern VkImageView *swapchainImageViews;
extern uint32_t imageIndex;

extern VkCommandPool commandPool;
extern VkCommandBuffer commandBuffer;
extern VkSemaphore imageAvailable;
extern VkSemaphore *renderFinished;
extern VkFence frameFence;

extern VmaAllocator allocator;

void initVulkan(void);
bool beginFrame(void);
void endFrame(void);
void destroyVulkan(void);

#ifdef VULKAN_SETUP_IMPLEMENTATION

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The actual storage. Compiled exactly once.
GLFWwindow *window;
VkInstance instance;
VkSurfaceKHR surface;
VkPhysicalDevice physicalDevice;
VkDevice device;
VmaAllocator allocator;
uint32_t graphicsQueueFamily;
VkQueue graphicsQueue;

VkSwapchainKHR swapchain;
VkFormat swapchainFormat;
VkExtent2D swapchainExtent;
uint32_t swapchainImageCount;
VkImage *swapchainImages;
VkImageView *swapchainImageViews;
uint32_t imageIndex;

VkCommandPool commandPool;
VkCommandBuffer commandBuffer;
VkSemaphore imageAvailable;
VkSemaphore *renderFinished;
VkFence frameFence;

static bool framebufferResized;

static bool createAllocator(void) {
    VmaVulkanFunctions functions = {
        .vkGetInstanceProcAddr = vkGetInstanceProcAddr,
        .vkGetDeviceProcAddr = vkGetDeviceProcAddr,
    };

    VmaAllocatorCreateInfo info = {
        .instance = instance,
        .physicalDevice = physicalDevice,
        .device = device,
        .pVulkanFunctions = &functions,
        .vulkanApiVersion = VK_API_VERSION_1_3,
    };

    VkResult result = vmaCreateAllocator(&info, &allocator);
    if(result != VK_SUCCESS) {
        fprintf(stderr, "vmaCreateAllocator failed: %d\n", (int)result);
        return false;
    }
    return true;
}

static void vkCheck(VkResult result, const char *call) {
    if(result != VK_SUCCESS) {
        fprintf(stderr, "%s failed (VkResult %d)\n", call, (int)result);
        exit(EXIT_FAILURE);
    }
}

#define VK_CHECK(call) vkCheck((call), #call)

static void vulkanFail(const char *message) {
    fprintf(stderr, "%s\n", message);
    exit(EXIT_FAILURE);
}

static void *vkAllocate(size_t count, size_t size) {
    void *p = calloc(count, size);
    if(!p) {
        vulkanFail("CPU allocation failed");
    }
    return p;
}

static void framebufferResize(GLFWwindow *w, int width, int height) {
    (void)w;
    (void)width;
    (void)height;
    framebufferResized = true;
}

static void createWindowAndInstance(void) {
    if(!glfwInit()) {
        vulkanFail("glfwInit failed");
    }
    VK_CHECK(volkInitialize());

    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    window = glfwCreateWindow(960, 540, "C Vulkan", NULL, NULL);
    if(!window) {
        vulkanFail("glfwCreateWindow failed");
    }
    glfwSetFramebufferSizeCallback(window, framebufferResize);

    uint32_t count = 0;
    const char **extensions = glfwGetRequiredInstanceExtensions(&count);
    if(!extensions) {
        vulkanFail("GLFW could not get Vulkan window extensions");
    }

    VkApplicationInfo appInfo = {
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName = "C Vulkan",
        .apiVersion = VK_API_VERSION_1_3,
    };
    VkInstanceCreateInfo info = {
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pApplicationInfo = &appInfo,
        .enabledExtensionCount = count,
        .ppEnabledExtensionNames = extensions,
    };
    VK_CHECK(vkCreateInstance(&info, NULL, &instance));
    volkLoadInstance(instance);
    VK_CHECK(glfwCreateWindowSurface(instance, window, NULL, &surface));
}

static bool hasSwapchainExtension(VkPhysicalDevice gpu) {
    uint32_t count = 0;
    VK_CHECK(vkEnumerateDeviceExtensionProperties(gpu, NULL, &count, NULL));
    if(count == 0) {
        return false;
    }

    VkExtensionProperties *extensions = vkAllocate(count, sizeof *extensions);
    VK_CHECK(
        vkEnumerateDeviceExtensionProperties(gpu, NULL, &count, extensions));

    bool found = false;
    for(uint32_t i = 0; i < count; ++i) {
        if(strcmp(extensions[i].extensionName,
                  VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0) {
            found = true;
            break;
        }
    }

    free(extensions);
    return found;
}

static uint32_t chooseQueueFamily(VkPhysicalDevice gpu) {
    uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &count, NULL);
    if(count == 0) {
        return UINT32_MAX;
    }

    VkQueueFamilyProperties *families = vkAllocate(count, sizeof *families);
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &count, families);

    uint32_t selected = UINT32_MAX;
    for(uint32_t i = 0; i < count; ++i) {
        if(families[i].queueCount == 0 ||
           !(families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) {
            continue;
        }

        VkBool32 presents = VK_FALSE;
        VK_CHECK(
            vkGetPhysicalDeviceSurfaceSupportKHR(gpu, i, surface, &presents));
        if(presents) {
            selected = i;
            break;
        }
    }

    free(families);
    return selected;
}

static void createDevice(void) {
    uint32_t count = 0;
    VK_CHECK(vkEnumeratePhysicalDevices(instance, &count, NULL));
    if(count == 0) {
        vulkanFail("No Vulkan GPU found");
    }

    VkPhysicalDevice *gpus = vkAllocate(count, sizeof *gpus);
    VK_CHECK(vkEnumeratePhysicalDevices(instance, &count, gpus));
    int bestScore = -1;

    for(uint32_t i = 0; i < count; ++i) {
        VkPhysicalDevice gpu = gpus[i];
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(gpu, &props);
        if(props.apiVersion < VK_API_VERSION_1_3 ||
           !hasSwapchainExtension(gpu)) {
            continue;
        }

        VkPhysicalDeviceVulkan13Features vk13 = {
            .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
        };
        VkPhysicalDeviceFeatures2 features = {
            .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
            .pNext = &vk13,
        };
        vkGetPhysicalDeviceFeatures2(gpu, &features);
        if(!vk13.dynamicRendering || !vk13.synchronization2) {
            continue;
        }

        uint32_t family = chooseQueueFamily(gpu);
        if(family == UINT32_MAX) {
            continue;
        }

        int score =
            props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 2 : 1;
        if(score > bestScore) {
            bestScore = score;
            physicalDevice = gpu;
            graphicsQueueFamily = family;
        }
    }
    free(gpus);

    if(!physicalDevice) {
        vulkanFail(
            "Need a Vulkan 1.3 GPU with one graphics/present queue family");
    }

    const float priority = 1.0f;
    VkDeviceQueueCreateInfo queueInfo = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
        .queueFamilyIndex = graphicsQueueFamily,
        .queueCount = 1,
        .pQueuePriorities = &priority,
    };
    VkPhysicalDeviceVulkan13Features enabled = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
        .dynamicRendering = VK_TRUE,
        .synchronization2 = VK_TRUE,
    };
    const char *extensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    VkDeviceCreateInfo info = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
        .pNext = &enabled,
        .queueCreateInfoCount = 1,
        .pQueueCreateInfos = &queueInfo,
        .enabledExtensionCount = 1,
        .ppEnabledExtensionNames = extensions,
    };
    VK_CHECK(vkCreateDevice(physicalDevice, &info, NULL, &device));
    volkLoadDevice(device);
    vkGetDeviceQueue(device, graphicsQueueFamily, 0, &graphicsQueue);

    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(physicalDevice, &props);
    printf("GPU: %s\n", props.deviceName);
}

static VkSemaphore newSemaphore(void) {
    VkSemaphore semaphore;
    VkSemaphoreCreateInfo info = {.sType =
                                      VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    VK_CHECK(vkCreateSemaphore(device, &info, NULL, &semaphore));
    return semaphore;
}

static VkSurfaceFormatKHR chooseSurfaceFormat(void) {
    uint32_t count = 0;
    VK_CHECK(vkGetPhysicalDeviceSurfaceFormatsKHR(physicalDevice, surface,
                                                  &count, NULL));
    if(count == 0) {
        vulkanFail("No Vulkan surface formats");
    }

    VkSurfaceFormatKHR *formats = vkAllocate(count, sizeof *formats);
    VK_CHECK(vkGetPhysicalDeviceSurfaceFormatsKHR(physicalDevice, surface,
                                                  &count, formats));

    VkSurfaceFormatKHR chosen = formats[0];
    for(uint32_t i = 0; i < count; ++i) {
        if(formats[i].format == VK_FORMAT_B8G8R8A8_SRGB &&
           formats[i].colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
            chosen = formats[i];
            break;
        }
    }
    free(formats);
    return chosen;
}

static uint32_t clampExtent(uint32_t value, uint32_t min, uint32_t max) {
    return value < min ? min : (value > max ? max : value);
}

static void createSwapchain(int width, int height) {
    VkSurfaceCapabilitiesKHR caps;
    VK_CHECK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physicalDevice, surface,
                                                       &caps));
    if(!(caps.supportedUsageFlags & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)) {
        vulkanFail("Surface does not support rendering to swapchain images");
    }

    VkSurfaceFormatKHR format = chooseSurfaceFormat();
    swapchainFormat = format.format;
    swapchainExtent = caps.currentExtent;
    if(swapchainExtent.width == UINT32_MAX) {
        swapchainExtent.width =
            clampExtent((uint32_t)width, caps.minImageExtent.width,
                        caps.maxImageExtent.width);
        swapchainExtent.height =
            clampExtent((uint32_t)height, caps.minImageExtent.height,
                        caps.maxImageExtent.height);
    }

    uint32_t count = caps.minImageCount + 1;
    if(caps.maxImageCount != 0 && count > caps.maxImageCount) {
        count = caps.maxImageCount;
    }

    VkCompositeAlphaFlagBitsKHR alpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    for(uint32_t bit = 1; bit <= VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
        bit <<= 1) {
        if(caps.supportedCompositeAlpha & bit) {
            alpha = (VkCompositeAlphaFlagBitsKHR)bit;
            break;
        }
    }

    VkSwapchainCreateInfoKHR info = {
        .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
        .surface = surface,
        .minImageCount = count,
        .imageFormat = swapchainFormat,
        .imageColorSpace = format.colorSpace,
        .imageExtent = swapchainExtent,
        .imageArrayLayers = 1,
        .imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
        .imageSharingMode = VK_SHARING_MODE_EXCLUSIVE,
        .preTransform = caps.currentTransform,
        .compositeAlpha = alpha,
        .presentMode = VK_PRESENT_MODE_FIFO_KHR,
        .clipped = VK_TRUE,
    };
    VK_CHECK(vkCreateSwapchainKHR(device, &info, NULL, &swapchain));
    VK_CHECK(
        vkGetSwapchainImagesKHR(device, swapchain, &swapchainImageCount, NULL));

    swapchainImages = vkAllocate(swapchainImageCount, sizeof *swapchainImages);
    VK_CHECK(vkGetSwapchainImagesKHR(device, swapchain, &swapchainImageCount,
                                     swapchainImages));
    swapchainImageViews =
        vkAllocate(swapchainImageCount, sizeof *swapchainImageViews);
    renderFinished = vkAllocate(swapchainImageCount, sizeof *renderFinished);

    for(uint32_t i = 0; i < swapchainImageCount; ++i) {
        VkImageViewCreateInfo view = {
            .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
            .image = swapchainImages[i],
            .viewType = VK_IMAGE_VIEW_TYPE_2D,
            .format = swapchainFormat,
            .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
        };
        VK_CHECK(
            vkCreateImageView(device, &view, NULL, &swapchainImageViews[i]));
        renderFinished[i] = newSemaphore();
    }
}

static void destroySwapchain(void) {
    for(uint32_t i = 0; i < swapchainImageCount; ++i) {
        vkDestroySemaphore(device, renderFinished[i], NULL);
        vkDestroyImageView(device, swapchainImageViews[i], NULL);
    }
    free(renderFinished);
    free(swapchainImageViews);
    free(swapchainImages);
    vkDestroySwapchainKHR(device, swapchain, NULL);

    renderFinished = NULL;
    swapchainImageViews = NULL;
    swapchainImages = NULL;
    swapchain = VK_NULL_HANDLE;
    swapchainImageCount = 0;
}

static bool rebuildSwapchain(void) {
    int width = 0;
    int height = 0;
    while(!glfwWindowShouldClose(window)) {
        glfwGetFramebufferSize(window, &width, &height);
        if(width > 0 && height > 0) {
            VK_CHECK(vkDeviceWaitIdle(device));
            if(swapchain) {
                destroySwapchain();
            }
            createSwapchain(width, height);
            framebufferResized = false;
            return true;
        }
        glfwWaitEvents();
    }
    return false;
}

static void createCommands(void) {
    VkCommandPoolCreateInfo pool = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
        .queueFamilyIndex = graphicsQueueFamily,
    };
    VK_CHECK(vkCreateCommandPool(device, &pool, NULL, &commandPool));

    VkCommandBufferAllocateInfo allocation = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool = commandPool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = 1,
    };
    VK_CHECK(vkAllocateCommandBuffers(device, &allocation, &commandBuffer));

    imageAvailable = newSemaphore();
    VkFenceCreateInfo fence = {
        .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
        .flags = VK_FENCE_CREATE_SIGNALED_BIT,
    };
    VK_CHECK(vkCreateFence(device, &fence, NULL, &frameFence));
}

static void transitionImage(bool toColor) {
    VkImageMemoryBarrier2 barrier = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
        .srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
        .srcAccessMask = toColor ? 0 : VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
        .dstStageMask = toColor
                            ? VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT
                            : VK_PIPELINE_STAGE_2_NONE,
        .dstAccessMask = toColor ? VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT : 0,
        .oldLayout = toColor ? VK_IMAGE_LAYOUT_UNDEFINED
                             : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .newLayout = toColor ? VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL
                             : VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = swapchainImages[imageIndex],
        .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
    };
    VkDependencyInfo dependency = {
        .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
        .imageMemoryBarrierCount = 1,
        .pImageMemoryBarriers = &barrier,
    };
    vkCmdPipelineBarrier2(commandBuffer, &dependency);
}

void initVulkan(void) {
    createWindowAndInstance();
    createDevice();
    createCommands();
    rebuildSwapchain();
    if(!createAllocator()) {
        vulkanFail("Could not initialize VMA");
    }
}

bool beginFrame(void) {
    if(framebufferResized && !rebuildSwapchain()) {
        return false;
    }

    VK_CHECK(vkWaitForFences(device, 1, &frameFence, VK_TRUE, UINT64_MAX));
    VkResult acquired =
        vkAcquireNextImageKHR(device, swapchain, 1000000000ULL, imageAvailable,
                              VK_NULL_HANDLE, &imageIndex);
    if(acquired == VK_ERROR_OUT_OF_DATE_KHR) {
        framebufferResized = true;
        return false;
    }
    if(acquired == VK_TIMEOUT || acquired == VK_NOT_READY) {
        return false;
    }
    if(acquired == VK_SUBOPTIMAL_KHR) {
        framebufferResized = true;
    } else {
        VK_CHECK(acquired);
    }

    VK_CHECK(vkResetCommandBuffer(commandBuffer, 0));
    VkCommandBufferBeginInfo begin = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };
    VK_CHECK(vkBeginCommandBuffer(commandBuffer, &begin));
    transitionImage(true);

    VkRenderingAttachmentInfo color = {
        .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
        .imageView = swapchainImageViews[imageIndex],
        .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
        .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
        .clearValue.color.float32 = {0.015f, 0.04f, 0.09f, 1.0f},
    };
    VkRect2D area = {.extent = swapchainExtent};
    VkRenderingInfo rendering = {
        .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
        .renderArea = area,
        .layerCount = 1,
        .colorAttachmentCount = 1,
        .pColorAttachments = &color,
    };
    vkCmdBeginRendering(commandBuffer, &rendering);

    VkViewport viewport = {
        .width = (float)swapchainExtent.width,
        .height = (float)swapchainExtent.height,
        .maxDepth = 1.0f,
    };
    vkCmdSetViewport(commandBuffer, 0, 1, &viewport);
    vkCmdSetScissor(commandBuffer, 0, 1, &area);
    return true;
}

void endFrame(void) {
    vkCmdEndRendering(commandBuffer);
    transitionImage(false);
    VK_CHECK(vkEndCommandBuffer(commandBuffer));

    VkSemaphoreSubmitInfo wait = {
        .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
        .semaphore = imageAvailable,
        .stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
    };
    VkCommandBufferSubmitInfo command = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO,
        .commandBuffer = commandBuffer,
    };
    VkSemaphoreSubmitInfo signal = {
        .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
        .semaphore = renderFinished[imageIndex],
        .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
    };
    VkSubmitInfo2 submit = {
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
        .waitSemaphoreInfoCount = 1,
        .pWaitSemaphoreInfos = &wait,
        .commandBufferInfoCount = 1,
        .pCommandBufferInfos = &command,
        .signalSemaphoreInfoCount = 1,
        .pSignalSemaphoreInfos = &signal,
    };

    VK_CHECK(vkResetFences(device, 1, &frameFence));
    VK_CHECK(vkQueueSubmit2(graphicsQueue, 1, &submit, frameFence));

    VkPresentInfoKHR present = {
        .sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
        .waitSemaphoreCount = 1,
        .pWaitSemaphores = &renderFinished[imageIndex],
        .swapchainCount = 1,
        .pSwapchains = &swapchain,
        .pImageIndices = &imageIndex,
    };
    VkResult result = vkQueuePresentKHR(graphicsQueue, &present);
    if(result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR) {
        framebufferResized = true;
    } else {
        VK_CHECK(result);
    }
}

void destroyVulkan(void) {
    VK_CHECK(vkDeviceWaitIdle(device));
    if(swapchain) {
        destroySwapchain();
    }
    vkDestroyFence(device, frameFence, NULL);
    vkDestroySemaphore(device, imageAvailable, NULL);
    vkDestroyCommandPool(device, commandPool, NULL);
    vkDestroyDevice(device, NULL);
    vkDestroySurfaceKHR(instance, surface, NULL);
    vkDestroyInstance(instance, NULL);
    glfwDestroyWindow(window);
    glfwTerminate();
}

#undef VK_CHECK

#endif
