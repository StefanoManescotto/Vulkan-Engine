//
// Created by stefano on 28/07/26.
//

#include "render/renderer.h"

#include <alloca.h>
#include <glm/gtc/type_ptr.hpp>
#include <imgui/imgui_internal.h>
#include <stdexcept>
#include <vulkan/vulkan_core.h>

#include "render/mainRenderSystem.h"
#include "render/toneMapPass.h"
#include "scene/camera.h"
#include "scene/gpuLight.h"
#include "scene/imGuiManager.h"
#include "scene/textureSystem.h"
#include "vk/GPUImage.h"
#include "vk/VulkanContext.h"
#include "vk/commandContext.h"
#include "vk/descriptorSetBuilder.h"
#include "vk/device.h"
#include "scene/scene.h"
#include "vk/gpuBuffer.h"
#include "vk/swapchain.h"
#include "window.h"
#include "vk/GPUImageSystem.h"
#include "utils.h"

void Renderer::init(const Device* device, const VmaAllocator* allocator, const Window* window, size_t maxNodes) {
    m_device = device;
    m_allocator = allocator;

    m_pipelineManager.init(device->handle());

    swapchain.create(m_device->handle(), m_device->getPhysicalDevice(), *allocator);
    swapchain.createSwapchain(window->getSurface(), config);

    cmdContext.init(m_device->handle(), m_device->getGraphicsQueue(), m_device->getGraphicsQueueIndex());

    initImages();

    FrameResources& res = m_frameResources[0];
    if (!m_device->supportSwapchainFormat(config.imageFormat)) {
        throw std::runtime_error("Requested swapchain format is not supported by the surface");
    }
    if (!m_device->supportFormat(res.depthImage.config.format, VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT)) {
        throw std::runtime_error("Requested depth format is not supported by the device");
    }

    createSyncResources();
    m_shaderManager.init(m_device->handle());

    m_shaderManager.addShader("shader.vert", shaderc_vertex_shader, "vertexShader");
    m_shaderManager.addShader("shader.frag", shaderc_fragment_shader, "fragmentShader");
    MainPipelineContext pCtx {
    res.colorImage.config.format,
    res.depthImage.config.format,
        m_shaderManager.getShaderModule("vertexShader"),
        m_shaderManager.getShaderModule("fragmentShader")
    };

    createCommandBuffer();

    createIndirectDrawBuffers(maxNodes);

    TextureSystem::createDescriptorSets(device->handle(), m_texStorage);
    m_frameLayout.globalSetLayout = m_texStorage.globalDSLayout;
    m_frameLayout.framePushConstant = {
        .stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, // Stages accessing the PC
        .offset = 0,
        .size = sizeof(FrameConstants)
    };

    std::array<VkDescriptorSetLayout, 2> dsLayouts{m_texStorage.globalDSLayout, res.cameraSet.getLayout()};
    VkPipelineLayoutCreateInfo pipelineLayoutInfo = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = dsLayouts.size(),
        .pSetLayouts = dsLayouts.data(),
        .pushConstantRangeCount = 1,
        .pPushConstantRanges = &m_frameLayout.framePushConstant
    };
    VK_CHECK( vkCreatePipelineLayout(device->handle(), &pipelineLayoutInfo, nullptr, &m_frameLayout.defaultPipelineLayout) );


    m_tonePass.init(m_device, m_shaderManager, m_pipelineManager, m_frameResources[0].ds.getDescLayout());
}

void Renderer::initImages() {
    GPUImageConfig imgConfig;
    imgConfig.extent = swapchain.getSwapchainExtent();
    VulkanCtx ctx = {.device = m_device->handle(), .allocator = *m_allocator};
    for (FrameResources& res : m_frameResources) {
        // GPUImageConfig geometryImage = GPUImageConfig::ColorAttachment(swapchain.getSwapchainExtent(), VK_FORMAT_B8G8R8A8_SRGB);
        // geometryImage.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        GPUImageSystem::allocateImage(ctx, GPUImageConfig::ColorAttachment(swapchain.getSwapchainExtent(), VK_FORMAT_B8G8R8A8_SRGB), res.colorImage);
        GPUImageSystem::allocateImage(ctx, GPUImageConfig::ColorAttachment(swapchain.getSwapchainExtent(), VK_FORMAT_R16G16B16A16_SFLOAT), res.geometryImage);
        GPUImageSystem::allocateImage(ctx, GPUImageConfig::DepthAttachment(swapchain.getSwapchainExtent(), VK_FORMAT_D32_SFLOAT), res.depthImage);
    }
}

bool Renderer::createIndirectDrawBuffers(size_t maxNodes) {
	for (auto &res : m_frameResources) {
		// indirect drawing buffer
		const size_t indirectBuffByteSize = maxNodes * sizeof(VkDrawIndexedIndirectCommand);
		res.indirectDrawBuffer = gpuBuffer::createBuffer({.device = m_device->handle(), .allocator = *m_allocator}, 
        indirectBuffByteSize, VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, VMA_MEMORY_USAGE_AUTO, true);

		// map indirect draw buffer
		void* indBuffPtr = nullptr;
		VK_CHECK( vmaMapMemory(*m_allocator, res.indirectDrawBuffer.allocation, &indBuffPtr) );
		res.indirectDrawPtr = reinterpret_cast<VkDrawIndexedIndirectCommand *>(indBuffPtr);

		// render item buffer (per-draw data)
		const size_t renderItemByteSize = maxNodes * sizeof(RenderItem);
		res.renderItemBuffer = gpuBuffer::createBuffer({.device = m_device->handle(), .allocator = *m_allocator}, renderItemByteSize, 
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, VMA_MEMORY_USAGE_AUTO, true);

		// map indirect draw buffer
		void* riBuffPtr = nullptr;
		VK_CHECK( vmaMapMemory(*m_allocator, res.renderItemBuffer.allocation, &riBuffPtr) );
		res.renderItemPtr = reinterpret_cast<RenderItem *>(riBuffPtr);
	}
	return true;
}

bool Renderer::beginFrame(const Window* window) {
    if (requireSwapchainRecreate) {
        uint32_t width = window->getWidth();
        uint32_t height = window->getHeight();
        if (width == 0 || height == 0) {
            return false; 
        }

        vkDeviceWaitIdle(m_device->handle());
        destroySyncResourcesImages();

        config.configExtent = { .width = width, .height = height };
        swapchain.recreateSwapchain(window->getSurface(), config);
        requireSwapchainRecreate = false;
        initImages();
    }
    
    const uint32_t frameResIndex = frameIndex++ % MaxFramesInFlight;
    const uint64_t signalValue = nextSignalValue++;
    const uint64_t waitValue = signalValue - MaxFramesInFlight;

    VkSemaphoreWaitInfo waitInfo {
        .sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO,
        .semaphoreCount = 1,
        .pSemaphores = &timelineSemaphore,
        .pValues = &waitValue
    };
    vkWaitSemaphores(m_device->handle(), &waitInfo, UINT64_MAX);

    currentFrameRes = m_frameResources[frameResIndex];
    currentFrameRes.signalValue = signalValue;
    vkResetCommandPool(m_device->handle(), currentFrameRes.commandPool, 0);
    
    VkSemaphore imageAcquireSemaphore = currentFrameRes.imageAcquiredSemaphore;
    VkResult acquireResult = vkAcquireNextImageKHR(m_device->handle(), swapchain.handle(), UINT64_MAX, imageAcquireSemaphore, VK_NULL_HANDLE,
                                                    &currentFrameRes.imageIndex);

    // handle resize and out-of-date images, may need swapchain recreate
    if (acquireResult == VK_ERROR_OUT_OF_DATE_KHR) {
        requireSwapchainRecreate = true;
        return false;
    } else if (acquireResult == VK_SUBOPTIMAL_KHR) {
        requireSwapchainRecreate = true;
    }

    return true;
}

void Renderer::endFrame() {
    VkSemaphoreSubmitInfo imageAcquireWaitInfo {
        .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
        .semaphore = currentFrameRes.imageAcquiredSemaphore,
        .stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT // wait before drawing to image
    };

    // signal that the image can be presented
    std::vector<VkSemaphoreSubmitInfo> semaphoreSignals {
        {
            // render work completion signal
            .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
            .semaphore = swapchain.getRenderSemaphore(currentFrameRes.imageIndex),
            .stageMask = VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT
        },
        {
            // entire frame is completed (timeline)
            .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
            .semaphore = timelineSemaphore,
            .value = currentFrameRes.signalValue,
            .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT
        }
    };
    VkCommandBufferSubmitInfo cmdSubmitInfo {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO,
        .commandBuffer = currentFrameRes.commandBuffer,
    };
    VkSubmitInfo2 submitInfo {
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
        .waitSemaphoreInfoCount = 1,
        .pWaitSemaphoreInfos = &imageAcquireWaitInfo, // ensure the image is ready
        .commandBufferInfoCount = 1,
        .pCommandBufferInfos = &cmdSubmitInfo,
        .signalSemaphoreInfoCount = static_cast<uint32_t>(semaphoreSignals.size()),
        .pSignalSemaphoreInfos = semaphoreSignals.data()
    };
    vkQueueSubmit2(m_device->getGraphicsQueue(), 1, &submitInfo, VK_NULL_HANDLE);

    // present the image
    VkPresentInfoKHR presentInfo{
        .sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
        .waitSemaphoreCount = 1,
        .pWaitSemaphores = swapchain.getPRenderSemaphore(currentFrameRes.imageIndex), // render work completed semaphore
        .swapchainCount = 1,
        .pSwapchains = swapchain.pHandle(),
        .pImageIndices = &currentFrameRes.imageIndex,
        .pResults = nullptr
    };

    VkResult presentResult = vkQueuePresentKHR(m_device->getGraphicsQueue(), &presentInfo);
    if(presentResult == VK_SUBOPTIMAL_KHR){
        requireSwapchainRecreate = true;
    }
}

void Renderer::renderFrame(const Window* window, Scene& scene, GPUBufferVec& buffers, ImGuiManager& guiManager) {
    if (!beginFrame(window)) {
        return;
    }
    gpuBuffer::mapCopyBufferData(*m_allocator, currentFrameRes.cameraBuffer, 0, 
        glm::value_ptr(scene.camera.transform.getPosition()), sizeof(glm::vec3));

    if(scene.lightsDirtyFrames){
        const size_t lightsDataBytes = scene.gpuLights.size() * sizeof(GPULight);
        gpuBuffer::mapCopyBufferData(*m_allocator, currentFrameRes.lightsBuffer, 0, 
            scene.gpuLights.data(), lightsDataBytes);
        scene.lightsDirtyFrames--;
    }

    VkCommandBufferBeginInfo cmdBeginInfo {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT
    };
    vkBeginCommandBuffer(currentFrameRes.commandBuffer, &cmdBeginInfo);

    MainRenderContext mainRenderCtx {
        .cmd = currentFrameRes.commandBuffer,
        .extent = swapchain.getSwapchainExtent(),
        
        .scene = &scene,

        .colorImage = &currentFrameRes.geometryImage,
        .depthImage = &currentFrameRes.depthImage,

        .indirectDrawPtr = currentFrameRes.indirectDrawPtr,
        .renderItemPtr = currentFrameRes.renderItemPtr,

        .buffers = &buffers,
        .renderItemBuffer = &currentFrameRes.renderItemBuffer,
        .indirectDrawBuffer = &currentFrameRes.indirectDrawBuffer,
        
        .lightsBuffer = &currentFrameRes.lightsBuffer,

        .cameraSet = &currentFrameRes.cameraSet,
    };
    m_mainRenderSystem.render2(mainRenderCtx, m_texStorage, m_pipelineManager);

    ToneMapContext toneContext {
        .cmd = currentFrameRes.commandBuffer,
        .extent = swapchain.getSwapchainExtent(),
        .colorImage = &currentFrameRes.colorImage,
        .sceneImage = &currentFrameRes.geometryImage,
        .ds = &currentFrameRes.ds
    };
    m_tonePass.render(m_pipelineManager, toneContext);

    GuiPassCtx guiCtx {
        .cmd = currentFrameRes.commandBuffer,
        .extent = swapchain.getSwapchainExtent(),
        .colorImage = &currentFrameRes.colorImage,
        .guiManager = &guiManager,
        .scene = &scene,
        .nDraws = m_mainRenderSystem.getDrawsCount()
    };
    m_guiPass.render(guiCtx);

    // GPUImageSystem::transitionLayout(ctx.colorImage, ctx.cmd, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, 
    //     VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkImageMemoryBarrier2 barriers[3] = {
        {
            .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
            .srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
            .srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
            .dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT,
            .dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT,
            .oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            .newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            .image = currentFrameRes.colorImage.image,
            .subresourceRange {
                .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                .baseMipLevel = 0,
                .levelCount = 1,
                .baseArrayLayer = 0,
                .layerCount = 1,
            }
        },
    {
            .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
            .srcStageMask = VK_PIPELINE_STAGE_2_NONE,
            .srcAccessMask = VK_ACCESS_2_NONE,
            .dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT,
            .dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
            .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
            .newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            .image = swapchain.getSwapchainImage(currentFrameRes.imageIndex),
            .subresourceRange {
                .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                .baseMipLevel = 0,
                .levelCount = 1,
                .baseArrayLayer = 0,
                .layerCount = 1,
            }
        },
    };

    VkDependencyInfo presentDepInfo {
        .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
        .imageMemoryBarrierCount = 2,
        .pImageMemoryBarriers = barriers
    };
    vkCmdPipelineBarrier2(currentFrameRes.commandBuffer, &presentDepInfo);

    VkExtent2D extent = swapchain.getSwapchainExtent();
    GPUImageSystem::copyImageToImage(currentFrameRes.commandBuffer, currentFrameRes.colorImage.image, swapchain.getSwapchainImage(currentFrameRes.imageIndex),
                            extent, extent);

    VkImageMemoryBarrier2 presentBarrier = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
        .srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT,
        .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
        .dstStageMask = VK_PIPELINE_STAGE_2_NONE,
        // nothing is waiting, but the cache is flushed and layout is transition
        .dstAccessMask = 0,
        .oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        .newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
        .image = swapchain.getSwapchainImage(currentFrameRes.imageIndex),
        .subresourceRange {
            .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
            .baseMipLevel = 0,
            .levelCount = 1,
            .baseArrayLayer = 0,
            .layerCount = 1,
        }
    };
    presentDepInfo = {
        .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
        .imageMemoryBarrierCount = 1,
        .pImageMemoryBarriers = &presentBarrier
    };
    vkCmdPipelineBarrier2(currentFrameRes.commandBuffer, &presentDepInfo);

    vkEndCommandBuffer(currentFrameRes.commandBuffer);

    endFrame();
}

void Renderer::createCommandBuffer() {
    for (FrameResources &res : m_frameResources) {
        VkCommandPoolCreateInfo poolInfo {
            .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
            .queueFamilyIndex = m_device->getGraphicsQueueIndex()
        };
        if (vkCreateCommandPool(m_device->handle(), &poolInfo, nullptr, &res.commandPool) != VK_SUCCESS) {
            throw std::runtime_error("Failed to create command pool");
        }

        // create the command buffer for this frame
        VkCommandBufferAllocateInfo cmdAllocInfo {
            .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
            .commandPool = res.commandPool,
            .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
            .commandBufferCount = 1,
        };

        if (vkAllocateCommandBuffers(m_device->handle(), &cmdAllocInfo, &res.commandBuffer) != VK_SUCCESS) {
            throw std::runtime_error("Unable to allocate command buffer");
        }
    }
}

void Renderer::createSyncResources() {
    VkSemaphoreTypeCreateInfo semaphoreTypeInfo {
        .sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO,
        .semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE,
        .initialValue = MaxFramesInFlight
    };
    VkSemaphoreCreateInfo timelineSemaphoreInfo {
        .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,
        .pNext = &semaphoreTypeInfo
    };
    if (vkCreateSemaphore(m_device->handle(), &timelineSemaphoreInfo, nullptr, &timelineSemaphore) != VK_SUCCESS) {
        throw std::runtime_error("Unable to create the timeline semaphore");
    }

    for (FrameResources &res : m_frameResources) {
        // create the binary semaphores
        VkSemaphoreCreateInfo semaphoreInfo{.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        if (vkCreateSemaphore(m_device->handle(), &semaphoreInfo, nullptr, &res.imageAcquiredSemaphore) != VK_SUCCESS) {
            throw std::runtime_error("Error creating the per-frame image-acquire semaphore");
        }

        DescriptorConfig dsConfigs {
            .type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
            .count = 1,
            .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT,
        };
        res.ds.createDescriptorSetsImages(m_device->handle(), 1, dsConfigs);


        DescriptorSetBuilder dsBuilder {m_device->handle()};
        dsBuilder.addBinding(0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, 
            VK_SHADER_STAGE_FRAGMENT_BIT, VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT);
        dsBuilder.build(res.cameraSet);
        

        res.cameraBuffer = gpuBuffer::createBuffer({.device = m_device->handle(), .allocator = *m_allocator}, 
            sizeof(glm::vec3), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, VMA_MEMORY_USAGE_AUTO, true);
        res.cameraSet.updateUniformDescriptors(0, res.cameraBuffer.buffer, sizeof(glm::vec3), 0);
        
        size_t lightsBuffSize = sizeof(GPULight) * 128; // HACK: change max lights number (128)
        res.lightsBuffer = gpuBuffer::createBuffer({.device = m_device->handle(), .allocator = *m_allocator}, 
            lightsBuffSize, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, VMA_MEMORY_USAGE_AUTO, true);
    }
}

void Renderer::recreateSwapchain() {
    requireSwapchainRecreate = true;
}

void Renderer::clearTextureStorage() {
    vkDeviceWaitIdle(m_device->handle());
    VulkanCtx ctx = {.device = m_device->handle(), .allocator = *m_allocator};

    for(GPUImage& g : m_texStorage.gpuImages){
        GPUImageSystem::destroyImage(ctx, g);
    }
    for(VkSampler& s : m_texStorage.samplers){
        vkDestroySampler(m_device->handle(), s, nullptr);
    }
    m_texStorage.gpuImages.clear();
    m_texStorage.samplers.clear();
}

void Renderer::destroyRenderer() {
    vkDeviceWaitIdle(m_device->handle());

    VulkanCtx ctx = {.device = m_device->handle(), .allocator = *m_allocator};

    vkDestroyDescriptorPool(m_device->handle(), m_texStorage.descPool, nullptr);
    vkDestroyDescriptorSetLayout(m_device->handle(), m_texStorage.globalDSLayout, nullptr);
    clearTextureStorage();

    cmdContext.destroy();

    // frame / sync object cleanup
    if (timelineSemaphore) {
        vkDestroySemaphore(m_device->handle(), timelineSemaphore, nullptr);
    }

    for (auto& res : m_frameResources) {
        vkDestroySemaphore(m_device->handle(), res.imageAcquiredSemaphore, nullptr);
        vkDestroyCommandPool(m_device->handle(), res.commandPool, nullptr); // destroys buffers implicitly

        GPUImageSystem::destroyImage(ctx, res.colorImage);
        GPUImageSystem::destroyImage(ctx, res.depthImage);
        GPUImageSystem::destroyImage(ctx, res.geometryImage);

        vkDestroySampler(m_device->handle(), res.geometrySampler, nullptr);
        res.ds.destroyDescriptors();
        res.cameraSet.destroyDescriptors();

        vmaDestroyBuffer(*m_allocator, res.cameraBuffer.buffer, res.cameraBuffer.allocation);
        vmaDestroyBuffer(*m_allocator, res.lightsBuffer.buffer, res.lightsBuffer.allocation);

        vmaUnmapMemory(*m_allocator, res.indirectDrawBuffer.allocation);
        vmaDestroyBuffer(*m_allocator, res.indirectDrawBuffer.buffer, res.indirectDrawBuffer.allocation);

        vmaUnmapMemory(*m_allocator, res.renderItemBuffer.allocation);
        vmaDestroyBuffer(*m_allocator, res.renderItemBuffer.buffer, res.renderItemBuffer.allocation);
    }

    m_mainRenderSystem.destroyRenderSystem();
    m_tonePass.destroyRenderSystem();

    m_pipelineManager.destroyPipelines();
    m_shaderManager.destroyShaders();

    swapchain.destroySwapchain();
}

void Renderer::destroySyncResourcesImages() {
    VulkanCtx ctx = {.device = m_device->handle(), .allocator = *m_allocator};
    for (auto& res : m_frameResources) {
        GPUImageSystem::destroyImage(ctx, res.colorImage);
        GPUImageSystem::destroyImage(ctx, res.depthImage);
        GPUImageSystem::destroyImage(ctx, res.geometryImage);
    }
}
