//
// Created by stefano on 28/07/26.
//

#include "render/mainRenderSystem.h"
#include "render/renderer.h"
#include "vk/GPUImageSystem.h"
#include "vk/gpuBuffer.h"

#include <algorithm>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/fwd.hpp>
#include <glm/glm.hpp>
#include <imgui/imgui.h>
#include <vulkan/vulkan_core.h>

struct MeshPushConstants {
    uint64_t vertexBufferAddress; // Direct BDA address to vertices
    uint64_t _padding;
    glm::vec4 color;
    glm::mat4 modelMatrix;
};

struct FrameConstant { 
    uint64_t vertexBufferAddress;
    uint64_t materialBufferAddress;
    uint64_t renderItemsAddress;
};

void MainRenderSystem::render(MainRenderContext& ctx, TextureStorage &texStorage,  PipelineManager& pManager) {
    std::vector<DrawItem> drawItems;
    std::vector<DrawItem> blendItems;

    Scene& scene = *ctx.scene;
    // Push root nodes to render stack

    m_nodeRenderStack.clear();
    Frustum cameraFrustum = scene.camera.getFrustum();
    glm::mat4 viewProj = scene.camera.projection * scene.camera.view;

    uint32_t nodeId = scene.nodeWorld.rootNodeId;
    while(nodeId) {
        Node &node = scene.nodeWorld.getNode(nodeId);
        m_nodeRenderStack.push_back({ &node, glm::mat4(1.0) });
        nodeId = node.nextSiblingId;
    }
    m_lastDrawsCount = 0;

    while(!m_nodeRenderStack.empty()) {
        auto [node, parentTransform] = m_nodeRenderStack.back();
        m_nodeRenderStack.pop_back();
        glm::mat4 matWorld = parentTransform * node->getTransform().getModelMatrix();

        if(node->meshId){
            Mesh &mesh = scene.meshContainer.meshes[node->meshId - 1];
            BoundingBox worldBox = mesh.boundingBox.transformAABB(matWorld);
            glm::mat4 wvp = viewProj * matWorld;

            if(!worldBox.isBoxVisible(cameraFrustum)){
                continue;
            }
            for(SubMesh &subMesh : mesh.subMeshes) {
                m_lastDrawsCount += subMesh.indexCount;
                DrawItem drawItem = {
                    .pipelineId = scene.materials[subMesh.materialId - 1].pipelineIndex,
                    .materialIndex = subMesh.materialId - 1,
                    .indexCount = static_cast<uint32_t>(subMesh.indexCount),
                    .firstIndex = static_cast<uint32_t>(subMesh.indexStart),
                    .vertexOffset = static_cast<int32_t>(subMesh.vertexStart),
                    .wvp = wvp,
                    .worldMatrix = matWorld,
                    .distanceToCamera = glm::length(scene.camera.transform.getPosition() - glm::vec3(matWorld[3]))
                };
                if(scene.materials[subMesh.materialId - 1].isTransparent) {
                    blendItems.push_back(drawItem);
                } else {
                    drawItems.push_back( drawItem);
                }
            }
        }

        uint32_t childNodeId = node->firstChildId;
		while(childNodeId) {
			Node &child = scene.nodeWorld.getNode(childNodeId);
			m_nodeRenderStack.push_back({ &child, matWorld });
			childNodeId = child.nextSiblingId;
		}
    }
    
    std::stable_sort(drawItems.begin(), drawItems.end(), [](const DrawItem& a, const DrawItem& b) {
        return a.pipelineId < b.pipelineId;
    });

    std::stable_sort(blendItems.begin(), blendItems.end(), [](const DrawItem& a, const DrawItem& b) {
        return a.distanceToCamera > b.distanceToCamera;
    });

    uint32_t drawIndex = 0;
    auto packDraws = [&](const std::vector<DrawItem>& drawItemList) {
        for (const auto &d : drawItemList) {
            ctx.indirectDrawPtr[drawIndex] = VkDrawIndexedIndirectCommand {
                .indexCount    = d.indexCount,
                .instanceCount = 1,
                .firstIndex    = d.firstIndex,
                .vertexOffset  = d.vertexOffset,
                .firstInstance = drawIndex
            };
            ctx.renderItemPtr[drawIndex] = RenderItem {
                .wvp           = d.wvp,
                .worldMatrix   = d.worldMatrix,
                .materialIndex = d.materialIndex
            };
            drawIndex++;
        }
    };

    packDraws(drawItems);
    packDraws(blendItems);

    GPUImageSystem::transitionLayout(*ctx.colorImage, ctx.cmd, VK_PIPELINE_STAGE_NONE, 0, 
        VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    GPUImageSystem::transitionLayout(*ctx.depthImage, ctx.cmd, VK_PIPELINE_STAGE_NONE, 0, 
            VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL);

    VkClearValue clearColor { .color = {
        {0.12f,  // red
        0.12f,  // green
        0.55f,  // blue
        1.0f}   // alpha
    }};

    VkRenderingAttachmentInfo colorAttachInfo {
        .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
        .imageView = ctx.colorImage->imageView,
        .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, // clear the image
        .storeOp = VK_ATTACHMENT_STORE_OP_STORE, // keep data for presentation
        .clearValue{clearColor}
    };
    VkRenderingAttachmentInfo depthAttachInfo {
        .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
        .imageView = ctx.depthImage->imageView,
        .imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
        .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, // clear the depth data
        .storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE, // don't care after rendering
        .clearValue{ .depthStencil{ 1.0f, 0 } }
    };
    VkRenderingInfo renderingInfo {
        .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
        .renderArea {
            .offset{ .x = 0, .y = 0 },
            .extent = ctx.extent
        },
        .layerCount = 1,
        .colorAttachmentCount = 1,
        .pColorAttachments = &colorAttachInfo,
        .pDepthAttachment = &depthAttachInfo
    };


    // begin dynamic rendering
    vkCmdBeginRendering(ctx.cmd, &renderingInfo);
    {
        VkViewport viewport{
            .x = 0.0f,
            .y = static_cast<float>(ctx.extent.height), // Start at bottom
            .width = static_cast<float>(ctx.extent.width),
            .height = -static_cast<float>(ctx.extent.height), // Negative height flips Y
            .minDepth = 0.0f,
            .maxDepth = 1.0f
        };
        vkCmdSetViewport(ctx.cmd, 0, 1, &viewport);

        VkRect2D scissor {
            .offset{ .x = 0, .y = 0 },
            .extent = ctx.extent
        };
        vkCmdSetScissor(ctx.cmd, 0, 1, &scissor);


        FrameConstants frameConsts;
        GPUBuffer& vertBuffer = ctx.buffers->buffers[ctx.buffers->vertexBufferId - 1];
        GPUBuffer& materialBuffer = ctx.buffers->buffers[ctx.buffers->matBufferId - 1];
        GPUBuffer& lightsBuffer = *ctx.lightsBuffer;
        frameConsts.vertexBufferAddress = vertBuffer.deviceAddress;
        frameConsts.materialBufferAddress = materialBuffer.deviceAddress;
        frameConsts.lightsBufferAddress = lightsBuffer.deviceAddress;
        frameConsts.renderItemsAddress = ctx.renderItemBuffer->deviceAddress;
        frameConsts.lightsCount = static_cast<uint32_t>(ctx.scene->gpuLights.size());

        GPUBuffer &idxBuffer = ctx.buffers->buffers[ctx.buffers->indexBufferId - 1];
        vkCmdBindIndexBuffer(ctx.cmd, idxBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);

        uint32_t currentPipelineId = -1;
        Pipeline* currentPipeline;

        uint32_t globalOffset = 0;
        auto submitDraws = [&](const std::vector<DrawItem>& list) {
            uint32_t idx = 0;
            while (idx < list.size()) {
                uint32_t batchStart = idx;
                uint32_t targetPipelineId = list[idx].pipelineId;

                if (targetPipelineId != currentPipelineId) {
                    currentPipeline = &pManager.getPipeline(targetPipelineId);
                    vkCmdBindPipeline(ctx.cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, currentPipeline->handle);
                    currentPipelineId = targetPipelineId;
                }

                while (idx < list.size() && list[idx].pipelineId == targetPipelineId) idx++;

                uint32_t drawCount = idx - batchStart;
                VkDeviceSize byteOffset = (globalOffset + batchStart) * sizeof(VkDrawIndexedIndirectCommand);

                vkCmdBindDescriptorSets(ctx.cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, currentPipeline->pipelineLayout, 0, 1,
                                        &texStorage.globalDescSet, 0, nullptr);
                ctx.cameraSet->bind(ctx.cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, currentPipeline->pipelineLayout, 1);

                vkCmdPushConstants(ctx.cmd, currentPipeline->pipelineLayout,
                    VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                    0, sizeof(FrameConstants), &frameConsts);

                vkCmdDrawIndexedIndirect(ctx.cmd, ctx.indirectDrawBuffer->buffer, byteOffset, drawCount, sizeof(VkDrawIndexedIndirectCommand));
            }
            globalOffset += static_cast<uint32_t>(list.size());
        };

        submitDraws(drawItems);
        submitDraws(blendItems);
    }

    // end dynamic rendering
    vkCmdEndRendering(ctx.cmd);
}

void MainRenderSystem::destroyRenderSystem() {
    // pipeline.destroyPipeline();
}
