#ifndef _CINNAMON_CHAPTER2_SPRITE_CULLING_H_
#define _CINNAMON_CHAPTER2_SPRITE_CULLING_H_

#include "renderer.h"
#include "runner.h"

#ifdef PLATFORM_3DS
#include "3ds/3ds_renderer.h"
#include <math.h>

static inline bool chapter2GetSpriteCullRect(Runner* runner, Renderer* renderer, float view[4]) {
    return renderer->currentShader == -1 && renderer->d3d == nullptr &&
        Runner_surfaceGetTarget(runner) == runner->applicationSurfaceId &&
        C3D_getTileCullRect(renderer, view);
}

static inline bool chapter2SpriteVisible(DataWin* dataWin, const float view[4],
    int32_t spriteIndex, float x, float y, float xscale, float yscale) {
    if ((uint32_t)spriteIndex >= dataWin->sprt.count) return true;
    const Sprite* sprite = &dataWin->sprt.sprites[spriteIndex];
    if (!sprite->present || sprite->nineSliceEnabled ||
        !isfinite(x) || !isfinite(y) || !isfinite(xscale) || !isfinite(yscale))
        return true;
    float x1 = x - sprite->originX * xscale;
    float y1 = y - sprite->originY * yscale;
    float x2 = x1 + sprite->width * xscale;
    float y2 = y1 + sprite->height * yscale;
    float left = fminf(x1, x2), right = fmaxf(x1, x2);
    float top = fminf(y1, y2), bottom = fmaxf(y1, y2);
    return right + 4 >= view[0] && left - 4 <= view[2] &&
        bottom + 4 >= view[1] && top - 4 <= view[3];
}
#endif

#endif
