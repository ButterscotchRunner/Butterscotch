#include "nativeScripts/native_runtime.h"

#include "gml_array.h"
#include "instance.h"
#include "renderer.h"
#include "runner.h"
#include "stb_ds.h"
#include "vm_builtins.h"

#include <string.h>

#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

static struct {
    int32_t init, tilemax, tile, staticTile, hole, i, remx, remy;
    int32_t puzSwitch, mouseKiller, mymoving, pattern, controlled, rotate, trigger, tracks;
} cache;

static void rotationTrackUpdateInstance(VMContext* ctx, Instance* inst, GMLReal x, GMLReal y,
    GMLReal alpha, uint32_t blend) {
    VMBuiltins_setVariable(ctx, inst, BUILTIN_VAR_X, nullptr, RValue_makeReal(x), -1);
    VMBuiltins_setVariable(ctx, inst, BUILTIN_VAR_Y, nullptr, RValue_makeReal(y), -1);
    inst->imageAlpha = (float)alpha;
    inst->imageBlend = blend;
}

static void rotationTrackMoveTarget(VMContext* ctx, int32_t target, GMLReal dx, GMLReal dy,
    GMLReal alpha, uint32_t blend, bool requireActive) {
    Instance* first = VM_findInstanceByTarget(ctx, target);
    if (first == nullptr || (requireActive && !first->active)) return;
    GMLReal x = (GMLReal)first->x + dx;
    GMLReal y = (GMLReal)first->y + dy;
    if (target >= INSTANCE_ID_BASE) {
        rotationTrackUpdateInstance(ctx, first, x, y, alpha, blend);
        return;
    }
    Runner* runner = ctx->runner;
    int32_t base = Runner_pushInstancesForTarget(runner, target);
    int32_t end = (int32_t)arrlen(runner->instanceSnapshots);
    for (int32_t k = base; k < end; ++k) {
        Instance* inst = runner->instanceSnapshots[k];
        if (!inst->active) continue;
        rotationTrackUpdateInstance(ctx, inst, x, y, alpha, blend);
    }
    Runner_popInstanceSnapshot(runner, base);
}

static void rotationTowerSetBuiltin(VMContext* ctx, int32_t target, int16_t var, GMLReal value) {
    if (target >= INSTANCE_ID_BASE) {
        Instance* inst = VM_findInstanceByTarget(ctx, target);
        if (inst != nullptr) VMBuiltins_setVariable(ctx, inst, var, nullptr, RValue_makeReal(value), -1);
        return;
    }
    Runner* runner = ctx->runner;
    int32_t base = Runner_pushInstancesForTarget(runner, target);
    int32_t end = (int32_t)arrlen(runner->instanceSnapshots);
    for (int32_t i = base; i < end; ++i) {
        Instance* inst = runner->instanceSnapshots[i];
        if (inst->active) VMBuiltins_setVariable(ctx, inst, var, nullptr, RValue_makeReal(value), -1);
    }
    Runner_popInstanceSnapshot(runner, base);
}

static bool rotationEndStep(VMContext* ctx, RValue* outResult, bool tower) {
    Instance* self = ctx->currentCallFrame->self;
    GMLReal epsilon = ctx->runner->mathEpsilon;
    if (NativeScript_compareReals(RValue_toReal(Instance_getSelfVar(self, cache.init)), 1, epsilon) == 0) {
        GMLReal dx = (GMLReal)self->x - self->xprevious;
        GMLReal dy = (GMLReal)self->y - self->yprevious;
        GMLReal tilemax = RValue_toReal(Instance_getSelfVar(self, cache.tilemax));
        RValue tiles = Instance_getSelfVar(self, cache.tile);
        GMLReal i = 0;
        Instance_setSelfVar(self, cache.i, RValue_makeReal(i));
        while (NativeScript_compareReals(i, tilemax, epsilon) <= 0) {
            int32_t target = RValue_toInt32(GMLArray_getOnArrayRef(&tiles, (int32_t)i));
            rotationTrackMoveTarget(ctx, target, dx, dy, self->imageAlpha, self->imageBlend, false);
            i += 1;
            Instance_setSelfVar(self, cache.i, RValue_makeReal(i));
        }
        RValue staticTiles = Instance_getSelfVar(self, cache.staticTile);
        for (int32_t j = 0; j <= 20; ++j) {
            Instance_setSelfVar(self, cache.i, RValue_makeReal(j));
            int32_t target = RValue_toInt32(GMLArray_getOnArrayRef(&staticTiles, j));
            if (target > 0)
                rotationTrackMoveTarget(ctx, target, dx, dy, self->imageAlpha, self->imageBlend, true);
        }
        Instance_setSelfVar(self, cache.i, RValue_makeReal(21));
        if (tower) {
            int32_t target = RValue_toInt32(Instance_getSelfVar(self, cache.puzSwitch));
            rotationTrackMoveTarget(ctx, target, dx, dy, self->imageAlpha, self->imageBlend, false);
            rotationTowerSetBuiltin(ctx, target, BUILTIN_VAR_DEPTH, (GMLReal)self->depth - 1);
        }
        rotationTrackMoveTarget(ctx, RValue_toInt32(Instance_getSelfVar(self, cache.hole)),
            dx, dy, self->imageAlpha, self->imageBlend, false);
    }
    Instance_setSelfVar(self, cache.remx, RValue_makeReal(self->xprevious));
    Instance_setSelfVar(self, cache.remy, RValue_makeReal(self->yprevious));
    if (tower) {
        int32_t target = RValue_toInt32(Instance_getSelfVar(self, cache.mouseKiller));
        rotationTowerSetBuiltin(ctx, target, BUILTIN_VAR_X, (GMLReal)self->x - 5);
        rotationTowerSetBuiltin(ctx, target, BUILTIN_VAR_Y, (GMLReal)self->y - 5);
    }
    *outResult = RValue_makeUndefined();
    return true;
}

static bool rotationTrackEndStep(VMContext* ctx, RValue* outResult) {
    return rotationEndStep(ctx, outResult, false);
}

static bool rotationTowerEndStep(VMContext* ctx, RValue* outResult) {
    return rotationEndStep(ctx, outResult, true);
}

static bool rotationTowerDraw(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    Renderer* renderer = ctx->runner->renderer;
    if (renderer == nullptr) return false;
    GMLReal epsilon = ctx->runner->mathEpsilon;
    Renderer_drawSelf(renderer, self);
    if (NativeScript_compareReals(RValue_toReal(Instance_getSelfVar(self, cache.init)), 1, epsilon) == 0) {
        Instance* trigger = VM_findInstanceByTarget(ctx, cache.trigger);
        if (trigger != nullptr) {
            bool moving = NativeScript_compareReals(
                RValue_toReal(Instance_getSelfVar(trigger, cache.controlled)), self->instanceId, epsilon) == 0 &&
                NativeScript_compareReals(RValue_toReal(Instance_getSelfVar(trigger, cache.rotate)), 1, epsilon) == 0;
            Instance_setSelfVar(self, cache.mymoving, RValue_makeReal(moving ? 1 : 0));
        }
        GMLReal moving = RValue_toReal(Instance_getSelfVar(self, cache.mymoving));
        GMLReal pattern = RValue_toReal(Instance_getSelfVar(self, cache.pattern));
        int32_t frame = (int32_t)((NativeScript_compareReals(pattern, 1, epsilon) == 0 ? 0 : 2) + moving);
        if (frame < 0) frame = (int32_t)self->imageIndex;
        Renderer_drawSpriteExt(renderer, cache.tracks, frame, self->x, self->y, 2, 2, 0, self->imageBlend, 1);
    }
    *outResult = RValue_makeUndefined();
    return true;
}

void NativeChapter2RotationTrackEndStep_register(VMContext* ctx) {
    cache.init = NativeScript_getSelfVarID(ctx, "init");
    cache.tilemax = NativeScript_getSelfVarID(ctx, "tilemax");
    cache.tile = NativeScript_getSelfVarID(ctx, "tile");
    cache.staticTile = NativeScript_getSelfVarID(ctx, "staticTile");
    cache.hole = NativeScript_getSelfVarID(ctx, "hole");
    cache.i = NativeScript_getSelfVarID(ctx, "i");
    cache.remx = NativeScript_getSelfVarID(ctx, "remx");
    cache.remy = NativeScript_getSelfVarID(ctx, "remy");
    cache.puzSwitch = NativeScript_getSelfVarID(ctx, "puzSwitch");
    cache.mouseKiller = NativeScript_getSelfVarID(ctx, "mouseKiller");
    cache.mymoving = NativeScript_getSelfVarID(ctx, "mymoving");
    cache.pattern = NativeScript_getSelfVarID(ctx, "pattern");
    cache.controlled = NativeScript_getSelfVarID(ctx, "controlled");
    cache.rotate = NativeScript_getSelfVarID(ctx, "rotate");
    VM_registerNativeScript(ctx, "gml_Object_obj_rotationTile_track1_Step_2", rotationTrackEndStep);
    VM_registerNativeScript(ctx, "gml_Object_obj_rotationTile_track2_Step_2", rotationTrackEndStep);
    VM_registerNativeScript(ctx, "gml_Object_obj_rotationTile_track3_Step_2", rotationTrackEndStep);
    VM_registerNativeScript(ctx, "gml_Object_obj_rotationtile_tower_Step_2", rotationTowerEndStep);
    cache.trigger = -1;
    cache.tracks = -1;
    for (uint32_t i = 0; i < ctx->dataWin->objt.count; ++i) {
        const GameObject* object = &ctx->dataWin->objt.objects[i];
        if (object->present && strcmp(object->name, "obj_mouseTowerTrigger") == 0)
            cache.trigger = (int32_t)i;
    }
    for (uint32_t i = 0; i < ctx->dataWin->sprt.count; ++i) {
        const Sprite* sprite = &ctx->dataWin->sprt.sprites[i];
        if (sprite->present && strcmp(sprite->name, "spr_mice3Tracks") == 0)
            cache.tracks = (int32_t)i;
    }
    if (cache.trigger >= 0 && cache.tracks >= 0)
        VM_registerNativeScript(ctx, "gml_Object_obj_rotationtile_tower_Draw_0", rotationTowerDraw);
}
