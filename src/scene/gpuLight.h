#pragma once

#include <glm/ext/vector_float3.hpp>

struct GPULight {
    glm::vec3 position;  
    float range;

    glm::vec3 color;     
    float intensity;

    glm::vec3 direction;
    uint32_t type; // 0 = directional, 1 = point, 2 = spot
    float innerConeCos;
    float outerConeCos;
};

