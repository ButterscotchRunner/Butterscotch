#include "nativeScripts/native_runtime.h"

#include "instance.h"
#include "renderer.h"
#include "runner.h"
#include "vm_builtins.h"

#include <string.h>

#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

static struct {
    int32_t object, init, back, backball, size;
} cache;

static void setBuiltin(VMContext* ctx, Instance* instance, int16_t variable, GMLReal value) {
    VMBuiltins_setVariable(ctx, instance, variable, nullptr, RValue_makeReal(value), -1);
}

static bool fountainBallDraw(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    Runner* runner = ctx->runner;
    GMLReal epsilon = runner->mathEpsilon;
    if (NativeScript_compareReals(RValue_toReal(Instance_getSelfVar(self, cache.init)), 0, epsilon) == 0 &&
        NativeScript_compareReals(RValue_toReal(Instance_getSelfVar(self, cache.back)), 0, epsilon) == 0) {
        Instance* back = Runner_createInstance(runner, self->x, self->y, cache.object);
        if (back != nullptr && ctx->creatorVarID >= 0)
            Instance_setSelfVar(back, ctx->creatorVarID, RValue_makeReal(self->instanceId));
        GMLReal backId = back != nullptr ? (GMLReal)back->instanceId : INSTANCE_NOONE;
        Instance_setSelfVar(self, cache.backball, RValue_makeReal(backId));
        if (back != nullptr) {
            back->imageXscale = 0.1f;
            back->imageYscale = 0.1f;
            back->imageBlend = 0xFFFFFF;
            setBuiltin(ctx, back, BUILTIN_VAR_DEPTH, (GMLReal)self->depth + 1);
            setBuiltin(ctx, back, BUILTIN_VAR_VSPEED, self->vspeed);
            setBuiltin(ctx, back, BUILTIN_VAR_HSPEED, self->hspeed);
            setBuiltin(ctx, back, BUILTIN_VAR_FRICTION, self->friction);
            setBuiltin(ctx, back, BUILTIN_VAR_GRAVITY, self->gravity);
            setBuiltin(ctx, back, BUILTIN_VAR_GRAVITY_DIRECTION, self->gravityDirection);
            Instance_setSelfVar(back, cache.back, RValue_makeReal(1));
        }
        Instance_setSelfVar(self, cache.init, RValue_makeReal(1));
    }
    GMLReal size = RValue_toReal(Instance_getSelfVar(self, cache.size)) + (GMLReal)0.5;
    Instance_setSelfVar(self, cache.size, RValue_makeReal(size));
    self->imageXscale = (float)((GMLReal)self->imageXscale + (GMLReal)0.01);
    self->imageYscale = (float)((GMLReal)self->imageYscale + (GMLReal)0.01);
    if (runner->renderer != nullptr)
        Renderer_drawSelf(runner->renderer, self);
    if (NativeScript_compareReals(self->y, -20 - size, epsilon) <= 0)
        Runner_destroyInstance(runner, self, true);
    *outResult = RValue_makeUndefined();
    return true;
}

void NativeChapter2FountainBallDraw_register(VMContext* ctx) {
    cache.object = -1;
    for (uint32_t i = 0; i < ctx->dataWin->objt.count; ++i) {
        const GameObject* object = &ctx->dataWin->objt.objects[i];
        if (object->present && strcmp(object->name, "obj_fountainball") == 0) {
            cache.object = (int32_t)i;
            break;
        }
    }
    if (cache.object < 0) return;
    cache.init = NativeScript_getSelfVarID(ctx, "init");
    cache.back = NativeScript_getSelfVarID(ctx, "back");
    cache.backball = NativeScript_getSelfVarID(ctx, "backball");
    cache.size = NativeScript_getSelfVarID(ctx, "size");
    VM_registerNativeScript(ctx, "gml_Object_obj_fountainball_Draw_0", fountainBallDraw);
}
