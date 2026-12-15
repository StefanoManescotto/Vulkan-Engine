#pragma once

#include <SDL3/SDL.h>
#include <imgui/imgui.h>
#include <vulkan/vulkan_core.h>
#include <string>
#include <vector>
#include <glm/vec3.hpp>

struct SDL_Window;
struct VulkanCore;
class UIActions;
struct Scene;
class Node;
class NodeWorld;
struct GPULight;

class ImGuiManager {
public:
    ImGuiManager() = default;
    ~ImGuiManager() = default;
    ImGuiManager(const ImGuiManager&) = delete;
    ImGuiManager& operator=(const ImGuiManager&) = delete;

    void init(SDL_Window* window, VulkanCore& vkCore, UIActions& uiActions);
    void beginFrame(Scene& scene, uint32_t drawsCount);
    void render(VkCommandBuffer cmd);
    void destroy();

    void clearSelection();

private:
    void makeNodesTree(uint32_t nodeId,  NodeWorld& nodeWorld);
    void manageInput();

    VkDevice m_device = VK_NULL_HANDLE;
    VkDescriptorPool m_descriptorPool = VK_NULL_HANDLE;
    UIActions* m_uiActions = nullptr;

    ImGuiTreeNodeFlags m_treeNodeFlags = /*ImGuiTreeNodeFlags_DefaultOpen |*/ ImGuiTreeNodeFlags_Selected | ImGuiTreeNodeFlags_OpenOnArrow 
                            | ImGuiTreeNodeFlags_SpanAvailWidth;
    
    Node* m_selectedNode = nullptr;
    GPULight* m_selectedLight = nullptr;
    
    std::vector<std::string> m_scenes;

    void createDescriptorPool(VkDevice device);
    bool getScenesName();
    void modifyVec3(glm::vec3& vec, const std::string& label);
    static void checkImGuiResult(VkResult res);
};
