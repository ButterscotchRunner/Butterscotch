#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

#include "chapter5_native_common.h"

#include "renderer.h"

static struct {
    int32_t towery, flowerSprite, leafSprite, flowerRimSprite, leafRimSprite, brightnessShader;
    int32_t init, mid, rot, width, pop, height, rad, siner, camy;
    int32_t rotation, camUpdate, finalheight, finalSpin, brightness, towerCol, outlineCol;
    NativeCallBinding setHook, resetHook;
} cache;

#define DECORATION_WITH_CAPACITY 8

static bool decorationPreDraw(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    if (self == nullptr) return false;
    Instance* towery = Chapter5_firstInstance(ctx, cache.towery);
    if (towery == nullptr) {
        *outResult = RValue_makeUndefined();
        return true;
    }
    Instance* list[DECORATION_WITH_CAPACITY];
    int32_t count = Chapter5_withCollect(ctx, cache.towery, list, DECORATION_WITH_CAPACITY);
    if (count <= 0) return false;
    *outResult = RValue_makeUndefined();

    if (!RValue_toBool(Instance_getSelfVar(self, cache.init))) {
        Chapter5_setReal(self, cache.mid, (GMLReal)towery->x);
        Instance_setSelfVar(self, cache.init, RValue_makeInt32(1));
    }
    Instance* last = list[count - 1];
    GMLReal pop = Chapter3_getReal(self, cache.pop);
    GMLReal rot = Chapter3_getReal(last, cache.rotation) + (GMLReal)self->x;
    GMLReal width = (Chapter3_getReal(last, cache.width) + pop) - 16;
    Chapter5_setReal(self, cache.rot, rot);
    Chapter5_setReal(self, cache.width, width);
    Chapter5_setReal(self, cache.height, Chapter3_getReal(last, cache.height));
    GMLReal rad = Chapter5_degtorad(rot);
    Chapter5_setReal(self, cache.rad, rad);
    GMLReal siner = GMLReal_sin(rad);
    Chapter5_setReal(self, cache.siner, siner);
    Chapter3_setBuiltin(ctx, self, BUILTIN_VAR_DEPTH, "depth", (GMLReal)towery->depth - ((siner * (100 + pop)) / 10));
    return true;
}

static bool decorationDraw(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    Runner* runner = ctx->runner;
    if (self == nullptr) return false;
    Instance* towery = Chapter5_firstInstance(ctx, cache.towery);
    if (towery == nullptr) return false;
    Instance* list[DECORATION_WITH_CAPACITY];
    int32_t count = Chapter5_withCollect(ctx, cache.towery, list, DECORATION_WITH_CAPACITY);
    if (count < 0) return false;
    *outResult = RValue_makeUndefined();

    for (int32_t i = 0; count > i; i++) {
        Instance* inst = list[i];
        if (RValue_toBool(Instance_getSelfVar(inst, cache.camUpdate))) continue;
        GMLReal camera = Chapter3_cameraY(runner);
        Chapter5_setReal(inst, cache.camy, camera);
        Chapter5_setReal(inst, cache.finalheight, GMLReal_bankersRound(Chapter3_getReal(inst, cache.height) - (camera / 2)));
        Instance_setSelfVar(inst, cache.camUpdate, RValue_makeInt32(1));
    }
    RValue toweryCamy = Instance_getSelfVar(towery, cache.camy);
    if (count > 0) Instance_setSelfVar(self, cache.camy, toweryCamy);

    GMLReal camy = Chapter3_getReal(self, cache.camy);
    GMLReal yy = (Chapter5_loop(ctx, (Chapter3_getReal(self, cache.height) + (GMLReal)self->y) - (camy / 2), 600) + camy) - 40;
    if (Chapter3_compare(ctx, yy, camy - 40) < 0 || Chapter3_compare(ctx, yy, camy + 500) > 0) return true;

    GMLReal turn = GMLReal_cos(Chapter3_getReal(self, cache.rad));
    GMLReal rot = Chapter3_getReal(self, cache.rot);
    GMLReal spin = Chapter5_loop(ctx, ((Chapter3_getReal(towery, cache.finalSpin) + rot) - 90) + R(7.5), 360);
    int32_t image = (int32_t)(spin / 15);
    GMLReal blend = Chapter5_clamp(1 - ((Chapter3_getReal(self, cache.siner) + 1) / 2), 0, 1);
    uint32_t color = Color_lerp((int32_t)RValue_toColour(Instance_getSelfVar(towery, cache.brightness)),
        (int32_t)RValue_toColour(Instance_getSelfVar(towery, cache.towerCol)), (float)Chapter5_clamp(blend, 0, 1));
    GMLReal xx = (GMLReal)towery->x + (turn * ((Chapter3_getReal(self, cache.width) / 2) - 6));
    Renderer* renderer = runner->renderer;
    float xscale = self->imageXscale;
    float yscale = self->imageYscale;
    int32_t sprite = self->spriteIndex;
    if (renderer != nullptr) Renderer_drawSpriteExt(renderer, sprite, image, (float)xx, (float)yy, xscale, yscale, 0, color, 1);

    int32_t rimSprite = sprite == cache.flowerSprite ? cache.flowerRimSprite : (sprite == cache.leafSprite ? cache.leafRimSprite : -1);
#ifdef PLATFORM_3DS
    if (renderer != nullptr && rimSprite >= 0) {
        spin = Chapter5_loop(ctx, spin - R(7.5), 360);
        blend = Chapter5_clamp(1 - Chapter5_dcos(spin), 0, 1);
        Renderer_drawSpriteExt(renderer, rimSprite, image, (float)xx, (float)yy, xscale, yscale, 0,
            RValue_toColour(Instance_getSelfVar(towery, cache.outlineCol)), (float)blend);
    }
#else
    spin = Chapter5_loop(ctx, spin - R(7.5), 360);
    blend = Chapter5_clamp(1 - Chapter5_dcos(spin), 0, 1);
    uint32_t rimColor = RValue_toColour(Instance_getSelfVar(towery, cache.outlineCol));
    RValue shaderArgs[] = { RValue_makeReal(cache.brightnessShader) };
    RValue result = NativeScript_call(ctx, &cache.setHook, "gml_Script_shader_replace_simple_set_hook", shaderArgs, 1);
    RValue_free(&result);
    if (renderer != nullptr && rimSprite >= 0) {
        Renderer_drawSpriteExt(renderer, rimSprite, image, (float)xx, (float)yy, xscale, yscale, 0, rimColor, (float)blend);
    }
    result = NativeScript_call(ctx, &cache.resetHook, "gml_Script_shader_replace_simple_reset_hook", nullptr, 0);
    RValue_free(&result);
#endif
    if (renderer != nullptr) renderer->vtable->gpuSetBlendMode(renderer, 0);
    return true;
}

void NativeChapter5FloweryTowerDecoration_register(VMContext* ctx) {
    if (!Chapter5_isGame(ctx)) return;
    cache.towery = Chapter3_findObject(ctx, "obj_flowery_towery");
    cache.flowerSprite = Chapter3_findSprite(ctx, "spr_fcastle_tower_flower");
    cache.leafSprite = Chapter3_findSprite(ctx, "spr_fcastle_tower_leaf");
    cache.flowerRimSprite = Chapter3_findSprite(ctx, "spr_fcastle_tower_flower_rim");
    cache.leafRimSprite = Chapter3_findSprite(ctx, "spr_fcastle_tower_leaf_rim");
    cache.brightnessShader = -1;
    for (uint32_t i = 0; i < ctx->dataWin->shdr.count; i++) {
        const char* name = ctx->dataWin->shdr.shaders[i].name;
        if (name != nullptr && strcmp(name, "shd_brightness_to_alpha") == 0) cache.brightnessShader = (int32_t)i;
    }
    if (cache.towery < 0 || cache.flowerSprite < 0 || cache.leafSprite < 0 || cache.flowerRimSprite < 0 ||
        cache.leafRimSprite < 0 || cache.brightnessShader < 0) return;
    cache.setHook = (NativeCallBinding)NATIVE_CALL_BINDING_INIT;
    cache.resetHook = (NativeCallBinding)NATIVE_CALL_BINDING_INIT;
    if (!NativeScript_canCall(ctx, &cache.setHook, "gml_Script_shader_replace_simple_set_hook") ||
        !NativeScript_canCall(ctx, &cache.resetHook, "gml_Script_shader_replace_simple_reset_hook")) return;

#define SELF_VAR(field, name) cache.field = NativeScript_getSelfVarID(ctx, name);
    SELF_VAR(init, "init") SELF_VAR(mid, "mid") SELF_VAR(rot, "rot") SELF_VAR(width, "width") SELF_VAR(pop, "pop")
    SELF_VAR(height, "height") SELF_VAR(rad, "rad") SELF_VAR(siner, "siner") SELF_VAR(camy, "camy")
    SELF_VAR(rotation, "rotation") SELF_VAR(camUpdate, "cam_update") SELF_VAR(finalheight, "finalheight")
    SELF_VAR(finalSpin, "final_spin") SELF_VAR(brightness, "brightness") SELF_VAR(towerCol, "towerCol")
    SELF_VAR(outlineCol, "outlineCol")
#undef SELF_VAR

    VM_registerNativeScript(ctx, "gml_Object_obj_flowery_tower_decoration_Draw_76", decorationPreDraw);
    VM_registerNativeScript(ctx, "gml_Object_obj_flowery_tower_decoration_Draw_0", decorationDraw);
}
