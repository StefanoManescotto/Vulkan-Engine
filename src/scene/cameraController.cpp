#include "scene/cameraController.h"
#include <SDL3/SDL_scancode.h>

void CameraController::updateRotation(Window& window, Camera& camera) {
    if(window.isMouseButtonDown(SDL_BUTTON_LEFT) && window.getMouseDelta() != glm::vec2{0}){
        float deltaX = window.getMouseDelta().x * m_sensitivity;
        float deltaY = window.getMouseDelta().y * m_sensitivity;

        camera.rotateCamera(deltaX, deltaY);
        if(!m_isDragging) {
            window.showCursor(false);
            m_isDragging = true;
            window.getMouseCoordinates(m_anchorX, m_anchorY);
        }
        window.warpCursor(m_anchorX, m_anchorY);
    }
    if(window.isMouseButtonUp(SDL_BUTTON_LEFT) && m_isDragging){
        window.warpCursor(m_anchorX, m_anchorY);
        window.showCursor(true);
        m_isDragging = false;
    }
}

void CameraController::updateMovement(Window& window, Camera& camera, float deltaTime) {
    const float frameCameraSpeed = m_cameraSpeed * deltaTime;
    if (window.isKeyDown(SDL_SCANCODE_W)) {
        glm::vec3 translation = frameCameraSpeed * camera.front;
        camera.translateCamera(translation);
    }
    if (window.isKeyDown(SDL_SCANCODE_S)) {
        glm::vec3 translation = -frameCameraSpeed * camera.front;
        camera.translateCamera(translation);
    }
    if (window.isKeyDown(SDL_SCANCODE_A)) {
        glm::vec3 translation = -glm::normalize(glm::cross(camera.front, camera.up)) * frameCameraSpeed;
        camera.translateCamera(translation);
    }
    if (window.isKeyDown(SDL_SCANCODE_D)) {
        glm::vec3 translation = glm::normalize(glm::cross(camera.front, camera.up)) * frameCameraSpeed;
        camera.translateCamera(translation);
    }
    if (window.isKeyDown(SDL_SCANCODE_SPACE)) {
        glm::vec3 translation = glm::vec3(0,1,0) * frameCameraSpeed;
        camera.translateCamera(translation);
    }
}
