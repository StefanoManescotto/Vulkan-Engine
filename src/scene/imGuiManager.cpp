#include "imGuiManager.h"
#include "scene/gpuLight.h"
#include "scene/nodeWorld.h"
#include "utils.h"
#include "vk/swapchain.h"
#include "scene/gpuLight.h"
#include "scene/nodeWorld.h"
#include "scene/scene.h"
#include "scene/uiActions.h"
#include "vulkanTypes.h"
#include "vk/device.h"

#include <fmt/base.h>
#include <fmt/format.h>
#include <imgui/imgui.h>
#include <imgui/imgui_impl_sdl3.h>
#include <imgui/imgui_impl_vulkan.h>
#include <string>
#include <vulkan/vulkan_core.h>
#include <fmt/printf.h>

#include <filesystem>
#include <iostream>

namespace fs = std::filesystem;

bool ImGuiManager::getScenesName() {
    const fs::path target_dir = std::string(SCENES_DIR);

    std::error_code ec;
    if (!fs::exists(target_dir, ec) || !fs::is_directory(target_dir, ec)) {
        std::cerr << "Invalid directory.\n";
        return false;
    }

    for (const auto& entry : fs::directory_iterator(target_dir, ec)) {
        if (entry.is_directory(ec)) {
            m_scenes.push_back(entry.path().filename().string());
        }
    }

    return true;
}

void ImGuiManager::init(SDL_Window* window, VulkanCore& vkCore, UIActions& uiActions){
    m_device = vkCore.device.handle();
    m_uiActions = &uiActions;

    createDescriptorPool(vkCore.device.handle());
    
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableSetMousePos;
    // io.DisplaySize.x = 

    ImGuiStyle& style = ImGui::GetStyle();
    style.FontScaleMain = 1.0f;
    ImGui::StyleColorsDark();

    VkPipelineRenderingCreateInfo pipelineInfo = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
        .colorAttachmentCount = 1,
        .pColorAttachmentFormats = &vkCore.swapchain.swapchainFormat2,
        .depthAttachmentFormat = VK_FORMAT_D32_SFLOAT,
        .stencilAttachmentFormat = VK_FORMAT_UNDEFINED
    };
    ImGui_ImplSDL3_InitForVulkan(window);
    
    ImGui_ImplVulkan_InitInfo init_info = {
        .Instance = vkCore.instance,
        .PhysicalDevice = vkCore.device.getPhysicalDevice(),
        .Device = vkCore.device.handle(),
        .Queue = vkCore.device.getGraphicsQueue(),
        .DescriptorPool = m_descriptorPool,
        .MinImageCount = vkCore.swapchain.getImageCount(),
        .ImageCount = vkCore.swapchain.getImageCount(),
        .PipelineInfoMain = {
            .MSAASamples = VK_SAMPLE_COUNT_1_BIT,
            .PipelineRenderingCreateInfo = pipelineInfo
        },
        .UseDynamicRendering = true,
        .Allocator = nullptr,
        .CheckVkResultFn = checkImGuiResult,
    };


    ImGui_ImplVulkan_LoadFunctions(VK_API_VERSION_1_4, [](const char* function_name, void* user_data) {
        auto instance = *static_cast<VkInstance*>(user_data);
        return vkGetInstanceProcAddr(instance, function_name);
    }, &vkCore.instance);
    ImGui_ImplVulkan_Init(&init_info);

    getScenesName();
}

void ImGuiManager::createDescriptorPool(VkDevice device){
    VkDescriptorPoolSize poolSizes[] = {
		{ VK_DESCRIPTOR_TYPE_SAMPLER, 1000 },
		{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1000 },
		{ VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1000 },
		{ VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1000 },
		{ VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1000 },
		{ VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER, 1000 },
		{ VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1000 },
		{ VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1000 },
		{ VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1000 },
		{ VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC, 1000 },
		{ VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT, 1000 }
	};
    VkDescriptorPoolCreateInfo pool_info = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
        .flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT,
        .maxSets = 1000,
        .poolSizeCount = (uint32_t)IM_ARRAYSIZE(poolSizes),
        .pPoolSizes = poolSizes
    };
    VK_CHECK( vkCreateDescriptorPool(device, &pool_info, nullptr, &m_descriptorPool) );
}

void ImGuiManager::checkImGuiResult(VkResult res){
    if(res == VK_SUCCESS){
        return;
    }
    
    fmt::print("[IMGUI] Error: VkResult={}", static_cast<int>(res));
    abort();
}

void ImGuiManager::makeNodesTree(uint32_t nodeId, NodeWorld& nodeWorld) {
    Node& currentNode = nodeWorld.getNode(nodeId);
    ImGuiTreeNodeFlags flags = m_treeNodeFlags;
    if(!currentNode.firstChildId){
        flags |= ImGuiTreeNodeFlags_Leaf;
    }

    bool opened = ImGui::TreeNodeEx((void*)(uintptr_t)nodeId, flags, "%s", currentNode.name.c_str());
    if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) {
        m_selectedLight = nullptr;
        m_selectedNode = &currentNode;
    }

    if (opened) {
        uint32_t siblingId = currentNode.firstChildId;
        while(siblingId) {
            makeNodesTree(siblingId, nodeWorld);
            siblingId = nodeWorld.getNode(siblingId).nextSiblingId;
        }
        
        ImGui::TreePop();
    }
}

void ImGuiManager::beginFrame(Scene& scene, uint32_t drawsCount){
    ImGui_ImplVulkan_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();

    ImGui::Begin("Vulkan");

    if (ImGui::CollapsingHeader("Stats", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
        ImGui::Text("Draws: %u", drawsCount);
    }

    if (ImGui::CollapsingHeader("Scene nodes", ImGuiTreeNodeFlags_DefaultOpen)){
        NodeWorld& nodeWorld = scene.nodeWorld;


        uint32_t nodeId = nodeWorld.rootNodeId;
        while(nodeId) {
            makeNodesTree(nodeId, nodeWorld);
            Node rootNode = nodeWorld.getNode(nodeId);
            nodeId = rootNode.nextSiblingId;
        }

        int i = 1;
        for(GPULight& l : scene.gpuLights) {
            ImGuiTreeNodeFlags flags = m_treeNodeFlags;
            bool opened = ImGui::TreeNodeEx((void*)(uintptr_t)(i*1000), flags, "Light %d", i);
            if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) {
                m_selectedNode = nullptr;
                m_selectedLight = &l;
            }
            if (opened)
                ImGui::TreePop();
            i++;
        }

        manageInput();
    }

    if (ImGui::CollapsingHeader("Scenes", ImGuiTreeNodeFlags_DefaultOpen)){
        for (std::string& s : m_scenes){
            ImGui::PushID(s.c_str());

            ImGui::Text("%s", s.c_str());
            ImGui::SameLine();
            if (ImGui::Button("load")) {
                m_uiActions->requestReload(s);
            }
            ImGui::PopID();
        }
    }

    ImGui::End();
}

void ImGuiManager::manageInput() {
    if(m_selectedNode != nullptr) {
        Transform& nodeTransform = m_selectedNode->getTransform();
        glm::vec3 scale = nodeTransform.getScale();
        ImGui::DragFloat("Object Scale", &scale.x, 0.005f, 0.001f, 10.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        nodeTransform.setScale(glm::vec3(scale.x, scale.x, scale.x));

        glm::vec3 pos = nodeTransform.getPosition();
        modifyVec3(pos, "Position");
        nodeTransform.setPosition(pos);
    }

    if(m_selectedLight != nullptr) {
        ImGui::ColorEdit3("Material Color", &m_selectedLight->color.x);

        if(m_selectedLight->type == 0) {
            modifyVec3(m_selectedLight->direction, "Direction");
        } 
        else if(m_selectedLight->type == 1) {
            modifyVec3(m_selectedLight->position, "Position");
        }
        
        float& intensity = m_selectedLight->intensity;
        ImGui::DragFloat("Intensity", &intensity, 0.1f);

        m_uiActions->requestLightsReload();
    }
}

void ImGuiManager::modifyVec3(glm::vec3& vec, const std::string& label) {
    ImGui::DragFloat(fmt::format("{} X", label).c_str(), &vec.x, 0.1f);
    ImGui::DragFloat(fmt::format("{} Y", label).c_str(), &vec.y, 0.1f);
    ImGui::DragFloat(fmt::format("{} Z", label).c_str(), &vec.z, 0.1f);
}

void ImGuiManager::render(VkCommandBuffer cmd){
    ImGui::Render();
    ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), cmd);
}

void ImGuiManager::destroy(){
    ImGui_ImplVulkan_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();

    if(m_descriptorPool != VK_NULL_HANDLE){
        vkDestroyDescriptorPool(m_device, m_descriptorPool, nullptr);
        m_descriptorPool = VK_NULL_HANDLE;
    }
}

void ImGuiManager::clearSelection() {
    m_selectedLight = nullptr;
    m_selectedNode = nullptr;
}
