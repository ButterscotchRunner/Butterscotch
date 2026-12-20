#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

#include "../chapter5_native_common.h"

#include "renderer.h"

#ifdef PLATFORM_3DS
#include "3ds/3ds_renderer.h"
#endif

static struct {
    int32_t surfRipples, ripples, curves, blend;
    int32_t life, lifemax, x, y, hsp, vsp, fric, curve, rad, radstart, radmax, thickness, yratio, col, banding, fading;
    int32_t rippleShader;
    Chapter3Builtin max, lerp, animcurveEvaluate, surfaceExists, surfaceCreate, surfaceSetTarget, surfaceResetTarget;
    Chapter3Builtin drawClearAlpha, drawSetColour, blendmode, blendmodeExtSepalpha, arrayDelete, drawSurfaceExt;
    Chapter3Builtin colorWriteEnable;
    NativeCallBinding approach;
} cache;

static RValue ripplesAdd(RValue a, RValue b) {
    if (a.type == RVALUE_INT32 && b.type == RVALUE_INT32) return RValue_makeInt32(a.int32 + b.int32);
    return RValue_makeReal(RValue_toReal(a) + RValue_toReal(b));
}

static RValue ripplesDecrement(RValue a) {
    if (a.type == RVALUE_INT32) return RValue_makeInt32(a.int32 - 1);
    return RValue_makeReal(RValue_toReal(a) - 1);
}

static void ripplesSetBlend(VMContext* ctx, int32_t mode) {
    RValue arg = RValue_makeReal(mode);
    Chapter3_callVoid(ctx, &cache.blendmode, &arg, 1);
}

static void ripplesBand(Renderer* renderer, GMLReal cx, GMLReal cy, GMLReal inner, GMLReal outer,
    GMLReal yratio, uint32_t color, float alpha, int32_t segments) {
    if (outer <= inner || alpha <= 0.0f) return;
    if (inner < 0) inner = 0;
#ifdef PLATFORM_3DS
    if (C3D_drawEllipseRing(renderer, (float)cx, (float)cy, (float)inner, (float)outer, (float)yratio, color, alpha)) return;
#endif
    GMLReal step = (GMLReal)(2.0 * M_PI) / segments;
    float previousInnerX = (float)(cx + inner), previousInnerY = (float)cy;
    float previousOuterX = (float)(cx + outer), previousOuterY = (float)cy;
    for (int32_t i = 1; i <= segments; ++i) {
        GMLReal c = GMLReal_cos(step * i), s = GMLReal_sin(step * i);
        float innerX = (float)(cx + inner * c), innerY = (float)(cy + inner * s / yratio);
        float outerX = (float)(cx + outer * c), outerY = (float)(cy + outer * s / yratio);
        renderer->vtable->drawTriangle(renderer, previousOuterX, previousOuterY, outerX, outerY,
            previousInnerX, previousInnerY, color, color, color, alpha, false);
        if (inner > 0) {
            renderer->vtable->drawTriangle(renderer, previousInnerX, previousInnerY, outerX, outerY,
                innerX, innerY, color, color, color, alpha, false);
        }
        previousInnerX = innerX;
        previousInnerY = innerY;
        previousOuterX = outerX;
        previousOuterY = outerY;
    }
}

static void ripplesDrawRing(VMContext* ctx, GMLReal cx, GMLReal cy, GMLReal rad, GMLReal radmax,
    GMLReal thickness, GMLReal yratio, int32_t banding, bool fading, uint32_t color) {
    Renderer* renderer = ctx->runner->renderer;
    if (yratio <= (GMLReal)0.001) yratio = (GMLReal)0.001;
    GMLReal reach = rad / yratio > rad ? rad / yratio : rad;
    bool masks[4] = {true, true, true, false};
    RValue maskArgs[4];
    for (int32_t i = 0; i < 4; ++i) maskArgs[i] = RValue_makeBool(masks[i]);
    Chapter3_callVoid(ctx, &cache.colorWriteEnable, maskArgs, 4);
    renderer->vtable->drawRectangle(renderer, (float)(cx - rad), (float)(cy - reach), (float)(cx + rad),
        (float)(cy + reach), color, renderer->drawAlpha, false);
    maskArgs[3] = RValue_makeBool(true);
    Chapter3_callVoid(ctx, &cache.colorWriteEnable, maskArgs, 4);

    GMLReal fade = 1;
    if (fading) {
        GMLReal start = radmax / (GMLReal)3.0;
        fade = 1 - (rad - start) / (radmax - start);
        if (fade > 1) fade = 1;
        if (fade <= 0) return;
    }
    int32_t segments = reach > 160 ? 96 : reach > 40 ? 48 : 24;
    GMLReal inner = rad - thickness;
    if (banding == 0) {
        GMLReal rim = thickness / (GMLReal)3.0;
        ripplesBand(renderer, cx, cy, inner, inner + rim, yratio, color, (float)(0.6 * fade), segments);
        ripplesBand(renderer, cx, cy, inner + rim, inner + rim * 2, yratio, color, (float)(0.8 * fade), segments);
        ripplesBand(renderer, cx, cy, inner + rim * 2, rad, yratio, color, (float)fade, segments);
    } else if (banding == 1) {
        GMLReal start = inner > 0 ? inner : 0;
        for (int32_t i = 0; i < 6; ++i) {
            GMLReal a = start + (rad - start) * i / 6, b = start + (rad - start) * (i + 1) / 6;
            ripplesBand(renderer, cx, cy, a, b, yratio, color, (float)(((a + b) / 2 / rad) * fade), segments);
        }
    } else {
        ripplesBand(renderer, cx, cy, inner, rad, yratio, color, (float)fade, segments);
    }
}

static bool ripplesDraw(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    Runner* runner = ctx->runner;
    Renderer* renderer = runner->renderer;
    if (self == nullptr || renderer == nullptr || renderer->vtable->drawTriangle == nullptr) return false;
    if (renderer->vtable->shaderIsCompiled != nullptr && cache.rippleShader >= 0 &&
        renderer->vtable->shaderIsCompiled(renderer, cache.rippleShader)) return false;
    *outResult = RValue_makeUndefined();
    if (!self->visible) return true;

    GMLCamera* camera = Runner_getCameraForView(runner, 0);
    GMLReal cx = camera != nullptr ? (GMLReal)camera->viewX : -1;
    GMLReal cy = camera != nullptr ? (GMLReal)camera->viewY : -1;

    RValue surface = Instance_getSelfVar(self, cache.surfRipples);
    if (!RValue_toBool(Chapter3_call(ctx, &cache.surfaceExists, &surface, 1))) {
        RValue size[] = {RValue_makeReal(640), RValue_makeReal(480)};
        RValue created = Chapter3_call(ctx, &cache.surfaceCreate, size, 2);
        Instance_setSelfVar(self, cache.surfRipples, created);
        RValue_free(&created);
        surface = Instance_getSelfVar(self, cache.surfRipples);
    }

    int32_t deleteCount = 0;
    Chapter3_callVoid(ctx, &cache.surfaceSetTarget, &surface, 1);
    RValue clearArgs[] = {RValue_makeReal(0), RValue_makeReal(0)};
    Chapter3_callVoid(ctx, &cache.drawClearAlpha, clearArgs, 2);

    RValue ripples = Instance_getSelfVar(self, cache.ripples);
    GMLArray* list = ripples.type == RVALUE_ARRAY ? ripples.array : nullptr;
    int32_t count = list != nullptr ? GMLArray_length1D(list) : 0;
    GMLArray* curves = Instance_getSelfVar(self, cache.curves).type == RVALUE_ARRAY
        ? Instance_getSelfVar(self, cache.curves).array : nullptr;
    GMLReal epsilon = runner->mathEpsilon;

    for (int32_t i = 0; i < count; ++i) {
        RValue entry = GMLArray_get(list, i);
        if (entry.type != RVALUE_STRUCT || entry.structInst == nullptr) continue;
        Instance* ripple = entry.structInst;

        RValue lifeArgs[] = {RValue_makeInt32(0), ripplesDecrement(Instance_getSelfVar(ripple, cache.life))};
        RValue life = Chapter3_call(ctx, &cache.max, lifeArgs, 2);
        Instance_setSelfVar(ripple, cache.life, life);
        Instance_setSelfVar(ripple, cache.x, ripplesAdd(Instance_getSelfVar(ripple, cache.x), Instance_getSelfVar(ripple, cache.hsp)));
        Instance_setSelfVar(ripple, cache.y, ripplesAdd(Instance_getSelfVar(ripple, cache.y), Instance_getSelfVar(ripple, cache.vsp)));

        const int32_t speeds[2] = {cache.hsp, cache.vsp};
        for (int32_t k = 0; k < 2; ++k) {
            RValue speed = Instance_getSelfVar(ripple, speeds[k]);
            if (NativeScript_compareReals(RValue_toReal(speed), 0, epsilon) <= 0) continue;
            RValue args[] = {speed, RValue_makeInt32(0), Instance_getSelfVar(ripple, cache.fric)};
            RValue result = NativeScript_call(ctx, &cache.approach, "gml_Script_scr_approach", args, 3);
            Instance_setSelfVar(ripple, speeds[k], result);
            RValue_free(&result);
        }

        GMLReal xx = RValue_toReal(Instance_getSelfVar(ripple, cache.x)) - cx;
        GMLReal yy = RValue_toReal(Instance_getSelfVar(ripple, cache.y)) - cy;
        RValue curveArgs[] = {
            GMLArray_get(curves, RValue_toInt32(Instance_getSelfVar(ripple, cache.curve))),
            RValue_makeReal(1 - (RValue_toReal(Instance_getSelfVar(ripple, cache.life)) /
                RValue_toReal(Instance_getSelfVar(ripple, cache.lifemax)))),
        };
        RValue percent = Chapter3_call(ctx, &cache.animcurveEvaluate, curveArgs, 2);
        RValue radArgs[] = {Instance_getSelfVar(ripple, cache.radstart), Instance_getSelfVar(ripple, cache.radmax), percent};
        RValue rad = Chapter3_call(ctx, &cache.lerp, radArgs, 3);
        Instance_setSelfVar(ripple, cache.rad, rad);
        RValue thicknessArgs[] = {Instance_getSelfVar(ripple, cache.thickness), RValue_makeInt32(0), percent};
        GMLReal thickness = Chapter3_callReal(ctx, &cache.lerp, thicknessArgs, 3);
        RValue_free(&percent);

        GMLReal radius = RValue_toReal(Instance_getSelfVar(ripple, cache.rad));
        if (NativeScript_compareReals(radius, 0, epsilon) > 0) {
            RValue col = Instance_getSelfVar(ripple, cache.col);
            Chapter3_callVoid(ctx, &cache.drawSetColour, &col, 1);
            ripplesSetBlend(ctx, bm_add);
            RValue ext[] = {RValue_makeReal(bm_one), RValue_makeReal(bm_zero), RValue_makeReal(bm_src_alpha), RValue_makeReal(bm_inv_src_alpha)};
            Chapter3_callVoid(ctx, &cache.blendmodeExtSepalpha, ext, 4);
            ripplesDrawRing(ctx, xx, yy, radius, RValue_toReal(Instance_getSelfVar(ripple, cache.radmax)), thickness,
                RValue_toReal(Instance_getSelfVar(ripple, cache.yratio)),
                RValue_toInt32(Instance_getSelfVar(ripple, cache.banding)),
                RValue_toBool(Instance_getSelfVar(ripple, cache.fading)), renderer->drawColor);
            ripplesSetBlend(ctx, bm_normal);
            if (NativeScript_compareReals(RValue_toReal(Instance_getSelfVar(ripple, cache.life)), 0, epsilon) == 0)
                deleteCount++;
        }
    }

    Chapter3_callVoid(ctx, &cache.surfaceResetTarget, nullptr, 0);
    for (int32_t i = 0; i < deleteCount; ++i) {
        RValue args[] = {Instance_getSelfVar(self, cache.ripples), RValue_makeInt32(0), RValue_makeInt32(1)};
        Chapter3_callVoid(ctx, &cache.arrayDelete, args, 3);
    }

    RValue blend = Instance_getSelfVar(self, cache.blend);
    Chapter3_callVoid(ctx, &cache.blendmode, &blend, 1);
    RValue drawArgs[] = {
        Instance_getSelfVar(self, cache.surfRipples), RValue_makeReal(cx), RValue_makeReal(cy),
        RValue_makeReal(self->imageXscale), RValue_makeReal(self->imageYscale), RValue_makeReal(self->imageAngle),
        RValue_makeReal(self->imageBlend), RValue_makeReal(self->imageAlpha),
    };
    Chapter3_callVoid(ctx, &cache.drawSurfaceExt, drawArgs, 8);
    ripplesSetBlend(ctx, bm_normal);
    return true;
}

void NativeChapter5Ripples_register(VMContext* ctx) {
    if (!Chapter5_isGame(ctx)) return;
    if (!Chapter3_bindBuiltin(ctx, &cache.max, "max") ||
        !Chapter3_bindBuiltin(ctx, &cache.lerp, "lerp") ||
        !Chapter3_bindBuiltin(ctx, &cache.animcurveEvaluate, "animcurve_channel_evaluate") ||
        !Chapter3_bindBuiltin(ctx, &cache.surfaceExists, "surface_exists") ||
        !Chapter3_bindBuiltin(ctx, &cache.surfaceCreate, "surface_create") ||
        !Chapter3_bindBuiltin(ctx, &cache.surfaceSetTarget, "surface_set_target") ||
        !Chapter3_bindBuiltin(ctx, &cache.surfaceResetTarget, "surface_reset_target") ||
        !Chapter3_bindBuiltin(ctx, &cache.drawClearAlpha, "draw_clear_alpha") ||
        !Chapter3_bindBuiltin(ctx, &cache.drawSetColour, "draw_set_colour") ||
        !Chapter3_bindBuiltin(ctx, &cache.blendmode, "gpu_set_blendmode") ||
        !Chapter3_bindBuiltin(ctx, &cache.blendmodeExtSepalpha, "gpu_set_blendmode_ext_sepalpha") ||
        !Chapter3_bindBuiltin(ctx, &cache.arrayDelete, "array_delete") ||
        !Chapter3_bindBuiltin(ctx, &cache.drawSurfaceExt, "draw_surface_ext") ||
        !Chapter3_bindBuiltin(ctx, &cache.colorWriteEnable, "gpu_set_colorwriteenable")) return;
    cache.approach = (NativeCallBinding)NATIVE_CALL_BINDING_INIT;
    if (!NativeScript_canCall(ctx, &cache.approach, "gml_Script_scr_approach")) return;
    cache.rippleShader = -1;
    for (uint32_t i = 0; i < ctx->dataWin->shdr.count; ++i) {
        const Shader* shader = &ctx->dataWin->shdr.shaders[i];
        if (shader->present && shader->name != nullptr && strcmp(shader->name, "shd_ripple") == 0) {
            cache.rippleShader = (int32_t)i;
            break;
        }
    }

#define SELF_VAR(field, name) cache.field = NativeScript_getSelfVarID(ctx, name);
    SELF_VAR(surfRipples, "surf_ripples") SELF_VAR(ripples, "ripples") SELF_VAR(curves, "curves") SELF_VAR(blend, "blend")
    SELF_VAR(life, "life") SELF_VAR(lifemax, "lifemax") SELF_VAR(x, "x") SELF_VAR(y, "y") SELF_VAR(hsp, "hsp")
    SELF_VAR(vsp, "vsp") SELF_VAR(fric, "fric") SELF_VAR(curve, "curve") SELF_VAR(rad, "rad")
    SELF_VAR(radstart, "radstart") SELF_VAR(radmax, "radmax") SELF_VAR(thickness, "thickness")
    SELF_VAR(yratio, "yratio") SELF_VAR(col, "col") SELF_VAR(banding, "banding") SELF_VAR(fading, "fading")
#undef SELF_VAR

    VM_registerNativeScript(ctx, "gml_Object_obj_ripples_Draw_0", ripplesDraw);
}
