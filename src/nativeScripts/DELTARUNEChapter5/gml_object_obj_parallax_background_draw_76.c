#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

#include "chapter5_native_common.h"

enum { BACKGROUND_MAX_LAYERS = 64, BACKGROUND_YSCALE_OWNER = 106496000 };

static struct {
    int32_t platCamera, platswap, parallaxCliffs, parallaxPillars;
    int32_t cameraxOffset, cameraOffset, autoscrollAmt, autoscrollSpeed, layers, pausePlat, transitionYscale;
    int32_t horizonOffsetDefault, horizonOffsetPlatswap;
    int32_t layerid, bgid, xpara, ypara, xoffset, yoffset, yorig;
    Chapter3Builtin layerX, layerY, layerBackgroundBlend;
} cache;

static GMLReal backgroundMember(Instance* layer, int32_t varID) {
    return RValue_toReal(Instance_getSelfVar(layer, varID));
}

static bool backgroundDraw(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    if (self == nullptr) return false;
    if (!self->visible) {
        *outResult = RValue_makeUndefined();
        return true;
    }

    RValue layersValue = Instance_getSelfVar(self, cache.layers);
    if (layersValue.type != RVALUE_ARRAY || layersValue.array == nullptr) return false;
    GMLArray* layersArray = layersValue.array;
    int32_t layerCount = GMLArray_length1D(layersArray);
    if (layerCount > BACKGROUND_MAX_LAYERS) return false;
    Instance* layers[BACKGROUND_MAX_LAYERS];
    for (int32_t i = 0; i < layerCount; i++) {
        RValue layer = GMLArray_get(layersArray, i);
        if (layer.type != RVALUE_STRUCT || layer.structInst == nullptr) return false;
        layers[i] = layer.structInst;
    }

    Runner* runner = ctx->runner;
    GMLReal cx, cy;
    Instance* camera = Chapter3_resolveInstance(runner, RValue_makeReal(cache.platCamera));
    if (camera != nullptr) {
        cx = Chapter3_getBuiltin(ctx, camera, BUILTIN_VAR_X, "x") - 320;
        cy = Chapter3_getBuiltin(ctx, camera, BUILTIN_VAR_Y, "y") - 240;
    } else {
        cx = Chapter3_cameraX(runner);
        cy = Chapter3_cameraY(runner);
    }
    cx += RValue_toReal(Instance_getSelfVar(self, cache.cameraxOffset));
    cy += RValue_toReal(Instance_getSelfVar(self, cache.cameraOffset));
    GMLReal ys = Chapter5_platswapScale(ctx, cache.platswap, cache.transitionYscale);
    // hardcoded value for parity reasons o algo
    if (Chapter5_withFirst(ctx, cache.platswap) == nullptr) ctx->currentArrayOwner = (void*)(intptr_t)BACKGROUND_YSCALE_OWNER;
    GMLReal yoff = 0;
    GMLReal yOrigOffset = 0;

    Instance* cliffs = Chapter3_resolveInstance(runner, RValue_makeReal(cache.parallaxCliffs));
    if (cliffs != nullptr) {
        GMLReal horizon = RValue_toReal(Instance_getSelfVar(cliffs, cache.horizonOffsetDefault));
        yoff = (ys * -560) + (-235 + horizon);
        cy += (835 - horizon) * ys;
        yOrigOffset = (160 + RValue_toReal(Instance_getSelfVar(cliffs, cache.horizonOffsetPlatswap))) * ys;
    } else if (Chapter3_resolveInstance(runner, RValue_makeReal(cache.parallaxPillars)) != nullptr) {
        yoff = (ys * -560) + 0;
        cy += 600 * ys;
        yOrigOffset = 395 * ys;
    }

    if (!RValue_toBool(Instance_getSelfVar(ctx->globalScopeInstance, cache.pausePlat))) {
        GMLReal amount = RValue_toReal(Instance_getSelfVar(self, cache.autoscrollAmt)) +
            RValue_toReal(Instance_getSelfVar(self, cache.autoscrollSpeed));
        Instance_setSelfVar(self, cache.autoscrollAmt, RValue_makeReal(amount));
    }

    GMLReal alpha = Chapter3_getBuiltin(ctx, self, BUILTIN_VAR_IMAGE_ALPHA, "image_alpha");
    GMLReal mix = Chapter5_mergeColor(16777215, 0, 1 - alpha);
    GMLReal autoscroll = RValue_toReal(Instance_getSelfVar(self, cache.autoscrollAmt));
    cx = GMLReal_floor(cx);
    GMLReal mult = 1;

    for (int32_t i = 0; i < layerCount; i++) {
        Instance* layer = layers[i];
        GMLReal xpara = backgroundMember(layer, cache.xpara);
        RValue xArgs[] = {
            Instance_getSelfVar(layer, cache.layerid),
            RValue_makeReal(((cx * xpara) + backgroundMember(layer, cache.xoffset)) - (autoscroll * (1 - xpara)))
        };
        Chapter3_callVoid(ctx, &cache.layerX, xArgs, 2);
        GMLReal ypara = backgroundMember(layer, cache.ypara);
        GMLReal layerY = GMLReal_floor(cy * ypara) + backgroundMember(layer, cache.yorig) +
            (mult * yOrigOffset * (1 - ypara)) + backgroundMember(layer, cache.yoffset) + (yoff * mult);
        RValue yArgs[] = { Instance_getSelfVar(layer, cache.layerid), RValue_makeReal(layerY) };
        Chapter3_callVoid(ctx, &cache.layerY, yArgs, 2);
        RValue blendArgs[] = { Instance_getSelfVar(layer, cache.bgid), RValue_makeReal(mix) };
        Chapter3_callVoid(ctx, &cache.layerBackgroundBlend, blendArgs, 2);
    }

    *outResult = RValue_makeUndefined();
    return true;
}

void NativeChapter5ParallaxBackground_register(VMContext* ctx) {
    cache.platCamera = Chapter3_findObject(ctx, "obj_plat_camera");
    cache.platswap = Chapter3_findObject(ctx, "obj_platswap");
    cache.parallaxCliffs = Chapter3_findObject(ctx, "obj_parallax_cliffs");
    cache.parallaxPillars = Chapter3_findObject(ctx, "obj_parallax_pillars");
    if (cache.platCamera < 0 || cache.platswap < 0 || cache.parallaxCliffs < 0 || cache.parallaxPillars < 0) return;
    if (!Chapter3_bindBuiltin(ctx, &cache.layerX, "layer_x") ||
        !Chapter3_bindBuiltin(ctx, &cache.layerY, "layer_y") ||
        !Chapter3_bindBuiltin(ctx, &cache.layerBackgroundBlend, "layer_background_blend")) return;
    if (!VM_registerNativeScript(ctx, "gml_Object_obj_parallax_background_Draw_76", backgroundDraw)) return;
    cache.cameraxOffset = NativeScript_getSelfVarID(ctx, "camerax_offset");
    cache.cameraOffset = NativeScript_getSelfVarID(ctx, "cameray_offset");
    cache.autoscrollAmt = NativeScript_getSelfVarID(ctx, "autoscroll_amt");
    cache.autoscrollSpeed = NativeScript_getSelfVarID(ctx, "autoscroll_speed");
    cache.layers = NativeScript_getSelfVarID(ctx, "layers");
    cache.transitionYscale = NativeScript_getSelfVarID(ctx, "__transition_yscale");
    cache.horizonOffsetDefault = NativeScript_getSelfVarID(ctx, "horizon_offset_default");
    cache.horizonOffsetPlatswap = NativeScript_getSelfVarID(ctx, "horizon_offset_platswap");
    cache.layerid = NativeScript_getSelfVarID(ctx, "layerid");
    cache.bgid = NativeScript_getSelfVarID(ctx, "bgid");
    cache.xpara = NativeScript_getSelfVarID(ctx, "xpara");
    cache.ypara = NativeScript_getSelfVarID(ctx, "ypara");
    cache.xoffset = NativeScript_getSelfVarID(ctx, "xoffset");
    cache.yoffset = NativeScript_getSelfVarID(ctx, "yoffset");
    cache.yorig = NativeScript_getSelfVarID(ctx, "yorig");
    cache.pausePlat = NativeScript_getGlobalVarID(ctx, "pause_plat");
}
