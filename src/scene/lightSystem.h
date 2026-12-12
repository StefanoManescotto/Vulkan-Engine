#pragma once

#include "scene/gpuLight.h"
#include <tiny_gltf_v3.h>

namespace LightSystem {
    void loadLights(const tg3_model& model, std::vector<GPULight>& lights);
}
