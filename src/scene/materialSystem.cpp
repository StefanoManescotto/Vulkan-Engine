//
// Created by stefano on 17/09/26.
//

#include "materialSystem.h"
#include "render/renderer.h"
#include "scene/material.h"

namespace MaterialSystem {
    std::vector<uint32_t> loadMaterials(const tg3_model &model, const std::vector<uint32_t> &textureIds, 
        std::vector<Material> &materials, std::vector<GPUMaterial> &gpuMat, Renderer& renderer) {
            
        std::vector<uint32_t> materialIds(model.materials_count);
        for (uint32_t i = 0; i < model.materials_count; ++i) {
            const tg3_material *tg3mat = &model.materials[i];
            gpuMat.push_back( GPUMaterial {
                .baseColor = glm::vec4(
                    tg3mat->pbr_metallic_roughness.base_color_factor[0],
                    tg3mat->pbr_metallic_roughness.base_color_factor[1],
                    tg3mat->pbr_metallic_roughness.base_color_factor[2],
                    tg3mat->pbr_metallic_roughness.base_color_factor[3]),
                .textureIndex = tg3mat->pbr_metallic_roughness.base_color_texture.index != -1
                    ? textureIds[tg3mat->pbr_metallic_roughness.base_color_texture.index] - 1
                    : 0, // fallback white texture
                .metRoughTexIndex = tg3mat->pbr_metallic_roughness.metallic_roughness_texture.index != -1
                    ? textureIds[tg3mat->pbr_metallic_roughness.metallic_roughness_texture.index] - 1
                    : 0,
                .metallicFactor = static_cast<float>(tg3mat->pbr_metallic_roughness.metallic_factor),
                .roughnessFactor = static_cast<float>(tg3mat->pbr_metallic_roughness.roughness_factor),
                .normalTexIndex = tg3mat->normal_texture.index != -1 
                    ? textureIds[tg3mat->normal_texture.index] - 1
                    : 0,
                .emissiveTexIndex = tg3mat->emissive_texture.index != -1
                    ? textureIds[tg3mat->emissive_texture.index] - 1
                    : 0,
                .emissiveFactor = static_cast<float>(*tg3mat->emissive_factor),
                .aoTexIndex = tg3mat->occlusion_texture.index != -1
                    ? textureIds[tg3mat->occlusion_texture.index] - 1
                    : 0,
            });
            materialIds[i] = gpuMat.size();
            
            std::vector<Shader> shaders;
            shaders.push_back(renderer.getShaderManager().getShader("vertexShader"));
            shaders.push_back(renderer.getShaderManager().getShader("fragmentShader"));
            PipelineKey key {
                .shaders = shaders,
                
                .colorAttachmentFormat = VK_FORMAT_R16G16B16A16_SFLOAT,
                .depthAttachmentFormat = VK_FORMAT_D32_SFLOAT,
                .pLayout = renderer.getFrameLayout().defaultPipelineLayout,

                .enableBlending = true,
                .enableDepthTest = true
            };
            uint32_t pIndex = renderer.getPipelineManager().getOrCreatePipeline(key);

            materials.push_back( Material {
                .gpuMatIndex = materialIds[i],
                .pipelineIndex = pIndex,
            });
        }
        return materialIds;
    }
}
