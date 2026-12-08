#pragma once
#include "shaders.h"
#include "vulkan_setup.h"
#include <cglm.h>
#include <cglm/clipspace/persp_rh_zo.h>
#include <string.h>
#include <vk_mem_alloc.h>
#include <volk.h>

float yaw = 0.0f;
float pitch = 0.0f;

VkPipeline pipeline = VK_NULL_HANDLE;

typedef struct {
    mat4 View;
    mat4 Projection;
} MatrixUboData;

#define VkCheck(Function)                                                      \
    if(Function != VK_SUCCESS) {                                               \
        return false;                                                          \
    }

#define Check(Function)                                                        \
    if(!Function) {                                                            \
        return false;                                                          \
    }

typedef struct {

    MatrixUboData Data;
    VkBuffer Ubo;
    VmaAllocation Allocation;
    void *Mapped;
    VkDescriptorSet Set;
    VkDescriptorSetLayout SetLayout;
    VkDescriptorPool Pool;
    VkPipelineLayout Layout;
} MatrixUbo;

MatrixUbo MatrixUboNew(void) {
    return (MatrixUbo){
        .Data =
            {
                .View = GLM_MAT4_IDENTITY_INIT,
                .Projection = GLM_MAT4_IDENTITY_INIT,
            },
        .Ubo = VK_NULL_HANDLE,
        .Mapped = NULL,
        .Allocation = (VmaAllocation){0},
        .Set = VK_NULL_HANDLE,
        .SetLayout = VK_NULL_HANDLE,
        .Layout = VK_NULL_HANDLE,
        .Pool = (VkDescriptorPool){0},
    };
}

MatrixUbo matrixUbo = {0};

vec3 cameraPos = {0.0f, 0.0f, 2.0f};
bool firstMouse = true;
double lastX, lastY;

bool CreateMatrixUbo(void) {

    matrixUbo = MatrixUboNew();

    VkDescriptorSetLayoutBinding matrixBinding = {
        .binding = 0,
        .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
        .descriptorCount = 1,
        .stageFlags = VK_SHADER_STAGE_VERTEX_BIT,
    };

    VkDescriptorSetLayoutCreateInfo matrixLayoutInfo = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount = 1,
        .pBindings = &matrixBinding,
    };

    VkCheck(vkCreateDescriptorSetLayout(device, &matrixLayoutInfo, NULL,
                                        &matrixUbo.SetLayout));

    VkDescriptorSetLayoutBinding binding = {
        .binding = 0,
        .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
        .descriptorCount = 1,
        .stageFlags = VK_SHADER_STAGE_VERTEX_BIT,
    };
    VkDescriptorSetLayoutCreateInfo layoutInfo = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount = 1,
        .pBindings = &binding,
    };
    VkCheck(vkCreateDescriptorSetLayout(device, &layoutInfo, NULL,
                                        &matrixUbo.SetLayout));

    VkDescriptorPoolSize poolSize = {
        .type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
        .descriptorCount = 1,
    };
    VkDescriptorPoolCreateInfo poolInfo = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
        .maxSets = 1,
        .poolSizeCount = 1,
        .pPoolSizes = &poolSize,
    };
    VkCheck(vkCreateDescriptorPool(device, &poolInfo, NULL, &matrixUbo.Pool));

    VkDescriptorSetAllocateInfo allocInfo = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
        .descriptorPool = matrixUbo.Pool,
        .descriptorSetCount = 1,
        .pSetLayouts = &matrixUbo.SetLayout,
    };
    VkCheck(vkAllocateDescriptorSets(device, &allocInfo, &matrixUbo.Set));

    VkPipelineLayoutCreateInfo info = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = 1,
        .pSetLayouts = &matrixUbo.SetLayout,
    };

    matrixUbo.Layout = VK_NULL_HANDLE;
    if(vkCreatePipelineLayout(device, &info, NULL, &matrixUbo.Layout) !=
       VK_SUCCESS) {
        Fail("vkCreatePipelineLayout failed");
        return false;
    }

    VkBufferCreateInfo matrixUboinfo = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size = sizeof(MatrixUbo),
        .usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
    };

    VmaAllocationCreateInfo matrixUboallocInfo = {
        .usage = VMA_MEMORY_USAGE_AUTO,
        .flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                 VMA_ALLOCATION_CREATE_MAPPED_BIT,
    };

    VmaAllocationInfo resultInfo = {0};
    VkResult result =
        vmaCreateBuffer(allocator, &matrixUboinfo, &matrixUboallocInfo,
                        &matrixUbo.Ubo, &matrixUbo.Allocation, &resultInfo);

    if(result != VK_SUCCESS) {
        fprintf(stderr, "vmaCreateBuffer failed: %d\n", (int)result);
        return false;
    }

    matrixUbo.Mapped = resultInfo.pMappedData;
    if(matrixUbo.Mapped == NULL) {
        fprintf(stderr, "UBO has no mapped pointer\n");
        return false;
    }

    VkDescriptorBufferInfo matrixBufferUboDescriptorInfo = {
        .buffer = matrixUbo.Ubo,
        .offset = 0,
        .range = sizeof(MatrixUbo),
    };

    VkWriteDescriptorSet matrixBufferUboDescriptorWrite = {
        .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
        .dstSet = matrixUbo.Set,
        .dstBinding = 0,
        .descriptorCount = 1,
        .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
        .pBufferInfo = &matrixBufferUboDescriptorInfo,
    };
    vkUpdateDescriptorSets(device, 1, &matrixBufferUboDescriptorWrite, 0, NULL);

    if(result != VK_SUCCESS) {
        fprintf(stderr, "vkCreateGraphicsPipelines failed: %d\n", (int)result);
        return false;
    }

    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);

    return true;
}
bool CreatePipeline(void) {

    VkShaderModule vert = loadShader("shaders/triangle.vert.spv");
    VkShaderModule frag = loadShader("shaders/triangle.frag.spv");

    VkPipelineShaderStageCreateInfo stages[] = {
        {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = VK_SHADER_STAGE_VERTEX_BIT,
            .module = vert,
            .pName = "main",
        },
        {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
            .module = frag,
            .pName = "main",
        },
    };

    // No vertex buffer. The vertex shader uses gl_VertexIndex.
    VkPipelineVertexInputStateCreateInfo vertexInput = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
    };
    VkPipelineInputAssemblyStateCreateInfo inputAssembly = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
        .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
    };

    // beginFrame() already sets the actual viewport and scissor.
    VkPipelineViewportStateCreateInfo viewport = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
        .viewportCount = 1,
        .scissorCount = 1,
    };
    VkDynamicState dynamicStates[] = {VK_DYNAMIC_STATE_VIEWPORT,
                                      VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
        .dynamicStateCount = 2,
        .pDynamicStates = dynamicStates,
    };

    VkPipelineRasterizationStateCreateInfo raster = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
        .polygonMode = VK_POLYGON_MODE_FILL,
        .cullMode = VK_CULL_MODE_NONE,
        .lineWidth = 1.0f,
    };
    VkPipelineMultisampleStateCreateInfo multisample = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
        .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
    };
    VkPipelineColorBlendAttachmentState color = {
        .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                          VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT,
    };
    VkPipelineColorBlendStateCreateInfo blend = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
        .attachmentCount = 1,
        .pAttachments = &color,
    };

    VkPipelineRenderingCreateInfo rendering = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
        .colorAttachmentCount = 1,
        .pColorAttachmentFormats = &swapchainFormat,
    };
    VkGraphicsPipelineCreateInfo infoPipeline = {
        .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .pNext = &rendering,
        .stageCount = 2,
        .pStages = stages,
        .pVertexInputState = &vertexInput,
        .pInputAssemblyState = &inputAssembly,
        .pViewportState = &viewport,
        .pRasterizationState = &raster,
        .pMultisampleState = &multisample,
        .pColorBlendState = &blend,
        .pDynamicState = &dynamic,
        .layout = matrixUbo.Layout,
    };

    VkResult result = vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1,
                                                &infoPipeline, NULL, &pipeline);
    VkCheck(result) vkDestroyShaderModule(device, frag, NULL);
    vkDestroyShaderModule(device, vert, NULL);
    return true;
}

bool RendererInit(void) {
    Check(CreateMatrixUbo()) Check(CreatePipeline()) return true;
}

bool RenderUpdate(float dt) {

    double x = 0;
    double y = 0;
    glfwGetCursorPos(window, &x, &y);

    if(firstMouse) {
        lastX = x;
        lastY = y;
        firstMouse = false;
    }

    yaw += (float)(x - lastX) * 0.002f;
    pitch -= (float)(y - lastY) * 0.002f;
    lastX = x;
    lastY = y;

    pitch = glm_clamp(pitch, glm_rad(-89.0f), glm_rad(89.0f));

    vec3 forward = {
        sinf(yaw) * cosf(pitch),
        sinf(pitch),
        -cosf(yaw) * cosf(pitch),
    };

    const float step = 3.0f * dt;

    vec3 walkForward = {sinf(yaw), 0.0f, -cosf(yaw)};
    vec3 walkRight;
    glm_vec3_cross(walkForward, (vec3){0.0f, 1.0f, 0.0f}, walkRight);

    float walk = 0.0f;
    float strafe = 0.0f;

    if(glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) {
        walk += 1.0f;
    }
    if(glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) {
        walk -= 1.0f;
    }
    if(glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) {
        strafe += 1.0f;
    }
    if(glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) {
        strafe -= 1.0f;
    }

    cameraPos[0] += (walkForward[0] * walk + walkRight[0] * strafe) * step;
    cameraPos[2] += (walkForward[2] * walk + walkRight[2] * strafe) * step;
    cameraPos[0] += (forward[0] * walk + walkRight[0] * strafe) * step;
    cameraPos[1] += forward[1] * walk * step;
    cameraPos[2] += (forward[2] * walk + walkRight[2] * strafe) * step;

    glm_look(cameraPos, forward, (vec3){0.0f, 1.0f, 0.0f}, matrixUbo.Data.View);

    float aspect = (float)swapchainExtent.width / (float)swapchainExtent.height;
    glm_perspective_rh_zo(glm_rad(60.0f), aspect, 0.1f, 100.0f,
                          matrixUbo.Data.Projection);
    matrixUbo.Data.Projection[1][1] *= -1.0f;

    if(!beginFrame()) {
        return false;
    }

    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    memcpy(matrixUbo.Mapped, &matrixUbo.Data, sizeof(MatrixUboData));
    if(vmaFlushAllocation(allocator, matrixUbo.Allocation, 0,
                          sizeof(MatrixUboData)) != VK_SUCCESS) {
        endFrame();
        return false;
    }

    vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                            matrixUbo.Layout, 0, 1, &matrixUbo.Set, 0, NULL);
    vkCmdDraw(commandBuffer, 3, 1, 0, 0);
    endFrame();
    return true;
}
