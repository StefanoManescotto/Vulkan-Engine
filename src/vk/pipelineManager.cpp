#include "pipelineManager.h"
#include "vk/pipeline.h"
#include <fmt/base.h>
#include <stdexcept>
#include <vulkan/vulkan_core.h>

uint32_t PipelineManager::getOrCreatePipeline(const PipelineKey& key) {
    auto it = m_lookup.find(key);
    if (it != m_lookup.end()) {
        return it->second;
    }

    PipelineConfig pipelineConfig;
    getDefaultConfigs(pipelineConfig);

    for (Shader s : key.shaders){
        pipelineConfig.shaderStages.push_back( VkPipelineShaderStageCreateInfo {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = s.stage,
            .module = s.module,
            .pName = "main"
        });
    }

    pipelineConfig.renderingInfo = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
        .colorAttachmentCount = 1,
        .pColorAttachmentFormats = &key.colorAttachmentFormat,
        .depthAttachmentFormat = key.depthAttachmentFormat,
        .stencilAttachmentFormat = VK_FORMAT_UNDEFINED,
    };

    pipelineConfig.depthStencilInfo.depthTestEnable = key.enableDepthTest;
    pipelineConfig.depthStencilInfo.depthWriteEnable = key.enableDepthWrite;
    
    pipelineConfig.colorBlendAttachment.blendEnable = key.enableBlending;
    if(key.enableBlending) {
        pipelineConfig.colorBlendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
        pipelineConfig.colorBlendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        pipelineConfig.colorBlendAttachment.colorBlendOp = VK_BLEND_OP_ADD;
        pipelineConfig.colorBlendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        pipelineConfig.colorBlendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
        pipelineConfig.colorBlendAttachment.alphaBlendOp = VK_BLEND_OP_ADD;
        pipelineConfig.colorBlendAttachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                                        VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    }
    
    if(!key.enableCullMode) {
        pipelineConfig.rasterizationInfo.cullMode = VK_CULL_MODE_NONE;
    }

    return createPipeline(pipelineConfig, key);
}

uint32_t PipelineManager::createPipeline(const PipelineConfig& config, const PipelineKey& key) {
    Pipeline newPipeline;

    VkPipelineVertexInputStateCreateInfo vertInputInfo {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO
    };

    VkPipelineInputAssemblyStateCreateInfo inputAssemblyInfo = config.inputAssemblyInfo;
    VkPipelineDepthStencilStateCreateInfo depthStencilInfo = config.depthStencilInfo;
    VkPipelineViewportStateCreateInfo viewportInfo = config.viewportInfo;
    VkPipelineRasterizationStateCreateInfo rasterInfo = config.rasterizationInfo;
    VkPipelineMultisampleStateCreateInfo multiSampleInfo = config.multisampleInfo;
    VkPipelineColorBlendStateCreateInfo blendInfo = config.colorBlendInfo;
    VkPipelineDynamicStateCreateInfo dynamicStateInfo = config.dynamicStateInfo; // Enable dynamic state

    // structure required for dynamic rendering
    VkPipelineRenderingCreateInfo renderInfo = config.renderingInfo;

    // Create the graphics pipeline
    VkGraphicsPipelineCreateInfo pipelineInfo {
        .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .pNext = &renderInfo,
        .stageCount = static_cast<uint32_t>(config.shaderStages.size()),
        .pStages = config.shaderStages.data(),
        .pVertexInputState = &vertInputInfo,
        .pInputAssemblyState = &inputAssemblyInfo,
        .pViewportState = &viewportInfo,
        .pRasterizationState = &rasterInfo,
        .pMultisampleState = &multiSampleInfo,
        .pDepthStencilState = &depthStencilInfo,
        .pColorBlendState = &blendInfo,
        .pDynamicState = &dynamicStateInfo,
        .layout = key.pLayout,
        .renderPass = VK_NULL_HANDLE,
    };
    if (vkCreateGraphicsPipelines(m_device, nullptr, 1, &pipelineInfo, nullptr, &newPipeline.handle) != VK_SUCCESS) {
        throw std::runtime_error("Error creating the pipeline");
    }

    newPipeline.pipelineLayout = key.pLayout;
    m_layouts.insert(key.pLayout);

    uint32_t index = static_cast<uint32_t>(m_pipelines.size());
    m_pipelines.push_back(newPipeline);
    m_lookup[key] = index;

    return m_pipelines.size() - 1;
}

void PipelineManager::destroyPipelines() {
    for (Pipeline& p : m_pipelines) {
        if (p.handle != VK_NULL_HANDLE) {
            vkDestroyPipeline(m_device, p.handle, nullptr);
            p.handle = VK_NULL_HANDLE;
        }
    }
    m_pipelines.clear();

    for (auto l : m_layouts) {
        if (l != VK_NULL_HANDLE) {
            vkDestroyPipelineLayout(m_device, l, nullptr);
        }
    }
    m_layouts.clear();
}
