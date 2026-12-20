#include "nativeScripts/native_runtime.h"

#include "instance.h"
#include "renderer.h"
#include "runner.h"

#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

static struct {
    int32_t xspeed, yspeed, ht, wd;
} cache;

static bool conveyorBeltDraw(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    GMLReal epsilon = ctx->runner->mathEpsilon;
    GMLReal xspeed = RValue_toReal(Instance_getSelfVar(self, cache.xspeed));
    GMLReal yspeed = RValue_toReal(Instance_getSelfVar(self, cache.yspeed));
    if (NativeScript_compareReals(xspeed, 0, epsilon) != 0)
        self->imageSpeed = (float)GMLReal_fmin(GMLReal_fmax(xspeed, -1), 1);
    if (NativeScript_compareReals(yspeed, 0, epsilon) != 0)
        self->imageSpeed = (float)GMLReal_fmin(GMLReal_fmax(yspeed, -1), 1);

    GMLReal height = (GMLReal)self->imageYscale / 2;
    GMLReal width = (GMLReal)self->imageXscale / 2;
    Instance_setSelfVar(self, cache.ht, RValue_makeReal(height));
    Instance_setSelfVar(self, cache.wd, RValue_makeReal(width));
    Renderer* renderer = ctx->runner->renderer;
    if (renderer != nullptr) {
        int32_t frame = (int32_t)self->imageIndex;
        for (int32_t i = 0; NativeScript_compareReals(i, height, epsilon) < 0; ++i) {
            for (int32_t j = 0; NativeScript_compareReals(j, width, epsilon) < 0; ++j)
                Renderer_drawSpriteExt(renderer, self->spriteIndex, frame,
                    (float)((GMLReal)self->x + j * 40), (float)((GMLReal)self->y + i * 40),
                    2, 2, 0, 0xFFFFFF, self->imageAlpha);
        }
    }
    *outResult = RValue_makeUndefined();
    return true;
}

void NativeChapter3ConveyorBeltDraw_register(VMContext* ctx) {
    cache.xspeed = NativeScript_getSelfVarID(ctx, "xspeed");
    cache.yspeed = NativeScript_getSelfVarID(ctx, "yspeed");
    cache.ht = NativeScript_getSelfVarID(ctx, "ht");
    cache.wd = NativeScript_getSelfVarID(ctx, "wd");
    VM_registerNativeScript(ctx, "gml_Object_obj_conveyorbelt_Draw_0", conveyorBeltDraw);
}
