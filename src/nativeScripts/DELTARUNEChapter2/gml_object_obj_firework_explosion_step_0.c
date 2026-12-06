#include "nativeScripts/native_runtime.h"

#include "gml_array.h"
#include "instance.h"
#include "renderer.h"
#include "runner.h"

#include <string.h>

#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

#define FIREWORK_ARRAYS(X) \
    X(mypixelx) X(mypixely) X(pixelvsp) X(pixelgravoffset) X(pixelvspmaxoffset) \
    X(pixelexpandprog) X(pixelexpandspd) X(pixelexpand_h) X(pixelexpand_v) \
    X(pixelscale) X(pixelalpha) X(pixelspritechangealarm) X(pixelrgb)

static struct {
#define DECLARE_ID(name) int32_t name;
    FIREWORK_ARRAYS(DECLARE_ID)
#undef DECLARE_ID
    int32_t time, pixels, maintainShape, gravity, maxVsp, scaleBonus;
    int32_t shineSprite, particleSprite;
} cache;

typedef struct {
#define DECLARE_ARRAY(name) RValue* name;
    FIREWORK_ARRAYS(DECLARE_ARRAY)
#undef DECLARE_ARRAY
} FireworkArrays;

static FireworkArrays fireworkArrays(Instance* self) {
    FireworkArrays arrays;
#define BIND_ARRAY(name) arrays.name = IntRValueHashMap_findSlot(&self->selfVars, cache.name);
    FIREWORK_ARRAYS(BIND_ARRAY)
#undef BIND_ARRAY
    return arrays;
}

static GMLReal fireworkPixelReal(RValue* array, int32_t index) {
    return RValue_toReal(GMLArray_getOnArrayRef(array, index));
}

static GMLReal fireworkOffset(GMLReal value, GMLReal expansion) {
    GMLReal result = 0 + value * expansion;
#ifdef USE_FLOAT_REALS
    if (result == 0 && value != 0) result = GMLReal_nextafter(0, value);
#endif
    return result;
}

static bool fireworkExplosionStep(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    GMLReal epsilon = ctx->runner->mathEpsilon;
    GMLReal time = RValue_toReal(Instance_getSelfVar(self, cache.time)) + 1;
    Instance_setSelfVar(self, cache.time, RValue_makeReal(time));
    GMLReal pixels = RValue_toReal(Instance_getSelfVar(self, cache.pixels));
    bool maintainShape = RValue_toBool(Instance_getSelfVar(self, cache.maintainShape));
    GMLReal gravity = RValue_toReal(Instance_getSelfVar(self, cache.gravity));
    GMLReal maxVsp = RValue_toReal(Instance_getSelfVar(self, cache.maxVsp));
    FireworkArrays arrays = fireworkArrays(self);

    for (int32_t i = 0; NativeScript_compareReals(i, pixels, epsilon) < 0; ++i) {
        GMLReal vsp = fireworkPixelReal(arrays.pixelvsp, i);
        GMLReal y = fireworkPixelReal(arrays.mypixely, i) + vsp;
        VM_setArrayElement(ctx, arrays.mypixely, i, RValue_makeReal(y));

        if (maintainShape) {
            vsp = fireworkPixelReal(arrays.pixelvsp, i) + gravity;
            VM_setArrayElement(ctx, arrays.pixelvsp, i, RValue_makeReal(vsp));
            if (NativeScript_compareReals(vsp, maxVsp, epsilon) > 0)
                VM_setArrayElement(ctx, arrays.pixelvsp, i, RValue_makeReal(maxVsp));
        } else {
            vsp = fireworkPixelReal(arrays.pixelvsp, i) + fireworkPixelReal(arrays.pixelgravoffset, i);
            VM_setArrayElement(ctx, arrays.pixelvsp, i, RValue_makeReal(vsp));
            GMLReal limit = maxVsp + fireworkPixelReal(arrays.pixelvspmaxoffset, i);
            if (NativeScript_compareReals(vsp, limit, epsilon) > 0)
                VM_setArrayElement(ctx, arrays.pixelvsp, i, RValue_makeReal(limit));
        }

        GMLReal progress = fireworkPixelReal(arrays.pixelexpandprog, i);
        if (NativeScript_compareReals(progress, 1, epsilon) < 0) {
            progress += fireworkPixelReal(arrays.pixelexpandspd, i);
            VM_setArrayElement(ctx, arrays.pixelexpandprog, i, RValue_makeReal(progress));
            if (NativeScript_compareReals(progress, 1, epsilon) >= 0)
                VM_setArrayElement(ctx, arrays.pixelexpandprog, i, RValue_makeReal(1));
            GMLReal expansion = GMLReal_sin((GMLReal)1.5707963267948966 *
                fireworkPixelReal(arrays.pixelexpandprog, i));
            VM_setArrayElement(ctx, arrays.pixelexpand_h, i, RValue_makeReal(expansion));
            VM_setArrayElement(ctx, arrays.pixelexpand_v, i,
                RValue_makeReal(GMLReal_sin((GMLReal)1.0995574287564276 * expansion)));
        } else {
            GMLReal expansion = fireworkPixelReal(arrays.pixelexpand_v, i) +
                ((GMLReal)0.01 + fireworkPixelReal(arrays.pixelexpandspd, i) * (GMLReal)0.01);
            VM_setArrayElement(ctx, arrays.pixelexpand_v, i, RValue_makeReal(expansion));
            expansion = fireworkPixelReal(arrays.pixelexpand_h, i) +
                ((GMLReal)0.01 + fireworkPixelReal(arrays.pixelexpandspd, i) * (GMLReal)0.01);
            VM_setArrayElement(ctx, arrays.pixelexpand_h, i, RValue_makeReal(expansion));
            if (NativeScript_compareReals(fireworkPixelReal(arrays.pixelvsp, i), 1, epsilon) >= 0) {
                GMLReal scale = fireworkPixelReal(arrays.pixelscale, i) - (GMLReal)0.02;
                VM_setArrayElement(ctx, arrays.pixelscale, i, RValue_makeReal(scale));
                if (NativeScript_compareReals(scale, 0, epsilon) <= 0)
                    VM_setArrayElement(ctx, arrays.pixelscale, i, RValue_makeReal(0));
            }
        }

        if (!maintainShape) {
            GMLReal alpha = fireworkPixelReal(arrays.pixelalpha, i) - (GMLReal)0.01;
            VM_setArrayElement(ctx, arrays.pixelalpha, i, RValue_makeReal(alpha));
        }
        RValue alarm = GMLArray_getOnArrayRef(arrays.pixelspritechangealarm, i);
        if (RValue_toBool(alarm))
            VM_setArrayElement(ctx, arrays.pixelspritechangealarm, i,
                RValue_makeReal(RValue_toReal(alarm) - 1));
    }
    *outResult = RValue_makeUndefined();
    return true;
}

static bool fireworkExplosionDraw(VMContext* ctx, RValue* outResult) {
    Renderer* renderer = ctx->runner->renderer;
    if (renderer == nullptr) return false;
    Instance* self = ctx->currentCallFrame->self;
    GMLReal epsilon = ctx->runner->mathEpsilon;
    GMLReal pixels = RValue_toReal(Instance_getSelfVar(self, cache.pixels));
    GMLReal time = RValue_toReal(Instance_getSelfVar(self, cache.time));
    GMLReal colorAmount = GMLReal_fmin(time / 30, 1);
    FireworkArrays arrays = fireworkArrays(self);
    renderer->vtable->gpuSetBlendMode(renderer, bm_add);

    for (int32_t i = 0; NativeScript_compareReals(i, pixels, epsilon) < 0; ++i) {
        GMLReal x = fireworkOffset(fireworkPixelReal(arrays.mypixelx, i),
            fireworkPixelReal(arrays.pixelexpand_h, i));
        GMLReal y = fireworkOffset(fireworkPixelReal(arrays.mypixely, i),
            fireworkPixelReal(arrays.pixelexpand_v, i));
        bool shine = !RValue_toBool(GMLArray_getOnArrayRef(arrays.pixelspritechangealarm, i));
        int32_t sprite = shine ? cache.shineSprite : cache.particleSprite;
        int32_t frame = shine ? (int32_t)GMLReal_fmod(i + (GMLReal)0.3 * time, 4) : 0;
        GMLReal scaleBonus = shine ? 1 : 0;
        Instance_setSelfVar(self, cache.scaleBonus, RValue_makeReal(scaleBonus));
        uint32_t color = Color_lerp(0xFFFFFF,
            RValue_toColour(GMLArray_getOnArrayRef(arrays.pixelrgb, i)), (float)colorAmount);
        GMLReal scale = fireworkPixelReal(arrays.pixelscale, i) + scaleBonus;
        if (frame < 0) frame = (int32_t)self->imageIndex;
        Renderer_drawSpriteExt(renderer, sprite, frame,
            (float)((GMLReal)self->x + x), (float)((GMLReal)self->y + y),
            (float)scale, (float)scale, 0, color, (float)fireworkPixelReal(arrays.pixelalpha, i));
    }
    renderer->vtable->gpuSetBlendMode(renderer, bm_normal);
    *outResult = RValue_makeUndefined();
    return true;
}

void NativeChapter2FireworkExplosion_register(VMContext* ctx) {
    cache.shineSprite = -1;
    cache.particleSprite = -1;
    for (uint32_t i = 0; i < ctx->dataWin->sprt.count; ++i) {
        const Sprite* sprite = &ctx->dataWin->sprt.sprites[i];
        if (!sprite->present) continue;
        if (strcmp(sprite->name, "spr_firework_shine") == 0)
            cache.shineSprite = (int32_t)i;
        else if (strcmp(sprite->name, "spr_firework_ptc2") == 0)
            cache.particleSprite = (int32_t)i;
    }
    if (cache.shineSprite < 0 || cache.particleSprite < 0) return;

#define RESOLVE_SELF(name) cache.name = NativeScript_getSelfVarID(ctx, #name);
    FIREWORK_ARRAYS(RESOLVE_SELF)
#undef RESOLVE_SELF
    cache.time = NativeScript_getSelfVarID(ctx, "time");
    cache.pixels = NativeScript_getSelfVarID(ctx, "pixels");
    cache.maintainShape = NativeScript_getSelfVarID(ctx, "maintain_shape");
    cache.gravity = NativeScript_getSelfVarID(ctx, "def_grav");
    cache.maxVsp = NativeScript_getSelfVarID(ctx, "max_vsp");
    cache.scaleBonus = NativeScript_getSelfVarID(ctx, "scalebonus");
    VM_registerNativeScript(ctx, "gml_Object_obj_firework_explosion_Step_0", fireworkExplosionStep);
    VM_registerNativeScript(ctx, "gml_Object_obj_firework_explosion_Draw_0", fireworkExplosionDraw);
}
