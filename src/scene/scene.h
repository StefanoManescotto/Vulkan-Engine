#pragma once

#include "scene/camera.h"
#include "scene/gpuLight.h"
#include "scene/nodeWorld.h"
#include "textureStorage.h"
#include "material.h"
#include "MeshContainer.h"

struct Scene {
    std::vector<Texture> textures;
    std::vector<Material> materials;
    std::vector<GPULight> gpuLights;
    std::vector<GPUMaterial> gpuMaterials;
    uint32_t lightsDirtyFrames = 0; // TODO: remove it from here
    MeshContainer meshContainer;
    NodeWorld nodeWorld;
    
    Camera camera;
};
