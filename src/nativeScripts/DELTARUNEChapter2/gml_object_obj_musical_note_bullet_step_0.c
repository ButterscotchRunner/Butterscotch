#include "nativeScripts/native_runtime.h"

#include "instance.h"
#include "runner.h"
#include "vm_builtins.h"

#include <math.h>
#include <string.h>

#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

#define NOTE_VARS(X) \
    X(destroyable) X(f) X(bultype) X(angle_speed) X(destroypoints) X(timer) \
    X(copymake) X(grow) X(growtimer) X(growb) X(active) X(grazepoints) X(timepoints) \
    X(grazed) X(grazetimer) X(destroyonhit) X(target) X(inv) X(damage) X(element) \
    X(afterimage) X(updateimageangle)

static struct {
#define DECLARE_ID(name) int32_t name;
    NOTE_VARS(DECLARE_ID)
#undef DECLARE_ID
    int32_t afterimageObject;
    BuiltinFunc createDepth;
} cache;

#define NOTE_GET(inst, name) Instance_getSelfVar((inst), cache.name)
#define NOTE_REAL(inst, name) RValue_toReal(NOTE_GET(inst, name))
#define NOTE_SET(inst, name, value) Instance_setSelfVar((inst), cache.name, RValue_makeReal((GMLReal)(value)))

static void musicalNoteInit(Instance* self) {
    NOTE_SET(self, grazed, 0);
    NOTE_SET(self, grazetimer, 0);
    NOTE_SET(self, destroyonhit, 1);
    NOTE_SET(self, target, 0);
    NOTE_SET(self, inv, 60);
    NOTE_SET(self, damage, 10);
    NOTE_SET(self, element, 0);
    NOTE_SET(self, grazepoints, 1);
    NOTE_SET(self, timepoints, 1);
    NOTE_SET(self, active, 1);
    NOTE_SET(self, updateimageangle, 0);
    NOTE_SET(self, destroyable, 1);
    NOTE_SET(self, f, 2);
    NOTE_SET(self, angle_speed, 0);
    NOTE_SET(self, destroypoints, 1);
    NOTE_SET(self, timer, 0);
}

static bool musicalNoteCreate(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    musicalNoteInit(self);
    NOTE_SET(self, bultype, 0);
    NOTE_SET(self, copymake, 0);
    NOTE_SET(self, grow, 0);
    NOTE_SET(self, growtimer, 0);
    NOTE_SET(self, growb, 0);
    *outResult = RValue_makeUndefined();
    return true;
}

static bool musicalNoteSegmentCreate(VMContext* ctx, RValue* outResult) {
    musicalNoteInit(ctx->currentCallFrame->self);
    *outResult = RValue_makeUndefined();
    return true;
}

static GMLReal musicalNoteGrowScale(GMLReal time, GMLReal epsilon) {
    GMLReal eased;
    if (NativeScript_compareReals(time, 0, epsilon) == 0) {
        eased = 0;
    } else if (NativeScript_compareReals(time, 1, epsilon) == 0) {
        eased = 1;
    } else {
        GMLReal period = (GMLReal)0.3;
        GMLReal shift = (period / (2 * (GMLReal)M_PI)) * GMLReal_asin(1);
        eased = (GMLReal_pow(2, -10 * time) *
            GMLReal_sin(((time - shift) * (2 * (GMLReal)M_PI)) / period)) + 1;
    }
    GMLReal scale = (GMLReal)0.2 + ((GMLReal)1.5 - (GMLReal)0.2) * eased;
#ifdef USE_FLOAT_REALS
    if (scale == (GMLReal)0.2) scale = GMLReal_nextafter((GMLReal)0.2, (GMLReal)1.5);
#endif
    return scale;
}

static bool musicalNoteStep(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    GMLReal epsilon = ctx->runner->mathEpsilon;
    GMLReal timer = NOTE_REAL(self, timer) + 1;
    NOTE_SET(self, timer, timer);
    if (NativeScript_compareReals(timer, 90, epsilon) > 0) {
        NOTE_SET(self, active, 0);
        self->imageAlpha = (float)((GMLReal)self->imageAlpha - (GMLReal)0.25);
        if (NativeScript_compareReals(self->imageAlpha, 0, epsilon) < 0)
            Runner_destroyInstance(ctx->runner, self, true);
    }

    if (NativeScript_compareReals(NOTE_REAL(self, copymake), 0, epsilon) > 0) {
        RValue args[] = {
            RValue_makeReal(self->x), RValue_makeReal(self->y),
            RValue_makeInt32(ctx->dataWin->objt.objects[self->objectIndex].depth),
            RValue_makeInt32(self->objectIndex),
        };
        RValue result = cache.createDepth(ctx, args, 4);
        Instance* child = VM_findInstanceByTarget(ctx, RValue_toInt32(result));
        RValue_free(&result);
        if (child != nullptr) {
            int32_t inherited[] = {
                cache.damage, cache.grazepoints, cache.timepoints, cache.inv,
                cache.target, cache.grazed, cache.grazetimer,
            };
            for (size_t i = 0; i < sizeof(inherited) / sizeof(inherited[0]); ++i) {
                RValue value = Instance_getSelfVar(self, inherited[i]);
                if (NativeScript_compareReals(RValue_toReal(value), -1, epsilon) != 0)
                    Instance_setSelfVar(child, inherited[i], value);
            }
            Instance_setSelfVar(child, cache.element, NOTE_GET(self, element));
            NOTE_SET(child, grazepoints, 0.1);
            NOTE_SET(child, timepoints, 0.01);
            NOTE_SET(child, timer, 87);
            VMBuiltins_setVariable(ctx, child, BUILTIN_VAR_SPRITE_INDEX, "sprite_index",
                RValue_makeInt32(self->spriteIndex), -1);
            VMBuiltins_setVariable(ctx, child, BUILTIN_VAR_DEPTH, "depth",
                RValue_makeReal(self->depth + 1), -1);
            VMBuiltins_setVariable(ctx, child, BUILTIN_VAR_IMAGE_ANGLE, "image_angle",
                RValue_makeReal(self->imageAngle), -1);
        }
        NOTE_SET(self, copymake, NOTE_REAL(self, copymake) - 1);
    }

    if (RValue_toBool(NOTE_GET(self, grow))) {
        GMLReal growtimer = NOTE_REAL(self, growtimer) + 1;
        NOTE_SET(self, growtimer, growtimer);
        RValue scale = RValue_makeReal(musicalNoteGrowScale(growtimer / 10, epsilon));
        VMBuiltins_setVariable(ctx, self, BUILTIN_VAR_IMAGE_XSCALE, "image_xscale", scale, -1);
        VMBuiltins_setVariable(ctx, self, BUILTIN_VAR_IMAGE_YSCALE, "image_yscale", scale, -1);
        if (NativeScript_compareReals(growtimer, 10, epsilon) >= 0)
            NOTE_SET(self, grow, 0);
    }

    if (RValue_toBool(NOTE_GET(self, growb))) {
        GMLReal scale = (GMLReal)self->imageXscale +
            ((GMLReal_sin(NOTE_REAL(self, timer) / 2) * (GMLReal)0.04) + (GMLReal)0.012);
        VMBuiltins_setVariable(ctx, self, BUILTIN_VAR_IMAGE_XSCALE, "image_xscale",
            RValue_makeReal(scale), -1);
        int32_t object = cache.afterimageObject;
        RValue args[] = {
            RValue_makeReal(self->x), RValue_makeReal(self->y),
            RValue_makeInt32(ctx->dataWin->objt.objects[object].depth), RValue_makeInt32(object),
        };
        RValue result = cache.createDepth(ctx, args, 4);
        Instance_setSelfVar(self, cache.afterimage, result);
        Instance* afterimage = VM_findInstanceByTarget(ctx, RValue_toInt32(result));
        RValue_free(&result);
        if (afterimage != nullptr) {
            VMBuiltins_setVariable(ctx, afterimage, BUILTIN_VAR_SPRITE_INDEX, "sprite_index",
                RValue_makeInt32(self->spriteIndex), -1);
            VMBuiltins_setVariable(ctx, afterimage, BUILTIN_VAR_IMAGE_INDEX, "image_index",
                RValue_makeReal(self->imageIndex), -1);
            afterimage->imageBlend = self->imageBlend;
            afterimage->imageSpeed = 0;
            VMBuiltins_setVariable(ctx, afterimage, BUILTIN_VAR_DEPTH, "depth",
                RValue_makeReal(self->depth), -1);
            VMBuiltins_setVariable(ctx, afterimage, BUILTIN_VAR_IMAGE_XSCALE, "image_xscale",
                RValue_makeReal(self->imageXscale), -1);
            VMBuiltins_setVariable(ctx, afterimage, BUILTIN_VAR_IMAGE_YSCALE, "image_yscale",
                RValue_makeReal(self->imageYscale), -1);
            VMBuiltins_setVariable(ctx, afterimage, BUILTIN_VAR_IMAGE_ANGLE, "image_angle",
                RValue_makeReal(self->imageAngle), -1);
            afterimage->imageAlpha = 0.5f;
        }
    }
    *outResult = RValue_makeUndefined();
    return true;
}

static bool musicalNoteSegmentStep(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    GMLReal epsilon = ctx->runner->mathEpsilon;
    GMLReal timer = NOTE_REAL(self, timer) + 1;
    NOTE_SET(self, timer, timer);
    if (NativeScript_compareReals(timer, 90, epsilon) > 0) {
        self->imageAlpha = (float)((GMLReal)self->imageAlpha - (GMLReal)0.05);
        if (NativeScript_compareReals(self->imageAlpha, 0, epsilon) < 0)
            Runner_destroyInstance(ctx->runner, self, true);
    }
    if (NativeScript_compareReals(self->imageXscale, 0.75, epsilon) < 0)
        VMBuiltins_setVariable(ctx, self, BUILTIN_VAR_IMAGE_XSCALE, "image_xscale",
            RValue_makeReal((GMLReal)self->imageXscale + (GMLReal)0.01), -1);
    *outResult = RValue_makeUndefined();
    return true;
}

void NativeChapter2MusicalNoteBullet_register(VMContext* ctx) {
    cache.afterimageObject = -1;
    for (uint32_t i = 0; i < ctx->dataWin->objt.count; ++i) {
        const GameObject* object = &ctx->dataWin->objt.objects[i];
        if (object->present && strcmp(object->name, "obj_afterimage") == 0) {
            cache.afterimageObject = (int32_t)i;
            break;
        }
    }
    cache.createDepth = VM_findBuiltin(ctx, "instance_create_depth");
    if (cache.createDepth == nullptr || cache.afterimageObject < 0) return;

#define RESOLVE_SELF(name) cache.name = NativeScript_getSelfVarID(ctx, #name);
    NOTE_VARS(RESOLVE_SELF)
#undef RESOLVE_SELF
    VM_registerNativeScript(ctx, "gml_Object_obj_musical_note_bullet_Create_0", musicalNoteCreate);
    VM_registerNativeScript(ctx, "gml_Object_obj_musical_note_bullet_Step_0", musicalNoteStep);
    VM_registerNativeScript(ctx, "gml_Object_obj_musical_note_bullet_segment_Create_0", musicalNoteSegmentCreate);
    VM_registerNativeScript(ctx, "gml_Object_obj_musical_note_bullet_segment_Step_0", musicalNoteSegmentStep);
}
