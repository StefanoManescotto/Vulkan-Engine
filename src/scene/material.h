//
// Created by stefano on 09/08/26.
//

#pragma once

#include <glm/vec4.hpp>

struct GPUMaterial {
    glm::vec4 baseColor = glm::vec4(1, 1, 1, 1);
    uint32_t textureIndex = 0;
    uint32_t metRoughTexIndex = 0;
    float metallicFactor = 0.0;
    float roughnessFactor = 0.0;
    uint32_t normalTexIndex = 0;
    uint32_t emissiveTexIndex = 0;
    float emissiveFactor = 0.0;
    uint32_t aoTexIndex = 0;
    uint32_t alphaMode = 0;
    float alphaCutoff = 0.0;
};

struct Material {
    uint32_t gpuMatIndex = 0;
    uint32_t pipelineIndex;
    bool isTransparent = false;
};
