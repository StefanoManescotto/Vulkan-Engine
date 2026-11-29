#pragma once

// #include "vk/descSet.h"
#include "volk.h"
#include <vector>

class DescSet;

class DescriptorSetBuilder {
public:
    DescriptorSetBuilder(VkDevice device);

    DescriptorSetBuilder& addBinding(uint32_t bindingNumber, VkDescriptorType type, 
        uint32_t descCount, VkShaderStageFlags shaderStage, VkDescriptorBindingFlags bindingFlags);
    void build(DescSet& dSet);
private:
    VkDevice m_device;

    size_t dsCount = 0;

    std::vector<VkDescriptorSetLayoutBinding> bindings;
    std::vector<VkDescriptorBindingFlags> flags;

    friend DescSet;
};
