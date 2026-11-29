#include "descSet.h"

void DescSet::updateUniformDescriptors(const uint32_t binding, const VkBuffer buffer, size_t range, uint32_t offset, const uint32_t elemNumber) {
    VkDescriptorBufferInfo bufferDescriptor {
        .buffer = buffer,
        .offset = offset,
        .range = range
    };

    VkWriteDescriptorSet descSetWrite { 
        .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
        .dstSet = m_set,
        .dstBinding = binding,
        .dstArrayElement = 0,
        .descriptorCount = elemNumber,
        .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
        .pBufferInfo = &bufferDescriptor 
    };
    vkUpdateDescriptorSets(m_device, 1, &descSetWrite, 0, nullptr);
}

void DescSet::updateTextureDescriptors(const uint32_t binding, const GPUImage* gpuImages, const VkSampler* samplers, const size_t imageCount) {
    std::vector<VkDescriptorImageInfo> imageDescriptors;
    imageDescriptors.reserve(imageCount);

    for (size_t i = 0; i < imageCount; i++) {
        imageDescriptors.push_back({
            .sampler = samplers[i],
            .imageView = gpuImages[i].imageView,
            .imageLayout = gpuImages[i].currentLayout 
        });
    }

    VkWriteDescriptorSet descSetWrite { 
        .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
        .pNext = nullptr,
        .dstSet = m_set,
        .dstBinding = binding,
        .dstArrayElement = 0,
        .descriptorCount = static_cast<uint32_t>(imageDescriptors.size()),
        .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        .pImageInfo = imageDescriptors.data(),
        .pBufferInfo = nullptr,
        .pTexelBufferView = nullptr
    };
    vkUpdateDescriptorSets(m_device, 1, &descSetWrite, 0, nullptr);
}

void DescSet::bind(VkCommandBuffer cmd, VkPipelineBindPoint bindPoint, VkPipelineLayout pLayout, const uint32_t firstSet) {
    vkCmdBindDescriptorSets(cmd, bindPoint, pLayout, firstSet, 1, &m_set, 0, nullptr);
}

void DescSet::destroyDescriptors(){
    vkDestroyDescriptorPool(m_device, m_pool, nullptr);
    vkDestroyDescriptorSetLayout(m_device, m_layout, nullptr);
}
