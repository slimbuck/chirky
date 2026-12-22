#ifndef CHIRKY_UI_GPU_H
#define CHIRKY_UI_GPU_H
/* Interface service on the GPU, shared by both hosts (docs/ui-service.md).
   Owns the atlas texture and sends ui.h's quads through the shared renderer.
   A host supplies only its viewport offset and size. */
#include "ui.h"
#include "rect_renderer.h"

/* Zero-initialise. The texture is created by the first draw with a current
   GL context, survives game switches, and must be destroyed before the
   renderer. */
struct ui_gpu { struct rect_renderer_texture atlas; bool failed; };
struct ui_gpu_target {
    struct ui_gpu *gpu;
    struct rect_renderer *renderer;
    int offset_x,offset_y,width,height; /* logical viewport in physical pixels */
};

static inline bool ui_gpu_ready(struct ui_gpu *gpu,struct rect_renderer *renderer)
{
    if(gpu->atlas.id)return true;
    if(gpu->failed || !renderer->program)return false;
    size_t size=(size_t)UI_ATLAS_WIDTH*UI_ATLAS_HEIGHT*4;
    unsigned char *rgba=malloc(size);
    if(rgba) {
        ui_atlas_rgba(rgba);
        rect_renderer_texture_create(renderer,&gpu->atlas,UI_ATLAS_WIDTH,UI_ATLAS_HEIGHT,rgba,size);
        free(rgba);
    }
    /* Do not retry an upload every frame. */
    gpu->failed=!gpu->atlas.id;
    return !gpu->failed;
}

static inline void ui_gpu_destroy(struct ui_gpu *gpu,struct rect_renderer *renderer)
{ rect_renderer_texture_delete(renderer,&gpu->atlas);gpu->failed=false; }

static inline void ui_gpu_quad(void *context,const struct ui_quad *quad)
{
    const struct ui_gpu_target *target=context;
    rect_renderer_sprite_clipped(target->renderer,&target->gpu->atlas,
        quad->x+target->offset_x,quad->y+target->offset_y,quad->w,quad->h,
        quad->sx,quad->sy,quad->sw,quad->sh,
        quad->colour.r,quad->colour.g,quad->colour.b,quad->colour.a,false,
        target->offset_x,target->offset_y,target->width,target->height);
}

/* A sink that draws, or one that only measures when the GPU is unavailable. */
static inline struct ui_sink ui_gpu_sink(struct ui_gpu_target *target)
{
    bool ready=ui_gpu_ready(target->gpu,target->renderer);
    return (struct ui_sink){ready?ui_gpu_quad:NULL,target};
}

#endif
