#pragma once

#include <volk.h>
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

    std::vector<VkDescriptorSetLayoutBinding> m_bindings;
    std::vector<VkDescriptorBindingFlags> m_flags;
};
