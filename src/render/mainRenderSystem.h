//
// Created by stefano on 28/07/26.
//

#pragma once

#include "scene/scene.h"
#include "scene/textureStorage.h"
#include "vk/GPUImage.h"
#include "vk/descSet.h"
#include "vk/gpuBuffer.h"
#include "vk/pipelineManager.h"

struct RenderItem {
	glm::mat4 wvp;
	glm::mat4 worldMatrix;
	uint32_t materialIndex = 0;
};

struct DrawItem {
    uint32_t pipelineId;
    uint32_t materialIndex;
    uint32_t indexCount, firstIndex;
    int32_t vertexOffset;
    glm::mat4 wvp;
    glm::mat4 worldMatrix;
    float distanceToCamera = 0.0f;
};

struct MainRenderContext {
    VkCommandBuffer cmd = nullptr;
    VkExtent2D extent = VkExtent2D(800, 600);

    Scene* scene;

    GPUImage* colorImage;
    GPUImage* depthImage;

    VkDrawIndexedIndirectCommand* indirectDrawPtr = nullptr;
	RenderItem* renderItemPtr = nullptr;

    GPUBufferVec* buffers;
    GPUBuffer* renderItemBuffer;
    GPUBuffer* indirectDrawBuffer;

    GPUBuffer* lightsBuffer;

    DescSet* cameraSet;
};

class MainRenderSystem {
public:
    void render(MainRenderContext &ctx, TextureStorage &texStorage, PipelineManager& pManager);

    void destroyRenderSystem();
    uint32_t getDrawsCount() { return m_lastDrawsCount/3; }

private:
    std::vector<std::pair<Node *, glm::mat4>> m_nodeRenderStack;
    uint32_t m_lastDrawsCount = 0;
};
