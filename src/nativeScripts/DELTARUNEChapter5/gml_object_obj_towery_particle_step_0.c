#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

#include "chapter5_native_common.h"

#include "renderer.h"

static struct {
    int32_t towerObject;
    int32_t vector3Code;
    int32_t climbRoom;
    int32_t heightSpeed, rotation, radius, climb, simple, height, riser, secondaryColor, baseColor;
    int32_t init, spin, velocity, scale, lifetime;
    int32_t towerRotato, towerHeightmaxxing, towerCol, brightness, camy, camylast;
    Chapter3Builtin randoo, instanceDestroy;
    int32_t orbiterObject, overlayShader;
    int32_t overlay, count, sprite, ioff, subx, suby, flip, debugView;
    NativeCallBinding setHook, resetHook;
} cache;

#define SELF(name) Chapter3_getReal(self, cache.name)
#define GET(name) Chapter3_getBuiltin(ctx, self, BUILTIN_VAR_##name, #name)
#define SET(name, value) Chapter3_setBuiltin(ctx, self, BUILTIN_VAR_##name, #name, (value))

static bool towerParticleStep(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    Runner* runner = ctx->runner;
    Instance* tower = Chapter5_firstInstance(ctx, cache.towerObject);
    if (self == nullptr || tower == nullptr) return false;

    GMLReal towerLoop = GMLReal_fabs(SELF(heightSpeed)) * 72;
    GMLReal f_rotation = SELF(rotation) + Chapter3_getReal(tower, cache.towerRotato);
    GMLReal towerX = (GMLReal)tower->x;
    GMLReal xx = (GMLReal_sin(Chapter5_degtorad(f_rotation)) * SELF(radius)) + towerX;
    GMLReal yy = 0;

    if (!RValue_toBool(Instance_getSelfVar(self, cache.climb)) && runner->currentRoomIndex == cache.climbRoom) {
        SET(YSTART, Chapter3_cameraY(runner) - 20);
        Instance_setSelfVar(self, cache.climb, RValue_makeInt32(1));
    }

    if (RValue_toBool(Instance_getSelfVar(self, cache.climb))) {
        yy = (GMLReal)self->ystart + SELF(height);
    } else if (RValue_toBool(Instance_getSelfVar(self, cache.simple))) {
        yy = SELF(height) + Chapter3_getReal(tower, cache.towerHeightmaxxing);
    } else {
        yy = Chapter5_loopExt(ctx, SELF(height) + Chapter3_getReal(tower, cache.towerHeightmaxxing), -towerLoop, towerLoop) +
            (GMLReal_sin(SELF(riser) * R(0.1)) * 6) + Chapter3_cameraY(runner) + 240;
    }

    GMLReal zz = (GMLReal_cos(Chapter5_degtorad(f_rotation)) * 30) + 100;
    GMLReal secondary = Chapter5_mergeColor(SELF(secondaryColor), Chapter3_getReal(tower, cache.towerCol), R(0.75));
    GMLReal primary = Chapter5_mergeColor(SELF(baseColor), Chapter3_getReal(tower, cache.brightness), R(0.25));
    SET(IMAGE_BLEND, Chapter5_mergeColor(secondary, primary, (-GMLReal_cos(Chapter5_degtorad(f_rotation)) + 1) / 2));

    if (!RValue_toBool(Instance_getSelfVar(self, cache.init))) {
        SET(VISIBLE, 1);
        Chapter3_setReal(self, cache.spin, (SELF(velocity) * 360) / ((2 * R(3.14159265358979323846)) * SELF(radius)));
        Instance_setSelfVar(self, cache.init, RValue_makeInt32(1));
        RValue args[] = { RValue_makeReal(GET(IMAGE_NUMBER) - 1) };
        SET(IMAGE_INDEX, Chapter3_callReal(ctx, &cache.randoo, args, 1));
    }

    GMLReal towerDepth = (GMLReal)tower->depth;
    GMLReal spin = SELF(spin);
    Chapter5_setReal(self, cache.rotation, SELF(rotation) - spin);
    Chapter5_setReal(self, cache.height, SELF(height) + SELF(heightSpeed));
    if (!RValue_toBool(Instance_getSelfVar(self, cache.simple))) SET(IMAGE_SPEED, spin / 8);

    GMLReal centerY = Chapter3_getReal(tower, cache.camy) + 240;
    GMLReal focal = 100;
    GMLReal px = xx, py = yy, pz = 0;
    Chapter5_skipStruct(ctx, cache.vector3Code);
    if (Chapter3_compare(ctx, focal + zz, 0) == 0 || Chapter3_compare(ctx, focal, zz) == 0) {
        pz = Chapter3_compare(ctx, focal + zz, 0) == 0 ? 0 : focal / zz;
    } else {
        if (Chapter3_compare(ctx, zz, 0) == 0) zz = R(0.000001);
        px = ((xx - towerX) * (focal / zz)) + towerX;
        py = ((yy - centerY) * (focal / zz)) + centerY;
        pz = focal / zz;
    }

    GMLReal scale = Chapter5_roundToMultiple(ctx, pz * SELF(scale), R(0.05)) - R(0.5);
    SET(IMAGE_XSCALE, scale);
    SET(IMAGE_YSCALE, scale);
    SET(X, px);
    SET(Y, py);
    GMLReal depth = towerDepth + ((1 - pz) * 50);
    bool climb = RValue_toBool(Instance_getSelfVar(self, cache.climb));
    if (climb && Chapter3_compare(ctx, (GMLReal)RValue_toInt32(RValue_makeReal(depth)), towerDepth) < 0) depth = 30000 + ((1 - pz) * 100);
    SET(DEPTH, depth);

    Chapter5_setReal(self, cache.riser, SELF(riser) + 1);
    GMLReal lifetime = SELF(lifetime) - 1;
    Chapter5_setReal(self, cache.lifetime, lifetime);
    if (Chapter3_compare(ctx, lifetime, 0) <= 0) {
        SET(IMAGE_ALPHA, (GMLReal)self->imageAlpha - R(0.1));
        if (Chapter3_compare(ctx, (GMLReal)self->imageAlpha, 0) <= 0) Chapter3_callVoid(ctx, &cache.instanceDestroy, nullptr, 0);
    } else if (Chapter3_compare(ctx, (GMLReal)self->imageAlpha, 1) < 0) {
        SET(IMAGE_ALPHA, (GMLReal)self->imageAlpha + R(0.1));
    }

    if (climb && Chapter3_compare(ctx, (GMLReal)self->y, Chapter3_getReal(tower, cache.camylast) + 520) > 0) {
        Chapter3_callVoid(ctx, &cache.instanceDestroy, nullptr, 0);
    }

    *outResult = RValue_makeUndefined();
    return true;
}

static bool particleArrayValid(Instance* self, int32_t varID, int32_t length) {
    RValue value = Instance_getSelfVar(self, varID);
    return value.type == RVALUE_ARRAY && GMLArray_length1D(value.array) >= length;
}

static bool towerParticleDraw(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    if (self == nullptr) return false;
    Instance* orbiter = Chapter5_firstInstance(ctx, cache.orbiterObject);
    if (orbiter != nullptr && Chapter3_compare(ctx, Chapter3_getReal(orbiter, cache.debugView), 1) == 0) return false;
    GMLReal count = SELF(count);
    bool single = Chapter3_compare(ctx, count, 1) <= 0;
    int32_t length = single ? 0 : (int32_t)GMLReal_ceil(count);
    if (!single && (!particleArrayValid(self, cache.sprite, length) || !particleArrayValid(self, cache.ioff, length) ||
        !particleArrayValid(self, cache.subx, length) || !particleArrayValid(self, cache.suby, length) ||
        !particleArrayValid(self, cache.flip, length)))
        return false;
    *outResult = RValue_makeUndefined();

    bool overlay = RValue_toBool(Instance_getSelfVar(self, cache.overlay));
#ifndef PLATFORM_3DS
    if (overlay) {
        RValue args[] = { RValue_makeReal(cache.overlayShader) };
        RValue result = NativeScript_call(ctx, &cache.setHook, "gml_Script_shader_replace_simple_set_hook", args, 1);
        RValue_free(&result);
    }
#endif
    Renderer* renderer = ctx->runner->renderer;
    GMLReal x = (GMLReal)self->x;
    GMLReal y = (GMLReal)self->y;
    GMLReal imageIndex = (GMLReal)self->imageIndex;
    float xscale = self->imageXscale;
    float yscale = self->imageYscale;
    float angle = (float)self->imageAngle;
    uint32_t blend = self->imageBlend;
    float alpha = self->imageAlpha;
    if (renderer != nullptr) {
        if (single) {
            int32_t subimg = RValue_toInt32(RValue_makeReal(imageIndex));
            if (0 > subimg) subimg = (int32_t)self->imageIndex;
            Renderer_drawSpriteExt(renderer, self->spriteIndex, subimg, (float)x, (float)y, yscale, xscale, angle, blend, alpha);
        } else {
            GMLArray* sprites = Instance_getSelfVar(self, cache.sprite).array;
            GMLArray* ioff = Instance_getSelfVar(self, cache.ioff).array;
            GMLArray* subx = Instance_getSelfVar(self, cache.subx).array;
            GMLArray* suby = Instance_getSelfVar(self, cache.suby).array;
            GMLArray* flip = Instance_getSelfVar(self, cache.flip).array;
            for (int32_t i = 0; Chapter3_compare(ctx, i, count) < 0; i++) {
                int32_t subimg = RValue_toInt32(RValue_makeReal(imageIndex + RValue_toReal(GMLArray_get(ioff, i))));
                if (0 > subimg) subimg = (int32_t)self->imageIndex;
                Renderer_drawSpriteExt(renderer, RValue_toInt32(GMLArray_get(sprites, i)), subimg,
                    (float)(x + (RValue_toReal(GMLArray_get(subx, i)) * xscale)),
                    (float)(y + (RValue_toReal(GMLArray_get(suby, i)) * yscale)),
                    (float)(RValue_toReal(GMLArray_get(flip, i)) * xscale), yscale, angle, blend, alpha);
            }
        }
    }
#ifndef PLATFORM_3DS
    if (overlay) {
        RValue result = NativeScript_call(ctx, &cache.resetHook, "gml_Script_shader_replace_simple_reset_hook", nullptr, 0);
        RValue_free(&result);
    }
#else
    (void)overlay;
#endif
    return true;
}

void NativeChapter5ToweryParticle_register(VMContext* ctx) {
    if (!Chapter5_isGame(ctx)) return;
    cache.towerObject = Chapter3_findObject(ctx, "obj_flowery_towery");
    cache.climbRoom = -1;
    for (uint32_t i = 0; i < ctx->dataWin->room.count; i++) {
        const char* name = ctx->dataWin->room.rooms[i].name;
        if (name != nullptr && strcmp(name, "room_dw_fcastle_flowerclimb") == 0) cache.climbRoom = (int32_t)i;
    }
    cache.vector3Code = Chapter5_findCode(ctx, "gml_Script_Vector3");
    if (cache.towerObject < 0 || cache.climbRoom < 0) return;
    if (!Chapter3_bindBuiltin(ctx, &cache.randoo, "irandom") ||
        !Chapter3_bindBuiltin(ctx, &cache.instanceDestroy, "instance_destroy")) return;

    cache.heightSpeed = NativeScript_getSelfVarID(ctx, "height_speed");
    cache.rotation = NativeScript_getSelfVarID(ctx, "rotation");
    cache.radius = NativeScript_getSelfVarID(ctx, "radius");
    cache.climb = NativeScript_getSelfVarID(ctx, "climb");
    cache.simple = NativeScript_getSelfVarID(ctx, "simple");
    cache.height = NativeScript_getSelfVarID(ctx, "height");
    cache.riser = NativeScript_getSelfVarID(ctx, "riser");
    cache.secondaryColor = NativeScript_getSelfVarID(ctx, "secondary_color");
    cache.baseColor = NativeScript_getSelfVarID(ctx, "base_color");
    cache.init = NativeScript_getSelfVarID(ctx, "init");
    cache.spin = NativeScript_getSelfVarID(ctx, "spin");
    cache.velocity = NativeScript_getSelfVarID(ctx, "velocity");
    cache.scale = NativeScript_getSelfVarID(ctx, "scale");
    cache.lifetime = NativeScript_getSelfVarID(ctx, "lifetime");
    cache.towerRotato = cache.rotation;
    cache.towerHeightmaxxing = cache.height;
    cache.towerCol = NativeScript_getSelfVarID(ctx, "towerCol");
    cache.brightness = NativeScript_getSelfVarID(ctx, "brightness");
    cache.camy = NativeScript_getSelfVarID(ctx, "camy");
    cache.camylast = NativeScript_getSelfVarID(ctx, "camylast");
    VM_registerNativeScript(ctx, "gml_Object_obj_towery_particle_Step_0", towerParticleStep);

    cache.orbiterObject = Chapter3_findObject(ctx, "obj_towery_orbiter");
    cache.overlayShader = -1;
    for (uint32_t i = 0; i < ctx->dataWin->shdr.count; i++) {
        const char* name = ctx->dataWin->shdr.shaders[i].name;
        if (name != nullptr && strcmp(name, "shd_overlay_blend") == 0) cache.overlayShader = (int32_t)i;
    }
    if (cache.orbiterObject < 0 || cache.overlayShader < 0) return;
    cache.setHook = (NativeCallBinding)NATIVE_CALL_BINDING_INIT;
    cache.resetHook = (NativeCallBinding)NATIVE_CALL_BINDING_INIT;
    if (!NativeScript_canCall(ctx, &cache.setHook, "gml_Script_shader_replace_simple_set_hook") ||
        !NativeScript_canCall(ctx, &cache.resetHook, "gml_Script_shader_replace_simple_reset_hook")) return;
    cache.overlay = NativeScript_getSelfVarID(ctx, "overlay");
    cache.count = NativeScript_getSelfVarID(ctx, "count");
    cache.sprite = NativeScript_getSelfVarID(ctx, "sprite");
    cache.ioff = NativeScript_getSelfVarID(ctx, "ioff");
    cache.subx = NativeScript_getSelfVarID(ctx, "subx");
    cache.suby = NativeScript_getSelfVarID(ctx, "suby");
    cache.flip = NativeScript_getSelfVarID(ctx, "flip");
    cache.debugView = NativeScript_getSelfVarID(ctx, "debug_view");
    VM_registerNativeScript(ctx, "gml_Object_obj_towery_particle_Draw_0", towerParticleDraw);
}
