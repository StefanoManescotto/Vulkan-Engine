#pragma once

#include <SDL3/SDL.h>
#include <imgui/imgui.h>
#include <volk.h>
#include <vulkan/vulkan_core.h>

#include "scene/gpuLight.h"
#include "scene/nodeWorld.h"
#include "scene/scene.h"
#include "scene/uiActions.h"
#include "vulkanTypes.h"

class ImGuiManager {
public:
    void init(SDL_Window* window, VulkanCore& vkCore, UIActions& uiActions);
    void beginFrame(Scene& scene, uint32_t drawsCount);
    void render(VkCommandBuffer cmd);
    void destroy();

    void clearSelection() { selectedNode = nullptr; }

private:
    void makeNodesTree(uint32_t nodeId,  NodeWorld& nodeWorld);
    void manageInput();

    UIActions* m_uiActions = nullptr;

    VkDevice m_device = VK_NULL_HANDLE;
    VkDescriptorPool m_descriptorPool = VK_NULL_HANDLE;

    ImGuiTreeNodeFlags treeNodeFlags = /*ImGuiTreeNodeFlags_DefaultOpen |*/ ImGuiTreeNodeFlags_Selected | ImGuiTreeNodeFlags_OpenOnArrow 
                            | ImGuiTreeNodeFlags_SpanAvailWidth;;
    Node* selectedNode = nullptr;
    GPULight* selectedLight = nullptr;
    std::vector<std::string> m_scenes;

    void createDescriptorPool(VkDevice device);
    static void checkImGuiResult(VkResult res);
    bool getScenesName();
    void modifyVec3(glm::vec3& vec, const std::string& label);
};
