#include "nativeScripts/native_runtime.h"

#include "collision.h"
#include "gml_array.h"
#include "instance.h"
#include "renderer.h"
#include "runner.h"
#include "stb_ds.h"
#include "vm_builtins.h"
#include "sprite_culling.h"

#include <string.h>

#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

#define CAR_VARS(X) \
    X(walkdir) X(endme) X(active) X(alwayswalking) X(walking) X(myspeed) \
    X(groupcheck) X(touchcon) X(buffer) \
    X(timefactor) X(touchtimer) X(spintimer) X(name) X(fun) \
    X(madeblock) X(myblock) X(turned) X(car) X(remspeed) X(group) \
    X(speedadjust) X(idealspeed) X(freshness) X(downframetimer) X(animsiner) \
    X(downframe) X(walkx) X(walky) X(walklerp) X(__arg0) X(__marker) X(__ii) \
    X(lastmarker) X(goal_y_pos) X(__mover) X(follow) X(goaly) X(_mmm) \
    X(target) X(movex) X(movey) X(movemax) X(charmarker)

#define CAR_OBJECTS(X) \
    X(obj_solidenemy_2) X(obj_cutscene_master) X(obj_traffic_switch) \
    X(obj_mainchara) X(obj_noelle_city_traffic_2) X(obj_caterpillarchara) \
    X(obj_soliddark) X(obj_carTurner) X(obj_traffic_car) X(obj_charmarker) X(obj_move_to_point)

#define CAR_SPRITES(X) \
    X(spr_noelle_shocked_dw) X(spr_traffic_car_legs) \
    X(spr_traffic_car_side_legs_only) X(spr_traffic_car_side)

static struct {
#define DECLARE_ID(name) int32_t name;
    CAR_VARS(DECLARE_ID)
    CAR_OBJECTS(DECLARE_ID)
    CAR_SPRITES(DECLARE_ID)
#undef DECLARE_ID
    int32_t interact, facing, cinstance, darkzone, mansionTraffic, driveSound, markerChar;
    BuiltinFunc instancePlace, distanceToObject;
} cache;

typedef enum {
    CAR_ALPHA_HIT,
    CAR_ALPHA_FOLLOWER_HIT,
    CAR_ALPHA_RECOVER,
    CAR_ALPHA_FOLLOWER_RECOVER
} TrafficCarAlphaMode;

enum { CAR_BOUNDS_PRECHECK_LIMIT = 8 };

#define CAR_GET(inst, name) Instance_getSelfVar((inst), cache.name)
#define CAR_REAL(inst, name) RValue_toReal(CAR_GET(inst, name))
#define CAR_SET(inst, name, value) Instance_setSelfVar((inst), cache.name, RValue_makeReal((GMLReal)(value)))
#define CAR_CMP(a, b) NativeScript_compareReals((a), (b), epsilon)
#define CAR_EQ(inst, name, value) (CAR_CMP(CAR_REAL(inst, name), (value)) == 0)

static bool trafficCarString(RValue value, const char* text) {
    return value.type == RVALUE_STRING && strcmp(value.string, text) == 0;
}

static void trafficCarSetBuiltin(VMContext* ctx, Instance* inst, int16_t var, GMLReal value) {
    VMBuiltins_setVariable(ctx, inst, var, nullptr, RValue_makeReal(value), -1);
}

static Instance* trafficCarCreate(VMContext* ctx, Instance* creator, GMLReal x, GMLReal y, int32_t object) {
    Instance* child = Runner_createInstance(ctx->runner, x, y, object);
    if (child != nullptr && ctx->creatorVarID >= 0)
        Instance_setSelfVar(child, ctx->creatorVarID, RValue_makeReal((GMLReal)creator->instanceId));
    return child;
}

static void trafficCarDestroyTarget(VMContext* ctx, int32_t target) {
    Runner* runner = ctx->runner;
    int32_t base = Runner_pushInstancesForTarget(runner, target);
    int32_t end = (int32_t)arrlen(runner->instanceSnapshots);
    for (int32_t i = base; i < end; ++i) {
        Instance* inst = runner->instanceSnapshots[i];
        if (inst->active) Runner_destroyInstance(runner, inst, true);
    }
    Runner_popInstanceSnapshot(runner, base);
}

static void trafficCarCharacterAlpha(VMContext* ctx, int32_t object, TrafficCarAlphaMode mode) {
    Runner* runner = ctx->runner;
    GMLReal epsilon = runner->mathEpsilon;
    int32_t base = Runner_pushInstancesOfObject(runner, object);
    int32_t end = (int32_t)arrlen(runner->instanceSnapshots);
    for (int32_t i = base; i < end; ++i) {
        Instance* inst = runner->instanceSnapshots[i];
        if (!inst->active) continue;
        if (mode == CAR_ALPHA_HIT ||
            (mode == CAR_ALPHA_FOLLOWER_HIT && CAR_CMP(inst->imageAlpha, (GMLReal)0.5) >= 0))
            inst->imageAlpha = 0.5f;
        if (mode == CAR_ALPHA_RECOVER ||
            (mode == CAR_ALPHA_FOLLOWER_RECOVER && CAR_CMP(inst->imageAlpha, (GMLReal)0.5) == 0))
            inst->imageAlpha = 1;
    }
    Runner_popInstanceSnapshot(runner, base);
}

static void trafficCarArraySet(VMContext* ctx, Instance* inst, int32_t var, int32_t index, GMLReal value) {
    RValue* slot = IntRValueHashMap_getOrInsertUndefined(&inst->selfVars, var);
    VM_setArrayElement(ctx, slot, index, RValue_makeReal(value));
}

static bool trafficCarMayMeet(Runner* runner, Instance* self, int32_t object) {
    Instance** targets = runner->instancesByObject[object];
    int32_t count = (int32_t)arrlen(targets);
    if (count > CAR_BOUNDS_PRECHECK_LIMIT) return true;
    if (count == 0) return false;
    InstanceBBox car = Collision_computeBBox(runner, self);
    if (!car.valid) return false;
    for (int32_t i = 0; i < count; ++i) {
        Instance* target = targets[i];
        if (!target->active || target == self) continue;
        InstanceBBox other = Collision_computeBBox(runner, target);
        if (other.valid && car.left < other.right && other.left < car.right &&
            car.top < other.bottom && other.top < car.bottom)
            return true;
    }
    return false;
}

static bool trafficCarCreateEvent(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    CAR_SET(self, myspeed, 18);
    CAR_SET(self, remspeed, 18);
    CAR_SET(self, active, 1);
    CAR_SET(self, walking, 0);
    CAR_SET(self, walklerp, 0);
    CAR_SET(self, animsiner, 0);
    CAR_SET(self, downframetimer, 0);
    CAR_SET(self, downframe, 0);
    CAR_SET(self, walky, 0);
    CAR_SET(self, walkx, 0);
    CAR_SET(self, groupcheck, 0);
    CAR_SET(self, touchcon, 0);
    CAR_SET(self, buffer, 0);
    CAR_SET(self, endme, 0);
    CAR_SET(self, touchtimer, 0);
    CAR_SET(self, myblock, 0);
    CAR_SET(self, alwayswalking, 0);
    trafficCarSetBuiltin(ctx, self, BUILTIN_VAR_IMAGE_XSCALE, 2);
    trafficCarSetBuiltin(ctx, self, BUILTIN_VAR_IMAGE_YSCALE, 2);
    CAR_SET(self, madeblock, 0);
    Instance_setSelfVar(self, cache.walkdir, RValue_makeString("down"));
    CAR_SET(self, spintimer, 0);
    CAR_SET(self, speedadjust, 0);
    CAR_SET(self, freshness, 0);
    Runner* runner = ctx->runner;
    int32_t base = Runner_pushInstancesOfObject(runner, cache.obj_traffic_car);
    int32_t end = (int32_t)arrlen(runner->instanceSnapshots);
    for (int32_t i = base; i < end; ++i) {
        Instance* car = runner->instanceSnapshots[i];
        if (car->active) CAR_SET(car, freshness, CAR_REAL(car, freshness) + 1);
    }
    Runner_popInstanceSnapshot(runner, base);
    CAR_SET(self, turned, 0);
    *outResult = RValue_makeUndefined();
    return true;
}

static void trafficCarMoveCharacter(VMContext* ctx, Instance* character, Instance* marker,
    GMLReal goalY, int32_t type) {
    Instance* mover = trafficCarCreate(ctx, character, character->x, character->y, cache.obj_move_to_point);
    CAR_SET(character, _mmm, mover != nullptr ? (GMLReal)mover->instanceId : INSTANCE_NOONE);
    if (mover != nullptr) {
        CAR_SET(mover, target, character->instanceId);
        CAR_SET(mover, movex, marker->x);
        CAR_SET(mover, movey, goalY);
        CAR_SET(mover, movemax, 30);
    }
    Instance_setSelfVar(character, cache.__mover, CAR_GET(character, _mmm));
    if (mover != nullptr) CAR_SET(mover, charmarker, type);
}

static void trafficCarMoveToMarkers(VMContext* ctx, Instance* self) {
    Runner* runner = ctx->runner;
    Instance* global = ctx->globalScopeInstance;
    GMLReal epsilon = runner->mathEpsilon;
    CAR_SET(self, __arg0, -1);
    int32_t base = Runner_pushInstancesOfObject(runner, cache.obj_charmarker);
    int32_t end = (int32_t)arrlen(runner->instanceSnapshots);
    for (int32_t i = base; i < end; ++i) {
        Instance* marker = runner->instanceSnapshots[i];
        if (marker->active && CAR_EQ(marker, lastmarker, 1))
            Instance_setSelfVar(self, cache.__arg0, CAR_GET(marker, group));
    }
    GMLReal group = CAR_REAL(self, __arg0);
    for (int32_t i = base; i < end; ++i) {
        Instance* marker = runner->instanceSnapshots[i];
        if (marker->active) CAR_SET(marker, __arg0, group);
    }
    for (int32_t i = 0; i < 3; ++i)
        trafficCarArraySet(ctx, self, cache.__marker, i, -1);
    for (int32_t i = base; i < end; ++i) {
        Instance* marker = runner->instanceSnapshots[i];
        if (!marker->active || CAR_CMP(CAR_REAL(marker, group), CAR_REAL(marker, __arg0)) != 0)
            continue;
        for (int32_t j = 0; j < 3; ++j) {
            if (CAR_EQ(marker, markerChar, j))
                trafficCarArraySet(ctx, self, cache.__marker, j, marker->instanceId);
        }
    }
    Runner_popInstanceSnapshot(runner, base);
    RValue markers = CAR_GET(self, __marker);
    int32_t ids[3];
    for (int32_t i = 0; i < 3; ++i)
        ids[i] = RValue_toInt32(GMLArray_getOnArrayRef(&markers, i));
    if (ids[0] != -1 && ids[1] == -1) {
        ids[1] = ids[0];
        trafficCarArraySet(ctx, self, cache.__marker, 1, ids[1]);
    }
    if (ids[1] != -1 && ids[2] == -1) {
        ids[2] = ids[1];
        trafficCarArraySet(ctx, self, cache.__marker, 2, ids[2]);
    }
    if (ids[0] != -1) {
        base = Runner_pushInstancesOfObject(runner, cache.obj_mainchara);
        end = (int32_t)arrlen(runner->instanceSnapshots);
        for (int32_t i = base; i < end; ++i) {
            Instance* character = runner->instanceSnapshots[i];
            if (!character->active) continue;
            CAR_SET(character, __marker, ids[0]);
            CAR_SET(character, fun, 1);
            Instance* marker = VM_findInstanceByTarget(ctx, ids[0]);
            if (marker != nullptr)
                trafficCarMoveCharacter(ctx, character, marker, CAR_REAL(marker, goal_y_pos), 1);
        }
        Runner_popInstanceSnapshot(runner, base);
    }
    for (int32_t i = 0; i < 2; ++i) {
        CAR_SET(self, __ii, i);
        RValue characters = CAR_GET(global, cinstance);
        int32_t target = RValue_toInt32(GMLArray_getOnArrayRef(&characters, i));
        if (target <= 0 || ids[i + 1] == -1 || VM_findInstanceByTarget(ctx, target) == nullptr)
            continue;
        Instance* marker = VM_findInstanceByTarget(ctx, ids[i + 1]);
        base = Runner_pushInstancesForTarget(runner, target);
        end = (int32_t)arrlen(runner->instanceSnapshots);
        for (int32_t j = base; j < end; ++j) {
            Instance* character = runner->instanceSnapshots[j];
            if (!character->active) continue;
            CAR_SET(character, __marker, ids[i + 1]);
            CAR_SET(character, fun, 1);
            CAR_SET(character, follow, 0);
            if (marker == nullptr) continue;
            GMLReal goalY = CAR_REAL(marker, goal_y_pos);
            CAR_SET(character, goaly, goalY);
            if (trafficCarString(CAR_GET(character, name), "susie")) {
                if (CAR_EQ(global, darkzone, 1)) goalY -= 16;
                if (CAR_EQ(global, darkzone, 0)) goalY -= 6;
            } else {
                goalY -= 12;
            }
            CAR_SET(character, goaly, goalY);
            trafficCarMoveCharacter(ctx, character, marker, goalY, 2);
        }
        Runner_popInstanceSnapshot(runner, base);
    }
    CAR_SET(self, __ii, 2);
}

static bool trafficCarStep(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    Instance* global = ctx->globalScopeInstance;
    Runner* runner = ctx->runner;
    GMLReal epsilon = runner->mathEpsilon;
    GMLReal height = RValue_toReal(VMBuiltins_getVariable(ctx, self, BUILTIN_VAR_SPRITE_HEIGHT, nullptr, -1));
    GMLReal depth = 100000 - ((GMLReal)self->y * 10 + height * 10);
    if (RValue_toInt32(RValue_makeReal(depth)) != self->depth)
        trafficCarSetBuiltin(ctx, self, BUILTIN_VAR_DEPTH, depth);
    GMLReal width = RValue_toReal(VMBuiltins_getVariable(ctx, self, BUILTIN_VAR_SPRITE_WIDTH, nullptr, -1));
    RValue direction = CAR_GET(self, walkdir);
    bool down = trafficCarString(direction, "down");
    bool right = trafficCarString(direction, "right");
    bool left = trafficCarString(direction, "left");
    if (down && CAR_CMP(self->y, runner->currentRoom->height + 30) >= 0)
        CAR_SET(self, endme, 1);
    if (right && CAR_CMP(self->x, runner->currentRoom->width + width * 2) >= 0)
        CAR_SET(self, endme, 1);
    if (left && CAR_CMP(self->x, 0 - width * 2) <= 0)
        CAR_SET(self, endme, 1);
    if (trafficCarMayMeet(runner, self, cache.obj_solidenemy_2) &&
        VMBuiltins_placeMeeting(runner, self, self->x, self->y, cache.obj_solidenemy_2))
        CAR_SET(self, endme, 1);
    if ((CAR_EQ(global, interact, 0) || VM_findInstanceByTarget(ctx, cache.obj_cutscene_master) != nullptr) &&
        CAR_EQ(self, active, 1)) {
        GMLReal alwayswalking = CAR_REAL(self, alwayswalking);
        if (CAR_CMP(alwayswalking, 1) == 0) CAR_SET(self, walking, 1);
        GMLReal walking = CAR_REAL(self, walking);
        GMLReal speed = CAR_REAL(self, myspeed);
        if (down) {
            if (CAR_CMP(walking, 0) == 0)
                trafficCarSetBuiltin(ctx, self, BUILTIN_VAR_Y, self->y + speed);
            if (CAR_CMP(walking, 1) == 0 && CAR_CMP(alwayswalking, 0) == 0)
                trafficCarSetBuiltin(ctx, self, BUILTIN_VAR_Y, self->y + speed / 4);
            if (CAR_CMP(alwayswalking, 1) == 0)
                trafficCarSetBuiltin(ctx, self, BUILTIN_VAR_Y, self->y + speed);
        }
        if (left) {
            if (CAR_CMP(walking, 0) == 0)
                trafficCarSetBuiltin(ctx, self, BUILTIN_VAR_X, self->x - speed);
            if (CAR_CMP(walking, 1) == 0)
                trafficCarSetBuiltin(ctx, self, BUILTIN_VAR_X, self->x - speed / 4);
        }
        if (right) {
            if (CAR_CMP(walking, 0) == 0)
                trafficCarSetBuiltin(ctx, self, BUILTIN_VAR_X, self->x + speed);
            if (CAR_CMP(walking, 1) == 0)
                trafficCarSetBuiltin(ctx, self, BUILTIN_VAR_X, self->x + speed / 4);
        }
    }
    if (CAR_EQ(self, touchcon, 1)) {
        int32_t base = Runner_pushInstancesOfObject(runner, cache.obj_traffic_switch);
        int32_t end = (int32_t)arrlen(runner->instanceSnapshots);
        for (int32_t i = base; i < end; ++i) {
            Instance* inst = runner->instanceSnapshots[i];
            if (inst->active && runner->currentRoomIndex == cache.mansionTraffic &&
                CAR_CMP(CAR_REAL(inst, timefactor), 45) < 0)
                CAR_SET(inst, timefactor, CAR_REAL(inst, timefactor) + 1);
        }
        Runner_popInstanceSnapshot(runner, base);
        CAR_SET(self, touchtimer, 0);
        CAR_SET(self, spintimer, 0);
        CAR_SET(self, touchcon, 2);
        AudioSystem* audio = runner->audioSystem;
        if (audio != nullptr)
            audio->vtable->playSound(audio, cache.driveSound, 50, false);
        trafficCarCharacterAlpha(ctx, cache.obj_mainchara, CAR_ALPHA_HIT);
        Instance* noelle = VM_findInstanceByTarget(ctx, cache.obj_noelle_city_traffic_2);
        Instance* follower = VM_findInstanceByTarget(ctx, cache.obj_caterpillarchara);
        if (noelle != nullptr && follower != nullptr) {
            GMLReal x = noelle->x, y = noelle->y;
            base = Runner_pushInstancesOfObject(runner, cache.obj_caterpillarchara);
            end = (int32_t)arrlen(runner->instanceSnapshots);
            for (int32_t i = base; i < end; ++i) {
                Instance* inst = runner->instanceSnapshots[i];
                if (!inst->active) continue;
                trafficCarSetBuiltin(ctx, inst, BUILTIN_VAR_X, x);
                trafficCarSetBuiltin(ctx, inst, BUILTIN_VAR_Y, y);
            }
            Runner_popInstanceSnapshot(runner, base);
            if (trafficCarString(CAR_GET(follower, name), "noelle")) {
                base = Runner_pushInstancesOfObject(runner, cache.obj_caterpillarchara);
                end = (int32_t)arrlen(runner->instanceSnapshots);
                for (int32_t i = base; i < end; ++i) {
                    Instance* inst = runner->instanceSnapshots[i];
                    if (inst->active)
                        trafficCarSetBuiltin(ctx, inst, BUILTIN_VAR_SPRITE_INDEX, cache.spr_noelle_shocked_dw);
                }
                Runner_popInstanceSnapshot(runner, base);
            }
            trafficCarDestroyTarget(ctx, cache.obj_noelle_city_traffic_2);
        }
        trafficCarCharacterAlpha(ctx, cache.obj_caterpillarchara, CAR_ALPHA_FOLLOWER_HIT);
        CAR_SET(global, facing, 0);
        trafficCarMoveToMarkers(ctx, self);
    }
    if (CAR_EQ(self, touchcon, 2)) {
        CAR_SET(self, touchtimer, CAR_REAL(self, touchtimer) + 1);
        CAR_SET(self, spintimer, CAR_REAL(self, spintimer) + 1);
        if (CAR_CMP(CAR_REAL(self, spintimer), 4) >= 0) {
            if (CAR_EQ(global, facing, 2)) CAR_SET(global, facing, 3);
            if (CAR_EQ(global, facing, 1)) CAR_SET(global, facing, 2);
            if (CAR_EQ(global, facing, 0)) CAR_SET(global, facing, 1);
            else if (CAR_EQ(global, facing, 3)) CAR_SET(global, facing, 0);
            CAR_SET(self, spintimer, 0);
        }
        if (CAR_CMP(CAR_REAL(self, touchtimer), 30) >= 0) {
            CAR_SET(self, touchtimer, 0);
            CAR_SET(self, touchcon, 0);
            trafficCarCharacterAlpha(ctx, cache.obj_mainchara, CAR_ALPHA_RECOVER);
            trafficCarCharacterAlpha(ctx, cache.obj_caterpillarchara, CAR_ALPHA_FOLLOWER_RECOVER);
            CAR_SET(global, facing, 0);
            CAR_SET(global, interact, 0);
        }
    }
    CAR_SET(self, buffer, CAR_REAL(self, buffer) - 1);
    if (CAR_EQ(self, active, 0) && CAR_EQ(self, madeblock, 0)) {
        GMLReal left = RValue_toReal(VMBuiltins_getVariable(ctx, self, BUILTIN_VAR_BBOX_LEFT, nullptr, -1));
        GMLReal top = RValue_toReal(VMBuiltins_getVariable(ctx, self, BUILTIN_VAR_BBOX_TOP, nullptr, -1));
        Instance* block = trafficCarCreate(ctx, self, left, top, cache.obj_soliddark);
        CAR_SET(self, myblock, block != nullptr ? (GMLReal)block->instanceId : INSTANCE_NOONE);
        if (block != nullptr) {
            GMLReal right = RValue_toReal(VMBuiltins_getVariable(ctx, self, BUILTIN_VAR_BBOX_RIGHT, nullptr, -1));
            trafficCarSetBuiltin(ctx, block, BUILTIN_VAR_IMAGE_XSCALE, (right - left) / 40);
            GMLReal bottom = RValue_toReal(VMBuiltins_getVariable(ctx, self, BUILTIN_VAR_BBOX_BOTTOM, nullptr, -1));
            trafficCarSetBuiltin(ctx, block, BUILTIN_VAR_IMAGE_YSCALE, (bottom - top) / 40);
        }
        CAR_SET(self, madeblock, 1);
    }
    if (CAR_EQ(self, active, 1) && CAR_EQ(self, madeblock, 1)) {
        trafficCarDestroyTarget(ctx, RValue_toInt32(CAR_GET(self, myblock)));
        CAR_SET(self, madeblock, 0);
    }
    if (CAR_EQ(self, turned, 0) &&
        trafficCarMayMeet(runner, self, cache.obj_carTurner) &&
        VMBuiltins_placeMeeting(runner, self, self->x, self->y, cache.obj_carTurner)) {
        Instance* car = trafficCarCreate(ctx, self, self->x, self->y, cache.obj_traffic_car);
        CAR_SET(self, car, car != nullptr ? (GMLReal)car->instanceId : INSTANCE_NOONE);
        if (car != nullptr) {
            const int32_t inherited[] = { cache.myspeed, cache.remspeed, cache.group,
                cache.walking, cache.active, cache.touchcon, cache.touchtimer };
            for (size_t i = 0; i < sizeof(inherited) / sizeof(inherited[0]); ++i)
                Instance_setSelfVar(car, inherited[i], Instance_getSelfVar(self, inherited[i]));
            Instance_setSelfVar(car, cache.walkdir, RValue_makeString("right"));
            CAR_SET(car, speedadjust, 1);
            CAR_SET(car, turned, 1);
        }
        if (CAR_EQ(self, madeblock, 1))
            trafficCarDestroyTarget(ctx, RValue_toInt32(CAR_GET(self, myblock)));
        CAR_SET(self, endme, 1);
    }
    if (CAR_EQ(self, endme, 1)) {
        CAR_SET(self, active, 0);
        self->visible = false;
        if (CAR_EQ(self, touchcon, 0)) {
            if (RValue_toBool(CAR_GET(self, madeblock)))
                trafficCarDestroyTarget(ctx, RValue_toInt32(CAR_GET(self, myblock)));
            Runner_destroyInstance(runner, self, true);
        }
    }
    if (RValue_toBool(CAR_GET(self, speedadjust))) {
        RValue target = RValue_makeReal(cache.obj_mainchara);
        GMLReal distance = RValue_toReal(cache.distanceToObject(ctx, &target, 1));
        if (CAR_CMP(distance, 200) >= 0) CAR_SET(self, idealspeed, 24);
        if (CAR_CMP(distance, 200) < 0)
            CAR_SET(self, idealspeed, GMLReal_fmax(distance / 16, 10));
        GMLReal speed = CAR_REAL(self, myspeed);
        GMLReal ideal = CAR_REAL(self, idealspeed);
        if (CAR_CMP(speed, ideal) < 0) {
            speed += 1;
            if (CAR_CMP(speed, ideal) > 0) speed = ideal;
        } else {
            speed -= 1;
            if (CAR_CMP(speed, ideal) < 0) speed = ideal;
        }
        CAR_SET(self, myspeed, speed);
        RValue args[] = { RValue_makeReal(self->x), RValue_makeReal(self->y),
            RValue_makeReal(cache.obj_traffic_car) };
        RValue hit = trafficCarMayMeet(runner, self, cache.obj_traffic_car)
            ? cache.instancePlace(ctx, args, 3) : RValue_makeReal(INSTANCE_NOONE);
        if (CAR_CMP(RValue_toReal(hit), INSTANCE_NOONE) != 0) {
            Instance* car = VM_findInstanceByTarget(ctx, RValue_toInt32(hit));
            if (car != nullptr && CAR_CMP(CAR_REAL(car, freshness), CAR_REAL(self, freshness)) > 0) {
                trafficCarSetBuiltin(ctx, self, BUILTIN_VAR_Y, (GMLReal)self->y - 12);
                speed = CAR_REAL(self, myspeed) - 12;
                CAR_SET(self, myspeed, speed);
                CAR_SET(self, myspeed, GMLReal_fmin(GMLReal_fmax(speed, 0), 24));
            }
        }
    }
    *outResult = RValue_makeUndefined();
    return true;
}

static bool trafficCarDraw(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    Renderer* renderer = ctx->runner->renderer;
    if (renderer == nullptr) return false;
    GMLReal epsilon = ctx->runner->mathEpsilon;
    GMLReal timer = CAR_REAL(self, downframetimer) + 1;
    CAR_SET(self, downframetimer, timer);
    GMLReal phase = CAR_REAL(self, animsiner) + 1;
    CAR_SET(self, animsiner, phase);
    if (CAR_CMP(timer, 3) >= 0) {
        CAR_SET(self, downframe, CAR_EQ(self, downframe, 0) ? 1 : 0);
        CAR_SET(self, downframetimer, 0);
    }
    GMLReal frame = CAR_REAL(self, downframe);
    GMLReal walkx = CAR_REAL(self, walkx), walky = CAR_REAL(self, walky);
    RValue direction = CAR_GET(self, walkdir);
    GMLReal x = self->x, y = self->y;
#ifdef PLATFORM_3DS
    float view[4];
    bool cull = chapter2GetSpriteCullRect(ctx->runner, renderer, view);
#define CAR_VISIBLE(sprite, x, y, sx, sy) \
    (!cull || chapter2SpriteVisible(ctx->dataWin, view, (sprite), (float)(x), (float)(y), (float)(sx), (float)(sy)))
#else
#define CAR_VISIBLE(sprite, x, y, sx, sy) true
#endif
    if (trafficCarString(direction, "down")) {
        if (CAR_VISIBLE(cache.spr_traffic_car_legs, x, y + frame * 2, self->imageXscale, self->imageYscale))
            Renderer_drawSpriteExt(renderer, cache.spr_traffic_car_legs, (int32_t)(phase / 6),
                x, (float)(y + frame * 2), self->imageXscale, self->imageYscale, 0, 0xFFFFFF, self->imageAlpha);
        if (CAR_VISIBLE(self->spriteIndex, x + walkx, y + frame * 4 + walky, self->imageXscale, self->imageYscale))
            Renderer_drawSpriteExt(renderer, self->spriteIndex, (int32_t)self->imageIndex,
                (float)(x + walkx), (float)(y + frame * 4 + walky),
                self->imageXscale, self->imageYscale, 0, 0xFFFFFF, self->imageAlpha);
    }
    bool left = trafficCarString(direction, "left");
    if (left || trafficCarString(direction, "right")) {
        GMLReal scale = self->imageXscale;
        if (left) {
            x += RValue_toReal(VMBuiltins_getVariable(ctx, self, BUILTIN_VAR_SPRITE_WIDTH, nullptr, -1));
            scale = -scale;
        }
        if (CAR_VISIBLE(cache.spr_traffic_car_side_legs_only, x, y + frame * 2 - 32, scale, self->imageYscale))
            Renderer_drawSpriteExt(renderer, cache.spr_traffic_car_side_legs_only, (int32_t)(phase / 6),
                x, (float)((y + frame * 2) - 32), scale, self->imageYscale, 0, 0xFFFFFF, self->imageAlpha);
        if (CAR_VISIBLE(cache.spr_traffic_car_side, x + walkx, y + frame * 4 + walky, scale, self->imageYscale))
            Renderer_drawSpriteExt(renderer, cache.spr_traffic_car_side, (int32_t)self->imageIndex,
                (float)(x + walkx), (float)(y + frame * 4 + walky),
                scale, self->imageYscale, 0, 0xFFFFFF, self->imageAlpha);
    }
#undef CAR_VISIBLE
    GMLReal amount = CAR_REAL(self, walklerp);
    if (CAR_EQ(self, walking, 1)) {
        amount += (GMLReal)0.01 + amount / 2;
        if (CAR_CMP(amount, 1) >= 0) amount = 1;
    } else {
        if (CAR_CMP(amount, 0) >= 0) amount *= (GMLReal)0.85;
        if (CAR_CMP(GMLReal_fabs(amount), (GMLReal)0.02) < 0) amount = 0;
        if (CAR_CMP(GMLReal_fabs(walkx), (GMLReal)0.02) < 0) CAR_SET(self, walkx, 0);
        if (CAR_CMP(GMLReal_fabs(walky), (GMLReal)0.02) < 0) CAR_SET(self, walky, 0);
    }
    CAR_SET(self, walklerp, amount);
    CAR_SET(self, walkx, GMLReal_sin(phase / 4) * amount * 2);
    walky = 0 + (amount - 0) * -26;
#ifdef USE_FLOAT_REALS
    if (walky == 0 && amount != 0) walky = GMLReal_nextafter(0, amount);
#endif
    CAR_SET(self, walky, walky);
    if (CAR_EQ(self, alwayswalking, 1)) CAR_SET(self, walky, -26);
    *outResult = RValue_makeUndefined();
    return true;
}

void NativeChapter2TrafficCar_register(VMContext* ctx) {
    static const struct {
        const char* name;
        int32_t* index;
    } objects[] = {
#define BINDING(name) { #name, &cache.name },
        CAR_OBJECTS(BINDING)
    }, sprites[] = {
        CAR_SPRITES(BINDING)
#undef BINDING
    };
    for (size_t i = 0; i < sizeof(objects) / sizeof(objects[0]); ++i) {
        *objects[i].index = -1;
        for (uint32_t j = 0; j < ctx->dataWin->objt.count; ++j) {
            const GameObject* object = &ctx->dataWin->objt.objects[j];
            if (object->present && strcmp(object->name, objects[i].name) == 0) {
                *objects[i].index = (int32_t)j;
                break;
            }
        }
        if (*objects[i].index < 0) return;
    }
    for (size_t i = 0; i < sizeof(sprites) / sizeof(sprites[0]); ++i) {
        *sprites[i].index = -1;
        for (uint32_t j = 0; j < ctx->dataWin->sprt.count; ++j) {
            const Sprite* sprite = &ctx->dataWin->sprt.sprites[j];
            if (sprite->present && strcmp(sprite->name, sprites[i].name) == 0) {
                *sprites[i].index = (int32_t)j;
                break;
            }
        }
        if (*sprites[i].index < 0) return;
    }
    cache.mansionTraffic = -1;
    for (uint32_t i = 0; i < ctx->dataWin->room.count; ++i) {
        const char* name = ctx->dataWin->room.rooms[i].name;
        if (name != nullptr && strcmp(name, "room_dw_mansion_traffic") == 0)
            cache.mansionTraffic = (int32_t)i;
    }
    cache.driveSound = -1;
    for (uint32_t i = 0; i < ctx->dataWin->sond.count; ++i) {
        if (strcmp(ctx->dataWin->sond.sounds[i].name, "snd_cardrive") == 0)
            cache.driveSound = (int32_t)i;
    }
    cache.instancePlace = VM_findBuiltin(ctx, "instance_place");
    cache.distanceToObject = VM_findBuiltin(ctx, "distance_to_object");
    if (cache.mansionTraffic < 0 || cache.driveSound < 0 ||
        cache.instancePlace == nullptr || cache.distanceToObject == nullptr) return;
#define RESOLVE_SELF(name) cache.name = NativeScript_getSelfVarID(ctx, #name);
    CAR_VARS(RESOLVE_SELF)
#undef RESOLVE_SELF
    cache.interact = NativeScript_getGlobalVarID(ctx, "interact");
    cache.facing = NativeScript_getGlobalVarID(ctx, "facing");
    cache.cinstance = NativeScript_getGlobalVarID(ctx, "cinstance");
    cache.darkzone = NativeScript_getGlobalVarID(ctx, "darkzone");
    cache.markerChar = NativeScript_getSelfVarID(ctx, "char");
    VM_registerNativeScript(ctx, "gml_Object_obj_traffic_car_Create_0", trafficCarCreateEvent);
    VM_registerNativeScript(ctx, "gml_Object_obj_traffic_car_Step_0", trafficCarStep);
    VM_registerNativeScript(ctx, "gml_Object_obj_traffic_car_Draw_0", trafficCarDraw);
}
