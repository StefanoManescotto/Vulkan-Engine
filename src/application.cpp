#include "application.h"
#include "render/renderer.h"
#include "scene/scene.h"
#include "scene/sceneLoader.h"
#include "vk/VulkanContext.h"
#include "vk/gpuBuffer.h"
#include "vulkanTypes.h"
#include <glm/detail/qualifier.hpp>
#include <glm/ext/vector_float3.hpp>
#include <imgui/imgui.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_scancode.h>
#define VOLK_IMPLEMENTATION
#include <volk.h>

#define VMA_IMPLEMENTATION
#include <vk_mem_alloc.h>

#include <fmt/printf.h>

void Application::manageInputs() {
    if (m_window.isKeyPressed(SDL_SCANCODE_ESCAPE)) {
        m_running = false;
    }

    // Far plane
    if(m_window.isKeyDown(SDL_SCANCODE_UP)){
        m_scene.camera.farPlane++;
    }
    if(m_window.isKeyDown(SDL_SCANCODE_DOWN)){
        m_scene.camera.farPlane--;
    }

    if(m_uiActions.reqReload) {
        SceneLoader::clearScene(m_renderer);
        // m_renderer.destroyRenderer();
        // m_renderer.init(&m_device, &m_allocator, &window, 1024);

        VulkanCtx vkCtx = {.device = m_device.handle(), .allocator = m_allocator};
        m_scene = SceneLoader::loadScene(vkCtx, m_renderer, 
        std::string(SCENES_DIR) + m_uiActions.reload + "/scene.gltf", m_gpuBuffers);
        m_uiActions.reqReload = false;

        m_guiManager.clearSelection();

        fmt::print("number of gpuimages: {}\n", m_renderer.getTextureStorage().gpuImages.size());
    }

    if(m_uiActions.reqLightsReload) {
        m_renderer.reloadLights();
    }

    if(m_window.isKeyPressed(SDL_SCANCODE_F)) {
        m_window.setFullscreen(!m_window.isFulscreen());
    }

    if(!ImGui::GetIO().WantCaptureMouse) {
        m_cameraController.updateRotation(m_window, m_scene.camera);
    }
    m_cameraController.updateMovement(m_window, m_scene.camera, m_deltaTime);
}

void Application::updateDeltaTime() {
    auto currentTime = std::chrono::high_resolution_clock::now();
    m_deltaTime = std::chrono::duration<float>(
        currentTime - m_lastFrameTime
    ).count();
    m_deltaTime = std::min(m_deltaTime, 0.1f);
    m_lastFrameTime = currentTime;
}

void Application::initialize() {
    m_window.createWindow();    
    
    initializeVulkan();

    VulkanCore vkCore = {
        .device = m_device,
        .instance = m_vulkanInstance,
        .swapchain = m_renderer.getSwapchain()
    };

    m_guiManager.init(m_window.handle(), vkCore, m_uiActions);

    m_lastFrameTime = std::chrono::high_resolution_clock::now();
}

void Application::initializeVulkan() {
    createVulkanInstance();

    m_window.createSurface(m_vulkanInstance);

    m_device.create(m_window.getSurface());
    m_device.findPhysicalDevice(m_vulkanInstance);
    m_device.findGraphicsQueue();
    m_device.createDevice();
    initializeVMA();

    m_renderer.init(&m_device, &m_allocator, &m_window, 1024);
    
    VulkanCtx vkCtx = { .device = m_device.handle(), .allocator = m_allocator };
    m_scene = SceneLoader::loadScene(vkCtx, m_renderer, 
        std::string(SCENES_DIR) + "car_scene/scene.gltf", m_gpuBuffers);
}

void Application::shutdown() {
    // wait in case resources are in use
    vkDeviceWaitIdle(m_device.handle());
    m_guiManager.destroy();
    m_renderer.destroyRenderer();

    for(GPUBuffer& g : m_gpuBuffers.buffers) {
        vmaDestroyBuffer(m_allocator, g.buffer, g.allocation);
    }

    if (m_allocator) {
        vmaDestroyAllocator(m_allocator);
    }

    m_window.destroySurface();
    m_device.destroyDevice();

    if (m_vulkanInstance) {
        vkDestroyInstance(m_vulkanInstance, nullptr);
    }
    volkFinalize();

    m_window.destroyWindow();
}

void Application::run() {
    m_running = true;

    while (m_running) {
        // m_guiManager.beginFrame();
        if (!m_window.pollEvents()) {
            m_running = false;
            break;
        }

        if(m_window.isWindowResized()){
            m_renderer.recreateSwapchain();
        }

        updateDeltaTime();
        manageInputs();
        m_window.updateInputState();
        m_scene.camera.updateMatrices(m_window.getWidth(), m_window.getHeight());

        render();
    }
}

void Application::createVulkanInstance() {
    // Initialize Volk and load Vk function pointers
    if (volkInitialize() != VK_SUCCESS) {
        throw std::runtime_error("Error initializing Volk");
    }

    // Create the vulkan application instance
    VkApplicationInfo appInfo {
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName = "My First Triangle",
        .apiVersion = VulkanVersion,
    };

    uint32_t instExtCount = 0;
    const char *const *extensions = SDL_Vulkan_GetInstanceExtensions(&instExtCount);

    std::vector requestedLayers {
        "VK_LAYER_KHRONOS_validation"
    };

    VkValidationFeatureEnableEXT enables[] = {
        VK_VALIDATION_FEATURE_ENABLE_DEBUG_PRINTF_EXT
    };

    VkValidationFeaturesEXT validationFeatures{};
    validationFeatures.sType = VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT;

    validationFeatures.enabledValidationFeatureCount = 1;
    validationFeatures.pEnabledValidationFeatures = enables;

    VkInstanceCreateInfo instCreateInfo {
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pNext = &validationFeatures,
        .pApplicationInfo = &appInfo,
        .enabledLayerCount = static_cast<uint32_t>(requestedLayers.size()),
        .ppEnabledLayerNames = requestedLayers.data(),
        .enabledExtensionCount = instExtCount,
        .ppEnabledExtensionNames = extensions
    };

    if (vkCreateInstance(&instCreateInfo, nullptr, &m_vulkanInstance) != VK_SUCCESS) {
        throw std::runtime_error("Couldn't create a vulkan instance");
    }

    volkLoadInstance(m_vulkanInstance);
}

void Application::initializeVMA() {
    VmaVulkanFunctions vmaFuncInfo{};
    VmaAllocatorCreateInfo vmaAllocInfo {
        .flags = VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT,
        .physicalDevice = m_device.getPhysicalDevice(),
        .device = m_device.handle(),
        .pVulkanFunctions = &vmaFuncInfo,
        .instance = m_vulkanInstance,
        .vulkanApiVersion = VulkanVersion
    };

    // vma can import directly from volk
    vmaImportVulkanFunctionsFromVolk(&vmaAllocInfo, &vmaFuncInfo);

    if (vmaCreateAllocator(&vmaAllocInfo, &m_allocator) != VK_SUCCESS) {
        throw std::runtime_error("Unable to create Vulkan Memory Allocator");
    }
}

void Application::render() {
    m_renderer.renderFrame(&m_window, m_scene, m_gpuBuffers, m_guiManager);
}
