#include <map>

#include "utils.h"
#include "vk/descSet.h"
#include "vk/descriptorSetBuilder.h"

DescriptorSetBuilder::DescriptorSetBuilder(VkDevice device) {
    m_device = device;
}

DescriptorSetBuilder& DescriptorSetBuilder::addBinding(uint32_t bindingNumber, VkDescriptorType type, 
    uint32_t descCount, VkShaderStageFlags shaderStage, VkDescriptorBindingFlags bindingFlags) {
    
    m_bindings.push_back(
        VkDescriptorSetLayoutBinding {
            .binding = bindingNumber,
            .descriptorType = type,
            .descriptorCount = descCount,
            .stageFlags = shaderStage,
            .pImmutableSamplers = nullptr
        }
    );

    m_flags.push_back(bindingFlags);

    return *this;
}

void DescriptorSetBuilder::build(DescSet& dSet) {
    dSet.m_device = m_device;

    std::map<VkDescriptorType, size_t> typeCount;
    for(VkDescriptorSetLayoutBinding b : m_bindings) {
        auto it = typeCount.find(b.descriptorType);
        if(it != typeCount.end()) {
            it->second += b.descriptorCount;
        } else {
            typeCount[b.descriptorType] = b.descriptorCount;
        }
    }

    std::vector<VkDescriptorPoolSize> poolSizes;
    for(const auto& [type, count] : typeCount) {
        poolSizes.push_back(
            VkDescriptorPoolSize {
                .type = type,
                .descriptorCount = static_cast<uint32_t>(count),
            }
        );
    }

    VkDescriptorPoolCreateInfo poolInfo {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
        .pNext = nullptr,
        .flags = VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT,
        .maxSets = 1,
        .poolSizeCount = static_cast<uint32_t>(poolSizes.size()),
        .pPoolSizes = poolSizes.data()
    };
    
    VK_CHECK( vkCreateDescriptorPool(m_device, &poolInfo, nullptr, &dSet.m_pool) );

    VkDescriptorSetLayoutBindingFlagsCreateInfo flagsInfo {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO,
        .pNext = nullptr,
        .bindingCount = static_cast<uint32_t>(m_flags.size()),
        .pBindingFlags = m_flags.data()
    };

    VkDescriptorSetLayoutCreateInfo layoutInfo {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .pNext = &flagsInfo,
        .flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT,
        .bindingCount = static_cast<uint32_t>(m_bindings.size()),
        .pBindings = m_bindings.data()
    };
    VK_CHECK( vkCreateDescriptorSetLayout(m_device, &layoutInfo, nullptr, &dSet.m_layout) );

    VkDescriptorSetAllocateInfo descSetAllocInfo {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
        .pNext = nullptr,
        .descriptorPool = dSet.m_pool,
        .descriptorSetCount = 1,
        .pSetLayouts = &dSet.m_layout,
    };
    VK_CHECK( vkAllocateDescriptorSets(m_device, &descSetAllocInfo, &dSet.m_set) );
}
