#include "lightSystem.h"
#include "gpuLight.h"

#include <glm/geometric.hpp>

void loadCustomLights(std::vector<GPULight>& lights) {
    GPULight keyLight{};
    keyLight.type = 0; // Directional
    keyLight.direction = glm::normalize(glm::vec3(-0.5f, -0.7f, -0.5f));
    keyLight.color = glm::vec3(1.0f, 0.96f, 0.90f);
    keyLight.intensity = 3.5f;
    lights.push_back(keyLight);

    GPULight fillLight{};
    fillLight.type = 0; // Directional
    fillLight.direction = glm::normalize(glm::vec3(0.7f, -0.2f, -0.6f));
    fillLight.color = glm::vec3(0.75f, 0.85f, 1.0f);
    fillLight.intensity = 1.2f;
    lights.push_back(fillLight);

    GPULight rimLight{};
    rimLight.type = 1; // Directional
    rimLight.direction = glm::normalize(glm::vec3(0.0f, -0.5f, 0.85f));
    rimLight.color = glm::vec3(1.0f, 1.0f, 1.0f);
    rimLight.intensity = 100.0f;
    lights.push_back(rimLight);
}

void LightSystem::loadLights(const tg3_model &model, std::vector<GPULight>& lights) {
    if (model.lights_count == 0){
        loadCustomLights(lights);
        return;
    }
}
