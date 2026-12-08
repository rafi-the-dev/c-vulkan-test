#pragma once

#include "vulkan_setup.h"
#include <stdio.h>
#include <stdlib.h>

void Fail(const char *message) {
    fprintf(stderr, "%s\n", message);
    exit(EXIT_FAILURE);
}

VkShaderModule loadShader(const char *path) {
    FILE *file = fopen(path, "rb");
    if (!file) {
        perror(path);
        exit(EXIT_FAILURE);
    }

    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        Fail("Could not seek to the end of the shader file");
    }
    long length = ftell(file);
    if (length <= 0 || length % 4 != 0) {
        fclose(file);
        Fail("Invalid SPIR-V file size");
    }
    rewind(file);

    size_t size = (size_t)length;
    uint32_t *code = malloc(size);
    if (!code) {
        fclose(file);
        Fail("Could not allocate shader bytes");
    }
    size_t read = fread(code, 1, size, file);
    fclose(file);
    if (read != size) {
        free(code);
        Fail("Could not read the shader file");
    }

    VkShaderModuleCreateInfo info = {
        .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = size,
        .pCode = code,
    };
    VkShaderModule shader = VK_NULL_HANDLE;
    VkResult result = vkCreateShaderModule(device, &info, NULL, &shader);
    free(code);
    if (result != VK_SUCCESS) {
        fprintf(stderr, "vkCreateShaderModule failed for %s: %d\n", path, (int)result);
        exit(EXIT_FAILURE);
    }
    return shader;
}

