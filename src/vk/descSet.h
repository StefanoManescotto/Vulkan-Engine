#pragma once

#include "vk/GPUImage.h"
#include "vk/descriptorSetBuilder.h"

#include "volk.h"
#include <vulkan/vulkan_core.h>

class DescSet {
public:
    void updateUniformDescriptors(const uint32_t binding, const VkBuffer buffer, const size_t range, const uint32_t offset, const uint32_t elemNumber=1);
    void updateTextureDescriptors(const uint32_t binding, const GPUImage* gpuImages, const VkSampler* samplers, const size_t imageCount);
    void destroyDescriptors();

    void bind(VkCommandBuffer cmd, VkPipelineBindPoint bindPoint, VkPipelineLayout pLayout, const uint32_t firstSet=0);

    VkDescriptorSetLayout getLayout() { return m_layout; }
private:
    VkDevice m_device;

    VkDescriptorSet m_set;
    VkDescriptorSetLayout m_layout;
    VkDescriptorPool m_pool;

friend DescriptorSetBuilder;
};
