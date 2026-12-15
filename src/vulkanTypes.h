#pragma once

#include <volk.h>
#include <vulkan/vulkan_core.h>

class Device;
class Swapchain;

struct VulkanCore {
    Device& device;
    VkInstance instance;
    Swapchain& swapchain;
};
