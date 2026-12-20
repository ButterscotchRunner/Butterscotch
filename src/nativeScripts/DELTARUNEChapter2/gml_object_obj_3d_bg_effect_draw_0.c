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

typedef struct {
    GMLReal width, x, y, yscale;
    bool visible;
} CityStrip;

static struct {
    int32_t boxingRoom, intro, transition, square, background;
    int32_t flag, bg_speed, mysurface, rectsiner, slow_down, siner, f, i;
    BuiltinFunc surfaceExists, surfaceCreate, surfaceTarget, surfaceReset, drawSurface;
    CityStrip strips[160];
    int32_t stripCount;
} cache;

#define BG_GET(inst, name) Instance_getSelfVar((inst), cache.name)
#define BG_REAL(inst, name) RValue_toReal(BG_GET((inst), name))
#define BG_SET(inst, name, value) Instance_setSelfVar((inst), cache.name, RValue_makeReal(value))

static void updateSquares(VMContext* ctx, bool slowing) {
    Runner* runner = ctx->runner;
    GMLReal epsilon = runner->mathEpsilon;
    int32_t base = Runner_pushInstancesForTarget(runner, cache.square);
    int32_t end = (int32_t)arrlen(runner->instanceSnapshots);
    for (int32_t i = base; i < end; ++i) {
        Instance* square = runner->instanceSnapshots[i];
        if (!square->active) continue;
        BG_SET(square, slow_down, slowing ? 1 : 0);
        if (slowing) {
            GMLReal siner = BG_REAL(square, siner);
            if (NativeScript_compareReals(siner, 0, epsilon) < 0) {
                siner -= (GMLReal)0.03;
                BG_SET(square, siner, siner);
            }
            if (NativeScript_compareReals(siner, 0, epsilon) < 0)
                BG_SET(square, siner, 0);
        }
    }
    Runner_popInstanceSnapshot(runner, base);
}

static bool backgroundEffectDraw(VMContext* ctx, RValue* outResult) {
    Runner* runner = ctx->runner;
    if (runner->currentRoomIndex == cache.boxingRoom) {
        *outResult = RValue_makeUndefined();
        return true;
    }
    Renderer* renderer = runner->renderer;
    if (renderer == nullptr) return false;
    Instance* self = ctx->currentCallFrame->self;
    GMLReal epsilon = runner->mathEpsilon;
    RValue flags = Instance_getSelfVar(ctx->globalScopeInstance, cache.flag);
    bool stopped = NativeScript_compareReals(
        RValue_toReal(GMLArray_getOnArrayRef(&flags, 8)), 1, epsilon) == 0;
    if (stopped) BG_SET(self, bg_speed, 0);
    if (NativeScript_compareReals(self->depth, 1000, epsilon) == 0) {
        BG_SET(self, mysurface, -999);
        VMBuiltins_setVariable(ctx, self, BUILTIN_VAR_DEPTH, nullptr, RValue_makeReal(998), -1);
    }
    bool animate = VM_findInstanceByTarget(ctx, cache.intro) == nullptr &&
        VM_findInstanceByTarget(ctx, cache.transition) == nullptr;
    if (animate)
        BG_SET(self, rectsiner, BG_REAL(self, rectsiner) + BG_REAL(self, bg_speed) * BG_REAL(self, f));
    if (stopped) BG_SET(self, slow_down, 1);
    GMLReal slow = BG_REAL(self, slow_down);
    if (NativeScript_compareReals(slow, 1, epsilon) == 0) {
        GMLReal speed = BG_REAL(self, bg_speed);
        if (NativeScript_compareReals(speed, 0, epsilon) > 0) {
            speed -= (GMLReal)0.03;
            BG_SET(self, bg_speed, speed);
        }
        if (NativeScript_compareReals(speed, 0, epsilon) < 0)
            BG_SET(self, bg_speed, 0);
        updateSquares(ctx, true);
    }
    if (NativeScript_compareReals(slow, 0, epsilon) == 0) {
        updateSquares(ctx, false);
        GMLReal speed = BG_REAL(self, bg_speed);
        if (NativeScript_compareReals(speed, (GMLReal)0.8, epsilon) < 0)
            BG_SET(self, bg_speed, speed + (GMLReal)0.03);
    }
    if (NativeScript_compareReals(BG_REAL(self, rectsiner), 20, epsilon) >= 0) {
        Instance* square = Runner_createInstance(runner, 0, 115, cache.square);
        if (square != nullptr) {
            if (ctx->creatorVarID >= 0)
                Instance_setSelfVar(square, ctx->creatorVarID, RValue_makeReal(self->instanceId));
            VMBuiltins_setVariable(ctx, square, BUILTIN_VAR_DEPTH, nullptr, RValue_makeReal(self->depth + 1), -1);
        }
        BG_SET(self, rectsiner, 0);
    }
    if (stopped) BG_SET(self, bg_speed, 0);
    BG_SET(self, bg_speed, (GMLReal)0.7);
    GMLReal siner = BG_REAL(self, siner);
    animate = VM_findInstanceByTarget(ctx, cache.intro) == nullptr &&
        VM_findInstanceByTarget(ctx, cache.transition) == nullptr;
    if (animate) {
        siner += (GMLReal)0.7 * BG_REAL(self, f);
        BG_SET(self, siner, siner);
    }
    if (NativeScript_compareReals(siner, 1000, epsilon) >= 0) {
        siner -= 500;
        BG_SET(self, siner, siner);
    }
    RValue surface = BG_GET(self, mysurface);
    RValue result = cache.surfaceExists(ctx, &surface, 1);
    bool exists = RValue_toBool(result);
    RValue_free(&result);
    if (!exists) {
        RValue args[] = { RValue_makeReal(320), RValue_makeReal(480) };
        result = cache.surfaceCreate(ctx, args, 2);
        Instance_setSelfVar(self, cache.mysurface, result);
        RValue_free(&result);
        surface = BG_GET(self, mysurface);
    }
    result = cache.surfaceTarget(ctx, &surface, 1);
    RValue_free(&result);
    GMLReal remleft = siner;
    for (int32_t n = 0; n < cache.stripCount; ++n) {
        const CityStrip* strip = &cache.strips[n];
        remleft -= strip->width;
        if (!strip->visible) continue;
        Renderer_drawSpritePartExt(renderer, cache.background, 0, (float)remleft, 0,
            (float)strip->width, 142, (float)strip->x, (float)strip->y, 2,
            (float)strip->yscale, 0, 0, 0, 0xFFFFFF, 0.8f);
    }
    BG_SET(self, i, 144);
    result = cache.surfaceReset(ctx, nullptr, 0);
    RValue_free(&result);
    RValue drawArgs[] = { surface, RValue_makeReal(0), RValue_makeReal(0), RValue_makeReal(1),
        RValue_makeReal(1), RValue_makeReal(0), RValue_makeReal(0xFFFFFF), RValue_makeReal(1) };
    result = cache.drawSurface(ctx, drawArgs, 8);
    RValue_free(&result);
    drawArgs[1] = RValue_makeReal(640);
    drawArgs[3] = RValue_makeReal(-1);
    result = cache.drawSurface(ctx, drawArgs, 8);
    RValue_free(&result);
    Renderer_drawSpritePartExt(renderer, cache.background, 0, (float)siner, 0, 20, 142,
        (float)(100 - siner), (float)(50 + siner), 2, 2, 0, 0, 0, 0xFFFFFF, 1);
    *outResult = RValue_makeUndefined();
    return true;
}

void NativeChapter2BackgroundEffectDraw_register(VMContext* ctx) {
    cache.boxingRoom = cache.intro = cache.transition = cache.square = cache.background = -1;
    for (uint32_t i = 0; i < ctx->dataWin->room.count; ++i) {
        if (strcmp(ctx->dataWin->room.rooms[i].name, "room_dw_cyber_queen_boxing") == 0) {
            cache.boxingRoom = (int32_t)i;
            break;
        }
    }
    for (uint32_t i = 0; i < ctx->dataWin->objt.count; ++i) {
        const GameObject* object = &ctx->dataWin->objt.objects[i];
        if (!object->present) continue;
        if (strcmp(object->name, "obj_thrash_intro") == 0) cache.intro = (int32_t)i;
        else if (strcmp(object->name, "obj_thrash_transformation_transition") == 0) cache.transition = (int32_t)i;
        else if (strcmp(object->name, "obj_bg_square") == 0) cache.square = (int32_t)i;
    }
    for (uint32_t i = 0; i < ctx->dataWin->sprt.count; ++i) {
        const Sprite* background = &ctx->dataWin->sprt.sprites[i];
        if (background->present && strcmp(background->name, "bg_cityscape") == 0) {
            cache.background = (int32_t)i;
            break;
        }
    }
    cache.surfaceExists = VM_findBuiltin(ctx, "surface_exists");
    cache.surfaceCreate = VM_findBuiltin(ctx, "surface_create");
    cache.surfaceTarget = VM_findBuiltin(ctx, "surface_set_target");
    cache.surfaceReset = VM_findBuiltin(ctx, "surface_reset_target");
    cache.drawSurface = VM_findBuiltin(ctx, "draw_surface_ext");
    if (cache.boxingRoom < 0 || cache.intro < 0 || cache.transition < 0 ||
        cache.square < 0 || cache.background < 0 || cache.surfaceExists == nullptr ||
        cache.surfaceCreate == nullptr || cache.surfaceTarget == nullptr ||
        cache.surfaceReset == nullptr || cache.drawSurface == nullptr) return;
    cache.stripCount = 0;
    GMLReal oldlen = 0;
    for (GMLReal i = 45; i < 144; i += i > 90 ? (GMLReal)0.5 : 1) {
        GMLReal len = i - ((i * i) / 48);
        GMLReal width = GMLReal_fabs(oldlen - len) / 2;
        GMLReal x = 275 + len;
        GMLReal y = (i / 16) - ((i * i) / 100) + 120;
        GMLReal yscale = ((GMLReal)0.9 * (i * i * i)) / 819200;
        CityStrip* strip = &cache.strips[cache.stripCount++];
        *strip = (CityStrip){ width, x, y, yscale,
            x < 320 && x + width * 2 > 0 && y < 480 && y + 142 * yscale > 0 };
        oldlen = len;
    }
    cache.flag = NativeScript_getGlobalVarID(ctx, "flag");
#define BG_ID(name) cache.name = NativeScript_getSelfVarID(ctx, #name)
    BG_ID(bg_speed);
    BG_ID(mysurface);
    BG_ID(rectsiner);
    BG_ID(slow_down);
    BG_ID(siner);
    BG_ID(f);
    BG_ID(i);
#undef BG_ID
    VM_registerNativeScript(ctx, "gml_Object_obj_3d_bg_effect_Draw_0", backgroundEffectDraw);
}
