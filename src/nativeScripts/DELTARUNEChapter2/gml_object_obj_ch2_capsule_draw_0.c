#include "nativeScripts/native_runtime.h"

#include "instance.h"
#include "runner.h"

#include <math.h>
#include <string.h>

#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

static struct {
    int32_t con, controller, extendedSprite, capsules[3];
} cache;

static bool capsuleDraw(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    GMLReal epsilon = ctx->runner->mathEpsilon;
    if (NativeScript_compareReals(RValue_toReal(Instance_getSelfVar(self, cache.con)), 2, epsilon) != 0)
        return false;
    GMLCamera* camera = Runner_getCameraForView(ctx->runner, 0);
    if (camera == nullptr || camera->viewAngle != 0) return false;
    Instance* controller = VM_findInstanceByTarget(ctx, cache.controller);
    if (controller == nullptr) return false;
    bool retiring = false;
    for (int32_t i = 0; i < 3; ++i) {
        if (RValue_toInt32(Instance_getSelfVar(controller, cache.capsules[i])) == (int32_t)self->instanceId) {
            retiring = true;
            break;
        }
    }
    if (!retiring) return false;

    const Sprite* sprite = &ctx->dataWin->sprt.sprites[cache.extendedSprite];
    GMLReal scale = self->imageYscale;
    GMLReal angle = (GMLReal)self->imageAngle * ((GMLReal)M_PI / 180);
    GMLReal sine = GMLReal_sin(angle);
    GMLReal cosine = GMLReal_cos(angle);
    GMLReal left = -sprite->originX * scale;
    GMLReal right = (sprite->width - sprite->originX) * scale;
    GMLReal top = -sprite->originY * scale;
    GMLReal bottom = (sprite->height - sprite->originY) * scale;
    GMLReal screenTop = (GMLReal)self->y +
        GMLReal_fmin(-left * sine, -right * sine) + GMLReal_fmin(top * cosine, bottom * cosine);
    if (NativeScript_compareReals(screenTop, (GMLReal)camera->viewY + camera->viewHeight + 2, epsilon) <= 0)
        return false;

// Toby Foxington the Fifty Second i swear to all that is good in life.
// Toby Fox had the capsules still running during the Berdly fight, they just STAYED there 300px under the screen and that spawned a shit ton of afterimages.
// Yes, this differs from the original code but we will now destroy instead of just keeping it there.
    Runner_destroyInstance(ctx->runner, self, true);
    *outResult = RValue_makeUndefined();
    return true;
}

void NativeChapter2CapsuleDraw_register(VMContext* ctx) {
    cache.controller = -1;
    cache.extendedSprite = -1;
    for (uint32_t i = 0; i < ctx->dataWin->objt.count; ++i) {
        const GameObject* object = &ctx->dataWin->objt.objects[i];
        if (object->present && strcmp(object->name, "obj_ch2_scene11a") == 0)
            cache.controller = (int32_t)i;
    }
    for (uint32_t i = 0; i < ctx->dataWin->sprt.count; ++i) {
        const Sprite* sprite = &ctx->dataWin->sprt.sprites[i];
        if (sprite->present && strcmp(sprite->name, "spr_cutscene_09_capsule_extended") == 0)
            cache.extendedSprite = (int32_t)i;
    }
    if (cache.controller < 0 || cache.extendedSprite < 0) return;
    cache.con = NativeScript_getSelfVarID(ctx, "con");
    cache.capsules[0] = NativeScript_getSelfVarID(ctx, "capsule1");
    cache.capsules[1] = NativeScript_getSelfVarID(ctx, "capsule2");
    cache.capsules[2] = NativeScript_getSelfVarID(ctx, "capsule3");
    VM_registerNativeScript(ctx, "gml_Object_obj_ch2_capsule_Draw_0", capsuleDraw);
}
