#include "nativeScripts/native_runtime.h"

#include "instance.h"
#include "renderer.h"
#include "runner.h"
#include "vm_builtins.h"

#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

static struct {
    int32_t stop, siner, mode, swingtimer, swingcount, swing, i;
} cache;

static bool trafficLightShineDraw(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    Renderer* renderer = ctx->runner->renderer;
    if (renderer == nullptr) return false;
    GMLReal epsilon = ctx->runner->mathEpsilon;
    GMLReal stop = RValue_toReal(Instance_getSelfVar(self, cache.stop));

    if (NativeScript_compareReals(stop, 0, epsilon) == 0) {
        GMLReal siner = RValue_toReal(Instance_getSelfVar(self, cache.siner)) + 1;
        Instance_setSelfVar(self, cache.siner, RValue_makeReal(siner));
        if (NativeScript_compareReals(RValue_toReal(Instance_getSelfVar(self, cache.mode)), 1, epsilon) == 0) {
            GMLReal timer = RValue_toReal(Instance_getSelfVar(self, cache.swingtimer)) + 1;
            Instance_setSelfVar(self, cache.swingtimer, RValue_makeReal(timer));
            if (NativeScript_compareReals(timer, 10, epsilon) >= 0) {
                GMLReal count = RValue_toReal(Instance_getSelfVar(self, cache.swingcount)) + 1;
                GMLReal swing = GMLReal_fmod(count, 4);
                Instance_setSelfVar(self, cache.swingcount, RValue_makeReal(count));
                Instance_setSelfVar(self, cache.swing, RValue_makeReal(swing));
                GMLReal angle = self->imageAngle;
                if (NativeScript_compareReals(swing, 0, epsilon) == 0 ||
                    NativeScript_compareReals(swing, 2, epsilon) == 0)
                    angle = 0;
                if (NativeScript_compareReals(swing, 1, epsilon) == 0)
                    angle = 15;
                if (NativeScript_compareReals(swing, 3, epsilon) == 0)
                    angle = -15;
                VMBuiltins_setVariable(ctx, self, BUILTIN_VAR_IMAGE_ANGLE, "image_angle",
                    RValue_makeReal(angle), -1);
                Instance_setSelfVar(self, cache.swingtimer, RValue_makeReal(0));
            }
        }
        float firstAlpha = (float)GMLReal_sin(siner / 4);
        float secondAlpha = (float)GMLReal_sin(2 + siner / 4);
        for (int32_t i = 0; i < 3; ++i) {
            Instance_setSelfVar(self, cache.i, RValue_makeReal(i));
            Renderer_drawSelf(renderer, self);
            Renderer_drawSpriteExt(renderer, self->spriteIndex, 1, self->x, self->y,
                self->imageXscale, self->imageYscale, self->imageAngle, 0xFFFFFF,
                firstAlpha);
            Renderer_drawSpriteExt(renderer, self->spriteIndex, 2, self->x, self->y,
                self->imageXscale, self->imageYscale, self->imageAngle, 0xFFFFFF,
                secondAlpha);
        }
        Instance_setSelfVar(self, cache.i, RValue_makeReal(3));
    } else {
        VMBuiltins_setVariable(ctx, self, BUILTIN_VAR_IMAGE_ANGLE, "image_angle", RValue_makeReal(0), -1);
        Renderer_drawSelf(renderer, self);
        Renderer_drawSpriteExt(renderer, self->spriteIndex, 0, self->x, self->y,
            self->imageXscale, self->imageYscale, 0, 0xFFFFFF, 1);
    }
    *outResult = RValue_makeUndefined();
    return true;
}

void NativeChapter2TrafficLightShineDraw_register(VMContext* ctx) {
    if (!VM_registerNativeScript(ctx, "gml_Object_obj_cybercity_bg_trafficlight_shine_Draw_0",
        trafficLightShineDraw)) return;
    cache.stop = NativeScript_getSelfVarID(ctx, "stop");
    cache.siner = NativeScript_getSelfVarID(ctx, "siner");
    cache.mode = NativeScript_getSelfVarID(ctx, "mode");
    cache.swingtimer = NativeScript_getSelfVarID(ctx, "swingtimer");
    cache.swingcount = NativeScript_getSelfVarID(ctx, "swingcount");
    cache.swing = NativeScript_getSelfVarID(ctx, "swing");
    cache.i = NativeScript_getSelfVarID(ctx, "i");
}
