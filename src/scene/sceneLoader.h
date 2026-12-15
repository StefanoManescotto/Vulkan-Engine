#pragma once

#include <filesystem>

class Renderer;
struct Scene;
struct GPUBufferVec;
struct VulkanCtx;

namespace SceneLoader {
    Scene loadScene(VulkanCtx& ctx, Renderer& renderer, std::filesystem::path path, GPUBufferVec& GPUBuffers);
    void clearScene(Renderer& renderer);
}
