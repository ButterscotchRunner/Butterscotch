#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

#include "chapter5_native_common.h"

#include "renderer.h"

static struct {
    int32_t movingLayers, sunlayer, platswap, paletteMapper;
    int32_t daddy, simple, layerAlpha, sprites, transitionYscale;
    int32_t extraYOffset, horizonOffsetDefault, horizonOffsetPlatswap, sunx, suny, sunColour, palette;
    int32_t hasGradient, hasCaveWalls;
    int32_t uPalIdx, uPalWidth, uPalHeight, uPalUvs, uPalBlend, uPalSampler;
    Chapter3Builtin shaderSetUniformF, spriteGetWidth, spriteGetHeight, spriteGetUvs, textureSetStage, spriteGetTexture;
    NativeCallBinding setHook, resetHook;
} cache;

typedef struct {
    GMLReal camx, camy, sunxOffset, extraY, platScale, horizonDefault, horizonPlatform;
} LayerFrame;

static Instance* resolveDaddy(VMContext* ctx, Instance* self) {
    RValue daddy = Instance_getSelfVar(self, cache.daddy);
    if (!Chapter3_instanceExists(ctx, daddy)) return nullptr;
    return Chapter3_resolveInstance(ctx->runner, daddy);
}

static void setupFrame(VMContext* ctx, Instance* daddy, bool simple, LayerFrame* frame) {
    Runner* runner = ctx->runner;
    frame->camx = Chapter3_cameraX(runner);
    frame->camy = Chapter3_cameraY(runner);
    frame->sunxOffset = 200;
    frame->extraY = 0;
    frame->horizonDefault = 266;
    frame->horizonPlatform = 0;
    if (!simple) {
        frame->extraY = Chapter3_getReal(daddy, cache.extraYOffset);
        frame->horizonDefault = Chapter3_getReal(daddy, cache.horizonOffsetDefault);
        frame->horizonPlatform = Chapter3_getReal(daddy, cache.horizonOffsetPlatswap);
        frame->sunxOffset = Chapter3_getReal(daddy, cache.sunx) * 200;
    }
    frame->platScale = Chapter5_platswapScale(ctx, cache.platswap, cache.transitionYscale);
}

static void activateShader(VMContext* ctx, Instance* self, Instance* daddy) {
#ifdef PLATFORM_3DS
    (void)ctx;
    (void)self;
    (void)daddy;
#else
    RValue hookArgs[] = { RValue_makeReal(cache.paletteMapper) };
    RValue result = NativeScript_call(ctx, &cache.setHook, "gml_Script_shader_replace_simple_set_hook", hookArgs, 1);
    RValue_free(&result);
    RValue palette = Instance_getSelfVar(daddy, cache.palette);
    RValue paletteArgs[] = { palette };
    RValue uniforms[][2] = {
        { Instance_getSelfVar(self, cache.uPalIdx), Instance_getSelfVar(daddy, cache.sunColour) },
        { Instance_getSelfVar(self, cache.uPalWidth), RValue_makeReal(Chapter3_callReal(ctx, &cache.spriteGetWidth, paletteArgs, 1)) },
        { Instance_getSelfVar(self, cache.uPalHeight), RValue_makeReal(Chapter3_callReal(ctx, &cache.spriteGetHeight, paletteArgs, 1)) },
        { Instance_getSelfVar(self, cache.uPalBlend), Instance_getSelfVar(daddy, cache.suny) },
    };
    for (int32_t i = 0; i < 4; i++) Chapter3_callVoid(ctx, &cache.shaderSetUniformF, uniforms[i], 2);
    RValue uvArgs[] = { palette, RValue_makeReal(0) };
    RValue uvs = Chapter3_call(ctx, &cache.spriteGetUvs, uvArgs, 2);
    RValue uvUniform[] = {
        Instance_getSelfVar(self, cache.uPalUvs),
        uvs.type == RVALUE_ARRAY ? GMLArray_get(uvs.array, 0) : RValue_makeUndefined(),
        uvs.type == RVALUE_ARRAY ? GMLArray_get(uvs.array, 1) : RValue_makeUndefined(),
        uvs.type == RVALUE_ARRAY ? GMLArray_get(uvs.array, 2) : RValue_makeUndefined(),
        uvs.type == RVALUE_ARRAY ? GMLArray_get(uvs.array, 3) : RValue_makeUndefined(),
    };
    Chapter3_callVoid(ctx, &cache.shaderSetUniformF, uvUniform, 5);
    RValue_free(&uvs);
    RValue textureArgs[] = { palette, RValue_makeReal(0) };
    RValue texture = Chapter3_call(ctx, &cache.spriteGetTexture, textureArgs, 2);
    RValue stageArgs[] = { Instance_getSelfVar(self, cache.uPalSampler), texture };
    Chapter3_callVoid(ctx, &cache.textureSetStage, stageArgs, 2);
    RValue_free(&texture);
#endif
}

static void resetShader(VMContext* ctx) {
#ifdef PLATFORM_3DS
    (void)ctx;
#else
    RValue result = NativeScript_call(ctx, &cache.resetHook, "gml_Script_shader_replace_simple_reset_hook", nullptr, 0);
    RValue_free(&result);
#endif
}

static void drawLayer(VMContext* ctx, Instance* self, int32_t index, const LayerFrame* frame) {
    RValue alphas = Instance_getSelfVar(self, cache.layerAlpha);
    GMLReal alpha = RValue_toReal(GMLArray_get(alphas.array, index));
    if (Chapter3_compare(ctx, alpha, 0) <= 0) return;
    GMLReal drawx = frame->camx + 320;
    GMLReal drawy = frame->camy + frame->horizonDefault + (frame->platScale * frame->horizonPlatform);
    if (index == 1) {
        drawx = frame->camx - 200;
    } else if (index == 4 || index == 5) {
        drawx = frame->camx + 320;
        drawy = frame->camy - 200;
    }
    drawx += frame->sunxOffset;
    drawy += frame->extraY;
    Renderer* renderer = ctx->runner->renderer;
    if (renderer == nullptr) return;
    RValue sprites = Instance_getSelfVar(self, cache.sprites);
    Renderer_drawSpriteExt(renderer, RValue_toInt32(GMLArray_get(sprites.array, index)), 0, (float)drawx, (float)drawy,
        self->imageXscale, self->imageYscale, 0, 0xFFFFFF, (float)alpha);
}

static bool arraysValid(Instance* self) {
    RValue alphas = Instance_getSelfVar(self, cache.layerAlpha);
    RValue sprites = Instance_getSelfVar(self, cache.sprites);
    return alphas.type == RVALUE_ARRAY && sprites.type == RVALUE_ARRAY &&
        GMLArray_length1D(alphas.array) >= 6 && GMLArray_length1D(sprites.array) >= 6;
}

static void sunlayerUser0(VMContext* ctx, Instance* self, Instance* inst) {
    Runner_executeEventFromObject(ctx->runner, inst, self, inst->objectIndex, EVENT_OTHER, OTHER_USER0);
}

static bool movingLayersStep(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    if (self == nullptr) return false;
    Instance* daddy = resolveDaddy(ctx, self);
    if (daddy == nullptr || RValue_toBool(Instance_getSelfVar(self, cache.simple))) {
        *outResult = RValue_makeUndefined();
        return true;
    }
    RValue alphas = Instance_getSelfVar(self, cache.layerAlpha);
    if (alphas.type != RVALUE_ARRAY) return false;
    GMLArray* array = alphas.array;
    if (RValue_toBool(Instance_getSelfVar(daddy, cache.hasGradient))) {
        GMLArray_set(array, 1, RValue_makeReal(1 - (4 * Chapter3_getReal(daddy, cache.suny))));
    } else {
        GMLArray_set(array, 1, RValue_makeInt32(0));
    }
    if (RValue_toBool(Instance_getSelfVar(daddy, cache.hasCaveWalls))) {
        GMLArray_set(array, 0, RValue_makeInt32(0));
        GMLArray_set(array, 2, RValue_makeInt32(0));
        GMLArray_set(array, 3, RValue_makeInt32(1));
    } else {
        GMLArray_set(array, 3, RValue_makeInt32(0));
        GMLArray_set(array, 4, RValue_makeInt32(0));
    }
    *outResult = RValue_makeUndefined();
    return true;
}

static bool movingLayersDraw(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    if (self == nullptr) return false;
    Instance* daddy = resolveDaddy(ctx, self);
    if (daddy == nullptr) {
        *outResult = RValue_makeUndefined();
        return true;
    }
    if (!arraysValid(self)) return false;
    bool simple = RValue_toBool(Instance_getSelfVar(self, cache.simple));
    LayerFrame frame;
    setupFrame(ctx, daddy, simple, &frame);
    *outResult = RValue_makeUndefined();

    Chapter3_with(ctx, self, cache.sunlayer, sunlayerUser0);

    if (!arraysValid(self)) return true;
    RValue alphas = Instance_getSelfVar(self, cache.layerAlpha);
    if (RValue_toBool(GMLArray_get(alphas.array, 2)) || RValue_toBool(GMLArray_get(alphas.array, 3))) {
        if (!simple) activateShader(ctx, self, daddy);
        drawLayer(ctx, self, 2, &frame);
        drawLayer(ctx, self, 3, &frame);
        if (!simple) resetShader(ctx);
    }
    return true;
}

static bool movingLayersBackDraw(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    if (self == nullptr) return false;
    Instance** list = Chapter5_withList(ctx, cache.movingLayers);
    int32_t count = (int32_t)arrlen(list);
    for (int32_t i = 0; count > i; i++) {
        if (!arraysValid(list[i])) {
            arrfree(list);
            return false;
        }
    }
    *outResult = RValue_makeUndefined();
    for (int32_t i = 0; count > i; i++) {
        Instance* layers = list[i];
        if (i > 0 && !layers->active) continue;
        Instance* daddy = resolveDaddy(ctx, layers);
        if (daddy == nullptr) break;
        bool simple = RValue_toBool(Instance_getSelfVar(layers, cache.simple));
        LayerFrame frame;
        setupFrame(ctx, daddy, simple, &frame);
        if (!simple) activateShader(ctx, layers, daddy);
        drawLayer(ctx, layers, 5, &frame);
        if (!simple) resetShader(ctx);
        drawLayer(ctx, layers, 1, &frame);
    }
    arrfree(list);
    return true;
}

void NativeChapter5ParallaxCliffsMovingLayers_register(VMContext* ctx) {
    if (!Chapter5_isGame(ctx)) return;
    cache.movingLayers = Chapter3_findObject(ctx, "obj_parallax_cliffs_moving_layers");
    cache.sunlayer = Chapter3_findObject(ctx, "obj_parallax_cliffs_sunlayer");
    cache.platswap = Chapter3_findObject(ctx, "obj_platswap");
    cache.paletteMapper = -1;
    for (uint32_t i = 0; i < ctx->dataWin->shdr.count; i++) {
        const char* name = ctx->dataWin->shdr.shaders[i].name;
        if (name != nullptr && strcmp(name, "shd_palettemapper") == 0) cache.paletteMapper = (int32_t)i;
    }
    if (cache.movingLayers < 0 || cache.sunlayer < 0 || cache.platswap < 0 || cache.paletteMapper < 0) return;
    if (!Chapter3_bindBuiltin(ctx, &cache.shaderSetUniformF, "shader_set_uniform_f") ||
        !Chapter3_bindBuiltin(ctx, &cache.spriteGetWidth, "sprite_get_width") ||
        !Chapter3_bindBuiltin(ctx, &cache.spriteGetHeight, "sprite_get_height") ||
        !Chapter3_bindBuiltin(ctx, &cache.spriteGetUvs, "sprite_get_uvs") ||
        !Chapter3_bindBuiltin(ctx, &cache.textureSetStage, "texture_set_stage") ||
        !Chapter3_bindBuiltin(ctx, &cache.spriteGetTexture, "sprite_get_texture")) return;
    cache.setHook = (NativeCallBinding)NATIVE_CALL_BINDING_INIT;
    cache.resetHook = (NativeCallBinding)NATIVE_CALL_BINDING_INIT;
    if (!NativeScript_canCall(ctx, &cache.setHook, "gml_Script_shader_replace_simple_set_hook") ||
        !NativeScript_canCall(ctx, &cache.resetHook, "gml_Script_shader_replace_simple_reset_hook")) return;

#define SELF_VAR(field, name) cache.field = NativeScript_getSelfVarID(ctx, name);
    SELF_VAR(daddy, "daddy") SELF_VAR(simple, "simple") SELF_VAR(layerAlpha, "layer_alpha") SELF_VAR(sprites, "sprites")
    SELF_VAR(transitionYscale, "__transition_yscale") SELF_VAR(extraYOffset, "extra_y_offset")
    SELF_VAR(horizonOffsetDefault, "horizon_offset_default") SELF_VAR(horizonOffsetPlatswap, "horizon_offset_platswap")
    SELF_VAR(sunx, "sunx") SELF_VAR(suny, "suny") SELF_VAR(sunColour, "sun_colour") SELF_VAR(palette, "palette")
    SELF_VAR(hasGradient, "has_gradient") SELF_VAR(hasCaveWalls, "has_cave_walls") SELF_VAR(uPalIdx, "u_pal_idx")
    SELF_VAR(uPalWidth, "u_pal_width") SELF_VAR(uPalHeight, "u_pal_height") SELF_VAR(uPalUvs, "u_pal_uvs")
    SELF_VAR(uPalBlend, "u_pal_blend") SELF_VAR(uPalSampler, "u_pal_sampler")
#undef SELF_VAR

    VM_registerNativeScript(ctx, "gml_Object_obj_parallax_cliffs_moving_layers_Step_0", movingLayersStep);
    VM_registerNativeScript(ctx, "gml_Object_obj_parallax_cliffs_moving_layers_Draw_0", movingLayersDraw);
    VM_registerNativeScript(ctx, "gml_Object_obj_parallax_cliffs_moving_layers_back_Draw_0", movingLayersBackDraw);
}
