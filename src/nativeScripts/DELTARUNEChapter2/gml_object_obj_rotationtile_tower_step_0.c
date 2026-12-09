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

#define TOWER_VARS(X) \
    X(drawx) X(drawy) X(init) X(i) X(tilemax) X(tile) X(ishole) X(phase) X(freeze) \
    X(timer) X(rx) X(ry) X(lx) X(falltimer) X(fallthreshhold) X(hole) X(mousecreate) \
    X(failure) X(move) X(tilecon) X(moving) X(blocked) X(__init) X(__positionx) \
    X(__positiony) X(__currentposition) X(__nextposition) X(__positionmax) X(__move) \
    X(__movedx) X(__movedy) X(__curmovedx) X(__curmovedy) X(__nextmovedx) \
    X(__nextmovedy) X(__movetimer) X(__positionframes) X(__con)

static struct {
#define DECLARE_ID(name) int32_t name;
    TOWER_VARS(DECLARE_ID)
#undef DECLARE_ID
    int32_t mouse, trigger;
    BuiltinFunc keyPressed;
} cache;

#define TOWER_GET(inst, name) Instance_getSelfVar((inst), cache.name)
#define TOWER_REAL(inst, name) RValue_toReal(TOWER_GET(inst, name))
#define TOWER_SET(inst, name, value) Instance_setSelfVar((inst), cache.name, RValue_makeReal((GMLReal)(value)))
#define TOWER_CMP(a, b) NativeScript_compareReals((a), (b), epsilon)
#define TOWER_EQ(inst, name, value) (TOWER_CMP(TOWER_REAL(inst, name), (value)) == 0)

static GMLReal towerArrayReal(Instance* inst, int32_t var, int32_t index) {
    RValue array = Instance_getSelfVar(inst, var);
    return RValue_toReal(GMLArray_getOnArrayRef(&array, index));
}

static void towerSetPosition(VMContext* ctx, Instance* inst, int16_t variable, GMLReal value) {
    VMBuiltins_setVariable(ctx, inst, variable, nullptr, RValue_makeReal(value), -1);
}

static void towerRotateTile(VMContext* ctx, Instance* tile) {
    GMLReal epsilon = ctx->runner->mathEpsilon;
    if (TOWER_EQ(tile, __init, 0)) {
        int32_t current = RValue_toInt32(TOWER_GET(tile, __currentposition));
        GMLReal x = towerArrayReal(tile, cache.__positionx, current);
        GMLReal y = towerArrayReal(tile, cache.__positiony, current);
        towerSetPosition(ctx, tile, BUILTIN_VAR_X, (GMLReal)tile->x + x);
        TOWER_SET(tile, __movedx, TOWER_REAL(tile, __movedx) + x);
        towerSetPosition(ctx, tile, BUILTIN_VAR_Y, (GMLReal)tile->y + y);
        TOWER_SET(tile, __movedy, TOWER_REAL(tile, __movedy) + y);
        Instance_setSelfVar(tile, cache.__nextposition, TOWER_GET(tile, __currentposition));
        TOWER_SET(tile, __init, 1);
    }
    if (TOWER_EQ(tile, __con, 0)) {
        if (TOWER_CMP(TOWER_REAL(tile, __move), 0) != 0) {
            GMLReal next = TOWER_REAL(tile, __currentposition) + TOWER_REAL(tile, __move);
            TOWER_SET(tile, __nextposition, next);
            if (TOWER_CMP(next, 0) < 0) {
                next = TOWER_REAL(tile, __positionmax);
                TOWER_SET(tile, __nextposition, next);
            }
            if (TOWER_CMP(next, TOWER_REAL(tile, __positionmax)) > 0)
                TOWER_SET(tile, __nextposition, 0);
        }
        if (TOWER_CMP(TOWER_REAL(tile, __nextposition), TOWER_REAL(tile, __currentposition)) != 0) {
            int32_t next = RValue_toInt32(TOWER_GET(tile, __nextposition));
            Instance_setSelfVar(tile, cache.__curmovedx, TOWER_GET(tile, __movedx));
            Instance_setSelfVar(tile, cache.__curmovedy, TOWER_GET(tile, __movedy));
            TOWER_SET(tile, __nextmovedx, towerArrayReal(tile, cache.__positionx, next));
            TOWER_SET(tile, __nextmovedy, towerArrayReal(tile, cache.__positiony, next));
            TOWER_SET(tile, __movetimer, 0);
            TOWER_SET(tile, __con, 1);
        }
    }
    if (TOWER_EQ(tile, __con, 1)) {
        TOWER_SET(tile, __movetimer, TOWER_REAL(tile, __movetimer) + 1);
        GMLReal frames = TOWER_REAL(tile, __positionframes);
        towerSetPosition(ctx, tile, BUILTIN_VAR_X, (GMLReal)tile->x +
            (TOWER_REAL(tile, __nextmovedx) - TOWER_REAL(tile, __movedx)) / frames);
        towerSetPosition(ctx, tile, BUILTIN_VAR_Y, (GMLReal)tile->y +
            (TOWER_REAL(tile, __nextmovedy) - TOWER_REAL(tile, __movedy)) / frames);
        if (TOWER_CMP(TOWER_REAL(tile, __movetimer), frames) >= 0) {
            int32_t next = RValue_toInt32(TOWER_GET(tile, __nextposition));
            TOWER_SET(tile, __movetimer, 0);
            TOWER_SET(tile, __con, 0);
            TOWER_SET(tile, __movedx, towerArrayReal(tile, cache.__positionx, next));
            TOWER_SET(tile, __movedy, towerArrayReal(tile, cache.__positiony, next));
            Instance_setSelfVar(tile, cache.__currentposition, TOWER_GET(tile, __nextposition));
        }
    }
}

static void towerRotateTarget(VMContext* ctx, int32_t target) {
    Runner* runner = ctx->runner;
    int32_t base = Runner_pushInstancesForTarget(runner, target);
    int32_t end = (int32_t)arrlen(runner->instanceSnapshots);
    for (int32_t i = base; i < end; ++i) {
        Instance* tile = runner->instanceSnapshots[i];
        if (tile->active) towerRotateTile(ctx, tile);
    }
    Runner_popInstanceSnapshot(runner, base);
}

static bool rotationTowerStep(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    Runner* runner = ctx->runner;
    GMLReal epsilon = runner->mathEpsilon;
    GMLReal phase = TOWER_REAL(self, phase);
    if (!TOWER_EQ(self, init, 1) ||
        (TOWER_CMP(phase, 0) != 0 && TOWER_CMP(phase, 1) != 0 && TOWER_CMP(phase, 2) != 0) ||
        (TOWER_CMP(phase, 2) == 0 && TOWER_CMP(self->x, TOWER_REAL(self, lx)) <= 0))
        return false;

    TOWER_SET(self, drawx, self->x);
    TOWER_SET(self, drawy, self->y);
    GMLReal blend = GMLReal_fmax(0, ((GMLReal)self->y - 240) / 240);
    self->imageBlend = Color_lerp(0xFFFFFF, 0, (float)blend);
    GMLReal tilemax = TOWER_REAL(self, tilemax);
    GMLReal i = 0;
    TOWER_SET(self, i, i);
    while (TOWER_CMP(i, tilemax) <= 0) {
        if (TOWER_CMP(towerArrayReal(self, cache.ishole, (int32_t)i), 0) == 0) {
            int32_t target = (int32_t)towerArrayReal(self, cache.tile, (int32_t)i);
            towerRotateTarget(ctx, target);
        }
        i += 1;
        TOWER_SET(self, i, i);
    }
    if (TOWER_EQ(self, phase, 0) && TOWER_EQ(self, freeze, 0)) {
        GMLReal timer = TOWER_REAL(self, timer) + 1;
        TOWER_SET(self, timer, timer);
        GMLReal rx = TOWER_REAL(self, rx);
        GMLReal ry = TOWER_REAL(self, ry);
        if (TOWER_CMP(self->x, rx) > 0 || TOWER_CMP(self->y, ry) > 0) {
            if (TOWER_CMP(self->x, rx) > 0)
                towerSetPosition(ctx, self, BUILTIN_VAR_X, (GMLReal)self->x - GMLReal_fmax(4, 20 - timer / 2));
            else
                towerSetPosition(ctx, self, BUILTIN_VAR_X, rx);
            if (TOWER_CMP(self->y, ry + 2) > 0) {
                GMLReal y = (GMLReal)self->y + (ry - (GMLReal)self->y) * (GMLReal)0.25;
                towerSetPosition(ctx, self, BUILTIN_VAR_Y, y);
            } else {
                towerSetPosition(ctx, self, BUILTIN_VAR_Y, ry);
            }
        } else {
            TOWER_SET(self, timer, 0);
            TOWER_SET(self, phase, 1);
            towerSetPosition(ctx, self, BUILTIN_VAR_X, rx);
            towerSetPosition(ctx, self, BUILTIN_VAR_Y, ry);
        }
    }
    if (TOWER_EQ(self, phase, 2))
        towerSetPosition(ctx, self, BUILTIN_VAR_X, (GMLReal)self->x -
            GMLReal_fmax(4, 10 - TOWER_REAL(self, timer) / 2));
    RValue key = RValue_makeReal(70);
    RValue pressed = cache.keyPressed(ctx, &key, 1);
    bool fPressed = RValue_toBool(pressed);
    RValue_free(&pressed);
    if (fPressed) TOWER_SET(self, falltimer, TOWER_REAL(self, fallthreshhold) - 15);

    Instance* hole = VM_findInstanceByTarget(ctx, RValue_toInt32(TOWER_GET(self, hole)));
    Instance* trigger = VM_findInstanceByTarget(ctx, cache.trigger);
    if ((hole != nullptr && TOWER_EQ(hole, mousecreate, 1)) ||
        VM_findInstanceByTarget(ctx, cache.mouse) != nullptr ||
        TOWER_CMP(TOWER_REAL(self, phase), 3) < 0 || TOWER_EQ(self, failure, 1) ||
        (trigger != nullptr && TOWER_EQ(trigger, blocked, 1)))
        TOWER_SET(self, move, 0);
    i = 0;
    TOWER_SET(self, i, i);
    while (TOWER_CMP(i, tilemax) <= 0) {
        if (TOWER_CMP(towerArrayReal(self, cache.ishole, (int32_t)i), 0) == 0) {
            int32_t target = (int32_t)towerArrayReal(self, cache.tile, (int32_t)i);
            Instance* tile = target > 0 ? VM_findInstanceByTarget(ctx, target) : nullptr;
            if (tile != nullptr && tile->active) {
                int32_t base = Runner_pushInstancesForTarget(runner, target);
                int32_t end = (int32_t)arrlen(runner->instanceSnapshots);
                for (int32_t j = base; j < end; ++j) {
                    Instance* child = runner->instanceSnapshots[j];
                    if (child->active) Instance_setSelfVar(child, cache.__move, TOWER_GET(self, move));
                }
                Runner_popInstanceSnapshot(runner, base);
                towerRotateTarget(ctx, target);
                tile = VM_findInstanceByTarget(ctx, target);
                if (tile != nullptr && tile->active)
                    Instance_setSelfVar(self, cache.tilecon, TOWER_GET(tile, __con));
            }
        }
        i += 1;
        TOWER_SET(self, i, i);
    }
    int32_t first = (int32_t)towerArrayReal(self, cache.tile, 0);
    Instance* tile = first > 0 ? VM_findInstanceByTarget(ctx, first) : nullptr;
    if (tile != nullptr && tile->active)
        Instance_setSelfVar(self, cache.moving, RValue_makeBool(!TOWER_EQ(tile, __con, 0)));
    *outResult = RValue_makeUndefined();
    return true;
}

void NativeChapter2RotationTowerStep_register(VMContext* ctx) {
    cache.mouse = -1;
    cache.trigger = -1;
    for (uint32_t i = 0; i < ctx->dataWin->objt.count; ++i) {
        const GameObject* object = &ctx->dataWin->objt.objects[i];
        if (!object->present) continue;
        if (strcmp(object->name, "obj_holemouse") == 0) cache.mouse = (int32_t)i;
        if (strcmp(object->name, "obj_mouseTowerTrigger") == 0) cache.trigger = (int32_t)i;
    }
    cache.keyPressed = VM_findBuiltin(ctx, "keyboard_check_pressed");
    if (cache.mouse < 0 || cache.trigger < 0 || cache.keyPressed == nullptr) return;
#define RESOLVE_SELF(name) cache.name = NativeScript_getSelfVarID(ctx, #name);
    TOWER_VARS(RESOLVE_SELF)
#undef RESOLVE_SELF
    VM_registerNativeScript(ctx, "gml_Object_obj_rotationtile_tower_Step_0", rotationTowerStep);
}
