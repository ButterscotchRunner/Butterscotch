#include "nativeScripts/native_runtime.h"
#include "nativeScripts/native_scripts.h"

#include "gml_array.h"
#include "instance.h"
#include "renderer.h"
#include "runner.h"
#include "vm_builtins.h"
#include "sprite_culling.h"

#include <string.h>

#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

static struct {
    int32_t autoScroll, ss, drawx, dark, animsiner, maxCars, positions, timers, noCars;
    int32_t carSprite, trafficRoom, bigRoom;
} cache;

static RValue* streetCarRow(VMContext* ctx, Instance* self, int32_t var, int32_t index) {
    RValue* outer = IntRValueHashMap_getOrInsertUndefined(&self->selfVars, var);
    RValue row = GMLArray_getOnArrayRef(outer, index);
    VM_setArrayElement(ctx, outer, index, row);
    return GMLArray_slot(outer->array, index);
}

static bool cityParallaxStreetDraw(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    Runner* runner = ctx->runner;
    Renderer* renderer = runner->renderer;
    if (renderer == nullptr) return false;
    GMLReal epsilon = runner->mathEpsilon;
    GMLCamera* camera = Runner_getCameraForView(runner, 0);
    GMLReal cameraX = camera != nullptr ? (GMLReal)camera->viewX : -1;
    GMLReal cameraY = camera != nullptr ? (GMLReal)camera->viewY : -1;
    GMLReal autoScroll = RValue_toReal(Instance_getSelfVar(self, cache.autoScroll));
    GMLReal ss = RValue_toReal(Instance_getSelfVar(self, cache.ss));
    GMLReal drawx = (cameraX + autoScroll) * ss + (GMLReal)self->xstart;
    Instance_setSelfVar(self, cache.drawx, RValue_makeReal(drawx));
    uint32_t color = RValue_toColour(Instance_getSelfVar(self, cache.dark));
    GMLReal portHeight = RValue_toReal(VMBuiltins_getVariable(ctx, self,
        BUILTIN_VAR_VIEW_HPORT, "view_hport", 0));
    GMLReal width = runner->currentRoom->width;
    NativeChapter2_drawSpriteTiledArea(ctx, self->spriteIndex, 0, drawx, 0,
        0, self->y, width, cameraY + portHeight, 1, 1, color, 1);
    GMLReal phase = RValue_toReal(Instance_getSelfVar(self, cache.animsiner)) + 1;
    Instance_setSelfVar(self, cache.animsiner, RValue_makeReal(phase));
    GMLReal maxCars = RValue_toReal(Instance_getSelfVar(self, cache.maxCars));
    bool drawCars = NativeScript_compareReals(
        RValue_toReal(Instance_getSelfVar(self, cache.noCars)), 0, epsilon) == 0;
    GMLReal offset = runner->currentRoomIndex == cache.trafficRoom ||
        runner->currentRoomIndex == cache.bigRoom ? -20 : 0;
#ifdef PLATFORM_3DS
    float view[4];
    bool cull = drawCars && chapter2GetSpriteCullRect(runner, renderer, view);
#endif
    for (int32_t i = 0; NativeScript_compareReals(i, maxCars, epsilon) < 0; ++i) {
        RValue* timers = streetCarRow(ctx, self, cache.timers, i);
        RValue* positions = streetCarRow(ctx, self, cache.positions, i);
        for (int32_t j = 0; j < 2; ++j) {
            GMLReal timer = RValue_toReal(GMLArray_getOnArrayRef(timers, j)) + 5;
            GMLReal position = RValue_toReal(GMLArray_getOnArrayRef(positions, j));
            VM_setArrayElement(ctx, timers, j, RValue_makeReal(timer));
            if (NativeScript_compareReals(position + timer, width * 2 + 50, epsilon) > 0) {
                position = -50;
                timer = 0;
                VM_setArrayElement(ctx, positions, j, RValue_makeReal(position));
                VM_setArrayElement(ctx, timers, j, RValue_makeReal(timer));
            }
            if (drawCars) {
                float x = (float)(position + drawx + timer);
                float y = (float)(j == 1 ? 404 + offset : 444);
#ifdef PLATFORM_3DS
                if (cull && !chapter2SpriteVisible(ctx->dataWin, view, cache.carSprite, x, y, 2, 2))
                    continue;
#endif
                Renderer_drawSpriteExt(renderer, cache.carSprite, (int32_t)(phase / 6),
                    x, y, 2, 2, 0, color, 1);
            }
        }
    }
    *outResult = RValue_makeUndefined();
    return true;
}

void NativeChapter2CityParallaxStreetDraw_register(VMContext* ctx) {
    cache.carSprite = -1;
    cache.trafficRoom = -1;
    cache.bigRoom = -1;
    for (uint32_t i = 0; i < ctx->dataWin->sprt.count; ++i) {
        const Sprite* sprite = &ctx->dataWin->sprt.sprites[i];
        if (sprite->present && strcmp(sprite->name, "spr_traffic_car_side_wheels_small") == 0)
            cache.carSprite = (int32_t)i;
    }
    for (uint32_t i = 0; i < ctx->dataWin->room.count; ++i) {
        const char* name = ctx->dataWin->room.rooms[i].name;
        if (name == nullptr) continue;
        if (strcmp(name, "room_dw_city_traffic_2") == 0) cache.trafficRoom = (int32_t)i;
        if (strcmp(name, "room_dw_city_big_2") == 0) cache.bigRoom = (int32_t)i;
    }
    if (cache.carSprite < 0 || cache.trafficRoom < 0 || cache.bigRoom < 0) return;
    cache.autoScroll = NativeScript_getSelfVarID(ctx, "auto");
    cache.ss = NativeScript_getSelfVarID(ctx, "ss");
    cache.drawx = NativeScript_getSelfVarID(ctx, "drawx");
    cache.dark = NativeScript_getSelfVarID(ctx, "c_dark");
    cache.animsiner = NativeScript_getSelfVarID(ctx, "animsiner");
    cache.maxCars = NativeScript_getSelfVarID(ctx, "max_cars");
    cache.positions = NativeScript_getSelfVarID(ctx, "car_pos");
    cache.timers = NativeScript_getSelfVarID(ctx, "car_timer");
    cache.noCars = NativeScript_getSelfVarID(ctx, "nocars");
    VM_registerNativeScript(ctx, "gml_Object_obj_city_parallaxStreet_Draw_0", cityParallaxStreetDraw);
}
