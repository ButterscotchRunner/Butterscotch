#include "nativeScripts/native_runtime.h"

#include "instance.h"
#include "renderer.h"
#include "runner.h"
#include "sprite_culling.h"

#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

static struct {
    int32_t i, j, l, h, siner;
} cache;

static bool cybercitySignDraw(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    Runner* runner = ctx->runner;
    Renderer* renderer = runner->renderer;
    if (renderer == nullptr) return false;
    GMLReal epsilon = runner->mathEpsilon;
    GMLReal length = RValue_toReal(Instance_getSelfVar(self, cache.l));
    GMLReal height = RValue_toReal(Instance_getSelfVar(self, cache.h));
    GMLReal siner = RValue_toReal(Instance_getSelfVar(self, cache.siner));
    GMLReal i = 0;
    Instance_setSelfVar(self, cache.i, RValue_makeReal(i));
#ifdef PLATFORM_3DS
    float view[4];
    bool cull = chapter2GetSpriteCullRect(runner, renderer, view);
#endif
    while (NativeScript_compareReals(i, length, epsilon) < 0) {
        GMLReal j = 0;
        Instance_setSelfVar(self, cache.j, RValue_makeReal(j));
        while (NativeScript_compareReals(j, height, epsilon) < 0) {
            float x = (float)((GMLReal)self->x + i * 80);
            float y = (float)((GMLReal)self->y + j * 80);
#ifdef PLATFORM_3DS
            if (!cull || chapter2SpriteVisible(ctx->dataWin, view, self->spriteIndex, x, y, 2, 2))
#endif
            {
                GMLReal alpha = GMLReal_sin(i + j + siner / 8) * (GMLReal)0.5 + (GMLReal)0.5;
                Renderer_drawSpriteExt(renderer, self->spriteIndex, (int32_t)self->imageIndex,
                    x, y, 2, 2, 0, 0xFFFFFF, (float)alpha);
            }
            j += 1;
            Instance_setSelfVar(self, cache.j, RValue_makeReal(j));
        }
        i += 1;
        Instance_setSelfVar(self, cache.i, RValue_makeReal(i));
    }
    Instance_setSelfVar(self, cache.siner, RValue_makeReal(siner - 1));
    *outResult = RValue_makeUndefined();
    return true;
}

void NativeChapter2CybercitySignDraw_register(VMContext* ctx) {
    if (!VM_registerNativeScript(ctx, "gml_Object_obj_cybercity_bg_sign_Draw_0", cybercitySignDraw))
        return;
    cache.i = NativeScript_getSelfVarID(ctx, "i");
    cache.j = NativeScript_getSelfVarID(ctx, "j");
    cache.l = NativeScript_getSelfVarID(ctx, "l");
    cache.h = NativeScript_getSelfVarID(ctx, "h");
    cache.siner = NativeScript_getSelfVarID(ctx, "siner");
}
