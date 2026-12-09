#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

#include "chapter5_native_common.h"

#include "renderer.h"

static struct {
    int32_t cliffs, simpleCliffs, platswap, baseSprite, rimSprite;
    int32_t surf, index, daddy, simple, sunColors1, sunColors2;
    int32_t sunVisible, horizonOffsetDefault, sunColour, sunx, suny, extraYOffset, horizonOffsetPlatswap;
    int32_t sunGlowMarkers, sunGlowMarkersArraysize, transitionYscale;
    Chapter3Builtin surfaceCreate, surfaceExists, surfaceFree, surfaceSetTarget, surfaceResetTarget;
    Chapter3Builtin drawClearAlpha, drawSurfaceExt;
} cache;

static const int32_t sunColors1[] = { 6815743, 6815743, 7992660, 16737369, 2187263, 16776983, 2220543, 11359231 };
static const int32_t sunColors2[] = { 5888767, 5888767, 6881068, 16732484, 4026623, 16767516, 3005695, 12349695 };

#ifdef PLATFORM_3DS
#define SUN_MAX_DEFERRED 16

typedef struct {
    int32_t sprite, subimg;
    GMLReal x, y;
    float xscale, yscale, angle, alpha;
    uint32_t color;
} SunDraw;

static SunDraw sunDraws[SUN_MAX_DEFERRED];
static int32_t sunDrawCount;

static uint32_t sunDarken(uint32_t color, float alpha) {
    if (alpha >= 1.0f) return color;
    if (alpha <= 0.0f) return 0;
    uint32_t r = (uint32_t)((float)(color & 0xFF) * alpha + 0.5f);
    uint32_t g = (uint32_t)((float)((color >> 8) & 0xFF) * alpha + 0.5f);
    uint32_t b = (uint32_t)((float)((color >> 16) & 0xFF) * alpha + 0.5f);
    return r | (g << 8) | (b << 16);
}
#endif

static RValue makeColorArray(VMContext* ctx, const int32_t* colors, int32_t count) {
    RValue array = RValue_makeArray(GMLArray_create(ctx->dataWin, count));
    for (int32_t i = 0; i < count; i++) GMLArray_set(array.array, i, RValue_makeInt32(colors[i]));
    return array;
}

static bool sunlayerCreate(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    if (self == nullptr) return false;
#ifdef PLATFORM_3DS
    Instance_setSelfVar(self, cache.surf, RValue_makeReal(-1));
#else
    RValue surfaceArgs[] = { RValue_makeReal(400), RValue_makeReal(300) };
    RValue surf = Chapter3_call(ctx, &cache.surfaceCreate, surfaceArgs, 2);
    Instance_setSelfVar(self, cache.surf, surf);
    RValue_free(&surf);
#endif
    Instance_setSelfVar(self, cache.index, RValue_makeReal(0));
    Instance_setSelfVar(self, cache.daddy, RValue_makeReal(-4));
    Instance_setSelfVar(self, cache.simple, RValue_makeInt32(0));
    if (Chapter3_instanceExists(ctx, RValue_makeReal(cache.cliffs))) {
        Instance_setSelfVar(self, cache.daddy, RValue_makeReal(cache.cliffs));
    } else if (Chapter3_instanceExists(ctx, RValue_makeReal(cache.simpleCliffs))) {
        Instance_setSelfVar(self, cache.daddy, RValue_makeReal(cache.simpleCliffs));
        Instance_setSelfVar(self, cache.simple, RValue_makeInt32(1));
    }
    RValue colors1 = makeColorArray(ctx, sunColors1, 8);
    Instance_setSelfVar(self, cache.sunColors1, colors1);
    RValue_free(&colors1);
    RValue colors2 = makeColorArray(ctx, sunColors2, 8);
    Instance_setSelfVar(self, cache.sunColors2, colors2);
    RValue_free(&colors2);
    *outResult = RValue_makeUndefined();
    return true;
}

static bool sunlayerCleanUp(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    if (self == nullptr) return false;
    RValue args[] = { Instance_getSelfVar(self, cache.surf) };
    if (RValue_toBool(Chapter3_call(ctx, &cache.surfaceExists, args, 1))) Chapter3_callVoid(ctx, &cache.surfaceFree, args, 1);
    *outResult = RValue_makeUndefined();
    return true;
}

static bool sunlayerDraw(VMContext* ctx, RValue* outResult) {
    (void)ctx;
    *outResult = RValue_makeUndefined();
    return true;
}

static int32_t colorIndex(RValue value, int32_t limit) {
    if (value.type != RVALUE_REAL && value.type != RVALUE_INT32 && value.type != RVALUE_BOOL) return -1;
    int32_t index = RValue_toInt32(value);
    return index >= 0 && limit > index ? index : -1;
}

static bool markersValid(Instance* inst) {
    RValue markers = Instance_getSelfVar(inst, cache.sunGlowMarkers);
    GMLReal size = RValue_toReal(Instance_getSelfVar(inst, cache.sunGlowMarkersArraysize));
    if (size <= 0) return true;
    return markers.type == RVALUE_ARRAY && GMLArray_length1D(markers.array) >= (int32_t)GMLReal_ceil(size);
}

static void drawMarkers(VMContext* ctx, Instance* owner, RValue blend) {
    Runner* runner = ctx->runner;
    RValue markers = Instance_getSelfVar(owner, cache.sunGlowMarkers);
    GMLReal size = RValue_toReal(Instance_getSelfVar(owner, cache.sunGlowMarkersArraysize));
    for (int32_t i = 0; Chapter3_compare(ctx, i, size) < 0; i++) {
        Instance* marker = Chapter3_resolveInstance(runner, GMLArray_get(markers.array, i));
        if (marker == nullptr) continue;
        VMBuiltins_setVariable(ctx, marker, BUILTIN_VAR_IMAGE_BLEND, "image_blend", blend, -1);
        Chapter3_setBuiltin(ctx, marker, BUILTIN_VAR_X, "x", 200);
        Chapter3_setBuiltin(ctx, marker, BUILTIN_VAR_Y, "y", 150);
        if (runner->renderer == nullptr || 0 > marker->spriteIndex) continue;
#ifdef PLATFORM_3DS
        if (sunDrawCount >= SUN_MAX_DEFERRED) continue;
        SunDraw* draw = &sunDraws[sunDrawCount++];
        draw->sprite = marker->spriteIndex;
        draw->subimg = (int32_t)marker->imageIndex;
        draw->x = marker->x;
        draw->y = marker->y;
        draw->xscale = (float)marker->imageXscale;
        draw->yscale = (float)marker->imageYscale;
        draw->angle = (float)marker->imageAngle;
        draw->alpha = (float)marker->imageAlpha;
        draw->color = marker->imageBlend;
#else
        Renderer_drawSelf(runner->renderer, marker);
#endif
    }
}

static bool sunlayerUser0(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    Runner* runner = ctx->runner;
    if (self == nullptr) return false;

    bool simple = RValue_toBool(Instance_getSelfVar(self, cache.simple));
    Instance* daddy = nullptr;
    if (!simple) {
        daddy = Chapter3_resolveInstance(runner, Instance_getSelfVar(self, cache.daddy));
        if (daddy == nullptr) return false;
        if (!RValue_toBool(Instance_getSelfVar(daddy, cache.sunVisible))) {
            *outResult = RValue_makeUndefined();
            return true;
        }
    }

    RValue colors1 = Instance_getSelfVar(self, cache.sunColors1);
    RValue colors2 = Instance_getSelfVar(self, cache.sunColors2);
    if (colors1.type != RVALUE_ARRAY || colors2.type != RVALUE_ARRAY) return false;
    int32_t colors1Length = GMLArray_length1D(colors1.array);
    int32_t colorLimit = colors1Length < GMLArray_length1D(colors2.array) ? colors1Length : GMLArray_length1D(colors2.array);
    if (colorLimit <= 0) return false;

    Instance** cliffsList = Chapter5_withList(ctx, cache.cliffs);
    Instance** simpleList = Chapter5_withList(ctx, cache.simpleCliffs);
    int32_t cliffsCount = (int32_t)arrlen(cliffsList);
    int32_t simpleCount = (int32_t)arrlen(simpleList);
    bool valid = true;
    for (int32_t i = 0; valid && cliffsCount > i; i++) {
        valid = colorIndex(Instance_getSelfVar(cliffsList[i], cache.sunColour), colorLimit) >= 0 && markersValid(cliffsList[i]);
    }
    for (int32_t i = 0; valid && simpleCount > i; i++) valid = markersValid(simpleList[i]);
    if (!valid) {
        arrfree(cliffsList);
        arrfree(simpleList);
        return false;
    }

    *outResult = RValue_makeUndefined();
    Instance_setSelfVar(self, cache.index, Chapter3_increment(Instance_getSelfVar(self, cache.index)));
    int32_t sunIdx = 0;

#ifndef PLATFORM_3DS
    RValue surfArgs[] = { Instance_getSelfVar(self, cache.surf) };
    if (!RValue_toBool(Chapter3_call(ctx, &cache.surfaceExists, surfArgs, 1))) {
        RValue createArgs[] = { RValue_makeReal(400), RValue_makeReal(300) };
        RValue surf = Chapter3_call(ctx, &cache.surfaceCreate, createArgs, 2);
        Instance_setSelfVar(self, cache.surf, surf);
        RValue_free(&surf);
    }
#endif

    if (!simple) {
        GMLReal horizonOffset = Chapter3_getReal(daddy, cache.horizonOffsetDefault);
        Chapter3_setBuiltin(ctx, self, BUILTIN_VAR_X, "x", Chapter3_cameraX(runner) + 320);
        Chapter3_setBuiltin(ctx, self, BUILTIN_VAR_Y, "y", Chapter3_cameraY(runner) + horizonOffset + 45);
    }

#ifdef PLATFORM_3DS
    sunDrawCount = 0;
#else
    RValue targetArgs[] = { Instance_getSelfVar(self, cache.surf) };
    Chapter3_callVoid(ctx, &cache.surfaceSetTarget, targetArgs, 1);
    RValue clearArgs[] = { RValue_makeReal(16777215), RValue_makeReal(0) };
    Chapter3_callVoid(ctx, &cache.drawClearAlpha, clearArgs, 2);
#endif

    for (int32_t i = 0; cliffsCount > i; i++) {
        Instance* cliffs = cliffsList[i];
        if (i > 0 && !cliffs->active) continue;
        sunIdx = colorIndex(Instance_getSelfVar(cliffs, cache.sunColour), colorLimit);
        Chapter3_setBuiltin(ctx, self, BUILTIN_VAR_X, "x",
            Chapter3_getBuiltin(ctx, self, BUILTIN_VAR_X, "x") + (Chapter3_getReal(cliffs, cache.sunx) * 200));
        GMLReal scale = Chapter5_platswapScale(ctx, cache.platswap, cache.transitionYscale);
        Chapter3_setBuiltin(ctx, self, BUILTIN_VAR_Y, "y", Chapter3_getBuiltin(ctx, self, BUILTIN_VAR_Y, "y") +
            (((-40 + Chapter3_getReal(cliffs, cache.extraYOffset)) - (Chapter3_getReal(cliffs, cache.suny) * 80)) +
            (scale * Chapter3_getReal(cliffs, cache.horizonOffsetPlatswap))));
        drawMarkers(ctx, cliffs, GMLArray_get(colors1.array, sunIdx));
    }

    for (int32_t i = 0; simpleCount > i; i++) {
        Instance* simpleCliffs = simpleList[i];
        if (i > 0 && !simpleCliffs->active) continue;
        Chapter3_setBuiltin(ctx, self, BUILTIN_VAR_X, "x", Chapter3_getBuiltin(ctx, self, BUILTIN_VAR_X, "x") + 120);
        Chapter3_setBuiltin(ctx, self, BUILTIN_VAR_Y, "y", Chapter3_getBuiltin(ctx, self, BUILTIN_VAR_Y, "y") - 24);
        drawMarkers(ctx, simpleCliffs, GMLArray_get(colors1.array, sunIdx));
    }
    arrfree(cliffsList);
    arrfree(simpleList);

    Renderer* renderer = runner->renderer;
    int32_t index = RValue_toInt32(Instance_getSelfVar(self, cache.index));
    uint32_t baseColor = RValue_toColour(GMLArray_get(colors1.array, sunIdx));
    uint32_t rimColor = RValue_toColour(GMLArray_get(colors2.array, sunIdx));
#ifdef PLATFORM_3DS
    if (renderer != nullptr) {
        GMLReal left = Chapter3_getBuiltin(ctx, self, BUILTIN_VAR_X, "x") - 400;
        GMLReal top = Chapter3_getBuiltin(ctx, self, BUILTIN_VAR_Y, "y") - 300;
        for (int32_t i = 0; sunDrawCount > i; i++) {
            SunDraw* draw = &sunDraws[i];
            Renderer_drawSpriteExt(renderer, draw->sprite, draw->subimg, (float)(left + (draw->x * 2)),
                (float)(top + (draw->y * 2)), draw->xscale * 2, draw->yscale * 2, draw->angle,
                sunDarken(draw->color, draw->alpha), draw->alpha * draw->alpha);
        }
        Renderer_drawSpriteExt(renderer, cache.baseSprite, index, (float)(left + 400), (float)(top + 300), 2, 2, 0, baseColor, 1);
        Renderer_drawSpriteExt(renderer, cache.rimSprite, index, (float)(left + 400), (float)(top + 286), 2, 2, 0, rimColor, 1);
    }
#else
    if (renderer != nullptr) {
        Renderer_drawSpriteExt(renderer, cache.baseSprite, index, 200, 150, 1, 1, 0, baseColor, 1);
        Renderer_drawSpriteExt(renderer, cache.rimSprite, index, 200, 143, 1, 1, 0, rimColor, 1);
    }
    Chapter3_callVoid(ctx, &cache.surfaceResetTarget, nullptr, 0);
    RValue drawArgs[] = {
        Instance_getSelfVar(self, cache.surf),
        RValue_makeReal(Chapter3_getBuiltin(ctx, self, BUILTIN_VAR_X, "x") - 400),
        RValue_makeReal(Chapter3_getBuiltin(ctx, self, BUILTIN_VAR_Y, "y") - 300),
        RValue_makeReal(2), RValue_makeReal(2), RValue_makeReal(0), RValue_makeReal(16777215), RValue_makeReal(1),
    };
    Chapter3_callVoid(ctx, &cache.drawSurfaceExt, drawArgs, 8);
#endif
    return true;
}

void NativeChapter5ParallaxCliffsSunlayer_register(VMContext* ctx) {
    if (!Chapter5_isGame(ctx)) return;
    cache.cliffs = Chapter3_findObject(ctx, "obj_parallax_cliffs");
    cache.simpleCliffs = Chapter3_findObject(ctx, "obj_parallax_cliffs_simple");
    cache.platswap = Chapter3_findObject(ctx, "obj_platswap");
    cache.baseSprite = Chapter3_findSprite(ctx, "spr_parallax_cliffs_sunlayer_base");
    cache.rimSprite = Chapter3_findSprite(ctx, "spr_parallax_cliffs_sunlayer_rim");
    if (cache.cliffs < 0 || cache.simpleCliffs < 0 || cache.platswap < 0 || cache.baseSprite < 0 || cache.rimSprite < 0) return;
    if (!Chapter3_bindBuiltin(ctx, &cache.surfaceCreate, "surface_create") ||
        !Chapter3_bindBuiltin(ctx, &cache.surfaceExists, "surface_exists") ||
        !Chapter3_bindBuiltin(ctx, &cache.surfaceFree, "surface_free") ||
        !Chapter3_bindBuiltin(ctx, &cache.surfaceSetTarget, "surface_set_target") ||
        !Chapter3_bindBuiltin(ctx, &cache.surfaceResetTarget, "surface_reset_target") ||
        !Chapter3_bindBuiltin(ctx, &cache.drawClearAlpha, "draw_clear_alpha") ||
        !Chapter3_bindBuiltin(ctx, &cache.drawSurfaceExt, "draw_surface_ext")) return;

#define SELF_VAR(field, name) cache.field = NativeScript_getSelfVarID(ctx, name);
    SELF_VAR(surf, "surf") SELF_VAR(index, "index") SELF_VAR(daddy, "daddy") SELF_VAR(simple, "simple")
    SELF_VAR(sunColors1, "sun_colors_1") SELF_VAR(sunColors2, "sun_colors_2") SELF_VAR(sunVisible, "sun_visible")
    SELF_VAR(horizonOffsetDefault, "horizon_offset_default") SELF_VAR(sunColour, "sun_colour") SELF_VAR(sunx, "sunx")
    SELF_VAR(suny, "suny") SELF_VAR(extraYOffset, "extra_y_offset") SELF_VAR(horizonOffsetPlatswap, "horizon_offset_platswap")
    SELF_VAR(sunGlowMarkers, "sun_glow_markers") SELF_VAR(sunGlowMarkersArraysize, "sun_glow_markers_arraysize")
    SELF_VAR(transitionYscale, "__transition_yscale")
#undef SELF_VAR

    VM_registerNativeScript(ctx, "gml_Object_obj_parallax_cliffs_sunlayer_Create_0", sunlayerCreate);
    VM_registerNativeScript(ctx, "gml_Object_obj_parallax_cliffs_sunlayer_CleanUp_0", sunlayerCleanUp);
    VM_registerNativeScript(ctx, "gml_Object_obj_parallax_cliffs_sunlayer_Draw_0", sunlayerDraw);
    VM_registerNativeScript(ctx, "gml_Object_obj_parallax_cliffs_sunlayer_Other_10", sunlayerUser0);
}
