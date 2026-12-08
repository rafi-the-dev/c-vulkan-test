#include "gamelayer.h"
#include "vulkan_render.h"
#include <cglm.h>
#include <cglm/clipspace/persp_rh_zo.h>
#include <vk_mem_alloc.h>

bool InitGame(void) { Check(RendererInit()) return true; }

bool UpdateGame(float dt) {

    RenderUpdate(dt);

    return true;
}

void CloseGame(void) {}
