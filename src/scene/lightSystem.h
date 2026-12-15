#pragma once

#include <tiny_gltf_v3.h>
#include <vector>

struct GPULight;

namespace LightSystem {
    void loadLights(const tg3_model& model, std::vector<GPULight>& lights);
}
