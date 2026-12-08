#define VULKAN_SETUP_IMPLEMENTATION
#include "gamelayer.h"
#define VULKAN_SETUP_IMPLEMENTATION
#include "vulkan_setup.h"

int main(void) {
    initVulkan();

    if (!InitGame()) {
        destroyVulkan();
        return 1;
    }

    double lastFrameTime = glfwGetTime();

    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();

        double currentFrameTime = glfwGetTime();
        float dt = (float)(currentFrameTime - lastFrameTime);
        lastFrameTime = currentFrameTime;

        if (glfwWindowShouldClose(window) ||
            glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS) {
            break;
        }

        if (!UpdateGame(dt)) {
            glfwSetWindowShouldClose(window, GLFW_TRUE);
            break;
        }
    }

    CloseGame();
    destroyVulkan();
    return 0;
}
