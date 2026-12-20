#include "nativeScripts/native_runtime.h"
#include "nativeScripts/native_scripts.h"

#include "instance.h"
#include "renderer.h"
#include "runner.h"
#include "stb_ds.h"
#include "vm_builtins.h"

#include <math.h>
#include <string.h>

#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

#define WORD_VARS(X) \
    X(init) X(rawspeed) X(mouthx) X(creator) X(mouthy) X(offset) X(type) \
    X(tracked) X(truey) X(targetx) X(targety) X(fauxdirection) X(sinesize) X(sinesign) \
    X(scale) X(xx) X(yy) X(bulletletter)

static struct {
#define DECLARE_ID(name) int32_t name;
    WORD_VARS(DECLARE_ID)
#undef DECLARE_ID
    int32_t chemgFont, lastFont, fontMap;
    BuiltinFunc mapFindValue, drawText;
} cache;

#define WORD_GET(inst, name) Instance_getSelfVar((inst), cache.name)
#define WORD_REAL(inst, name) RValue_toReal(WORD_GET(inst, name))
#define WORD_SET(inst, name, value) Instance_setSelfVar((inst), cache.name, RValue_makeReal((GMLReal)(value)))
#define WORD_CMP(a, b) NativeScript_compareReals((a), (b), epsilon)

static GMLReal wordDirection(GMLReal x1, GMLReal y1, GMLReal x2, GMLReal y2) {
    GMLReal x = x2 - x1, y = y2 - y1;
    if (x == 0) {
        if (y > 0) return 270;
        if (y < 0) return 90;
        return 0;
    }
    GMLReal angle = 180.0 * GMLReal_atan2(y, x) / M_PI;
    angle = GMLReal_bankersRound(angle * 1000000.0) / 1000000.0;
    return angle <= 0 ? -angle : 360 - angle;
}

static bool spamtonWordBulletStep(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    GMLReal epsilon = ctx->runner->mathEpsilon;
    NativeChapter2_regularBulletStep(ctx, outResult);
    if (WORD_CMP(WORD_REAL(self, init), 0) == 0) {
        WORD_SET(self, rawspeed, self->speed);
        WORD_SET(self, init, 1);
    }
    GMLReal mouthX = WORD_REAL(self, mouthx);
    int32_t creator = RValue_toInt32(WORD_GET(self, creator));
    Instance* owner = creator > 0 ? VM_findInstanceByTarget(ctx, creator) : nullptr;
    if (WORD_CMP(self->x, mouthX - 16) >= 0 && owner != nullptr && owner->active) {
        WORD_SET(self, offset, ((GMLReal)owner->y + WORD_REAL(owner, mouthy)) - 4 - self->ystart);
    } else if (WORD_CMP(self->x, mouthX - 16) < 0) {
        GMLReal offset = WORD_REAL(self, offset);
        if (WORD_CMP(offset, 0) > 0) offset = GMLReal_fmax(offset - 3, 0);
        else if (WORD_CMP(offset, 0) < 0) offset = GMLReal_fmin(offset + 3, 0);
        WORD_SET(self, offset, offset);
    }
    if (WORD_CMP(WORD_REAL(self, type), 1) == 0 && WORD_CMP(self->x, mouthX) < 0) {
        VMBuiltins_setVariable(ctx, self, BUILTIN_VAR_SPEED, nullptr, RValue_makeReal(0), -1);
        GMLReal direction = WORD_REAL(self, fauxdirection);
        if (!RValue_toBool(WORD_GET(self, tracked))) {
            GMLReal target = wordDirection(self->x, WORD_REAL(self, truey),
                WORD_REAL(self, targetx), WORD_REAL(self, targety));
            GMLReal diff = GMLReal_fmod(GMLReal_fmod(direction - target, 360) + 540, 360) - 180;
            if (WORD_CMP(GMLReal_fabs(diff), 10) > 0) {
                direction -= (diff < 0 ? -1 : diff > 0 ? 1 : 0) * 10;
            } else {
                Instance_setSelfVar(self, cache.tracked, RValue_makeBool(true));
                direction = target;
            }
            WORD_SET(self, fauxdirection, direction);
        }
        GMLReal angle = direction * (M_PI / 180.0);
        GMLReal xdir = 5 * GMLReal_cos(angle);
        GMLReal ydir = -5 * GMLReal_sin(angle);
        if (GMLReal_fabs(xdir) < (GMLReal)1e-4) xdir = 0;
        if (GMLReal_fabs(ydir) < (GMLReal)1e-4) ydir = 0;
        GMLReal factor = GMLReal_fabs(5 / xdir);
        VMBuiltins_setVariable(ctx, self, BUILTIN_VAR_X, nullptr,
            RValue_makeReal((GMLReal)self->x + xdir * factor), -1);
        WORD_SET(self, truey, WORD_REAL(self, truey) + ydir * factor);
    }
    GMLReal divisor = WORD_CMP(self->x, mouthX - 16) > 0 ? 12 :
        GMLReal_fmin(GMLReal_fmax(WORD_REAL(self, sinesize), 10), 20);
    GMLReal y = WORD_REAL(self, truey) +
        GMLReal_cos((GMLReal)self->x / divisor) * 10 * WORD_REAL(self, sinesign) +
        WORD_REAL(self, offset);
    VMBuiltins_setVariable(ctx, self, BUILTIN_VAR_Y, nullptr, RValue_makeReal(y), -1);
    if (WORD_CMP(WORD_REAL(self, type), 0) == 0 || WORD_CMP(self->x, mouthX) >= 0) {
        GMLReal speed = self->speed;
        if (WORD_CMP(speed, 5) > 0) speed = GMLReal_fmax(speed - (GMLReal)0.25, 5);
        else if (WORD_CMP(speed, 5) < 0) speed = GMLReal_fmin(speed + (GMLReal)0.25, 5);
        VMBuiltins_setVariable(ctx, self, BUILTIN_VAR_SPEED, nullptr, RValue_makeReal(speed), -1);
    }
    *outResult = RValue_makeUndefined();
    return true;
}

static bool spamtonWordBulletDraw(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    Runner* runner = ctx->runner;
    Renderer* renderer = runner->renderer;
    if (renderer == nullptr) return false;
    GMLReal epsilon = runner->mathEpsilon;
    GMLReal origin = RValue_toReal(VMBuiltins_getVariable(ctx, self, BUILTIN_VAR_SPRITE_XOFFSET, nullptr, -1));
    if (WORD_CMP((GMLReal)self->x - origin, WORD_REAL(self, mouthx)) < 0) {
        Instance* global = ctx->globalScopeInstance;
        renderer->drawColor = 0;
        Instance_setSelfVar(global, cache.chemgFont, RValue_makeString("main"));
        RValue last = Instance_getSelfVar(global, cache.lastFont);
        if (last.type != RVALUE_STRING || last.string == nullptr || strcmp(last.string, "main") != 0)
            Instance_setSelfVar(global, cache.lastFont, RValue_makeString("main"));
        RValue fontArgs[] = { Instance_getSelfVar(global, cache.fontMap), RValue_makeString("main") };
        RValue font = cache.mapFindValue(ctx, fontArgs, 2);
        renderer->drawFont = RValue_toInt32(font);
        RValue_free(&font);
        GMLReal scale = WORD_REAL(self, scale);
        if (WORD_CMP(scale, 3) < 0) {
            scale += (GMLReal)0.025;
            WORD_SET(self, scale, scale);
        }
        VMBuiltins_setVariable(ctx, self, BUILTIN_VAR_IMAGE_XSCALE, nullptr,
            RValue_makeReal(scale * (GMLReal)0.5), -1);
        VMBuiltins_setVariable(ctx, self, BUILTIN_VAR_IMAGE_YSCALE, nullptr,
            RValue_makeReal(scale * (GMLReal)0.8), -1);
        GMLReal x = (GMLReal)self->x - 3 * scale;
        GMLReal y = (GMLReal)self->y - 9 * scale;
        WORD_SET(self, xx, x);
        WORD_SET(self, yy, y);
        RValue args[] = { RValue_makeReal(x + scale), RValue_makeReal(y), WORD_GET(self, bulletletter),
            RValue_makeReal(scale), RValue_makeReal(scale), RValue_makeReal(0) };
        RValue result = cache.drawText(ctx, args, 6);
        RValue_free(&result);
        args[0] = RValue_makeReal(x);
        args[1] = RValue_makeReal(y + scale);
        result = cache.drawText(ctx, args, 6);
        RValue_free(&result);
        args[0] = RValue_makeReal(x - scale);
        args[1] = RValue_makeReal(y);
        result = cache.drawText(ctx, args, 6);
        RValue_free(&result);
        args[0] = RValue_makeReal(x);
        args[1] = RValue_makeReal(y - scale);
        result = cache.drawText(ctx, args, 6);
        RValue_free(&result);
        renderer->drawColor = 0xFFFFFF;
        args[1] = RValue_makeReal(y);
        result = cache.drawText(ctx, args, 6);
        RValue_free(&result);
    }
    *outResult = RValue_makeUndefined();
    return true;
}

void NativeChapter2SpamtonWordBullet_register(VMContext* ctx) {
    int32_t object = -1;
    for (uint32_t i = 0; i < ctx->dataWin->objt.count; ++i) {
        const GameObject* candidate = &ctx->dataWin->objt.objects[i];
        if (candidate->present && strcmp(candidate->name, "obj_spamton_wordbullet") == 0) {
            object = (int32_t)i;
            break;
        }
    }
    if (object < 0) return;
    int32_t parent = ctx->dataWin->objt.objects[object].parentId;
    if ((uint32_t)parent >= ctx->dataWin->objt.count ||
        strcmp(ctx->dataWin->objt.objects[parent].name, "obj_regularbullet") != 0) return;
    ptrdiff_t code = shgeti(ctx->codeIndexByName, "gml_Object_obj_regularbullet_Step_0");
    if (code < 0 || ctx->nativeScriptsByCodeIndex[ctx->codeIndexByName[code].value] !=
        NativeChapter2_regularBulletStep) return;
#define RESOLVE_SELF(name) cache.name = NativeScript_getSelfVarID(ctx, #name);
    WORD_VARS(RESOLVE_SELF)
#undef RESOLVE_SELF
    VM_registerNativeScript(ctx, "gml_Object_obj_spamton_wordbullet_Step_0", spamtonWordBulletStep);
    cache.chemgFont = NativeScript_getGlobalVarID(ctx, "chemg_font");
    cache.lastFont = NativeScript_getGlobalVarID(ctx, "chemg_last_get_font");
    cache.fontMap = NativeScript_getGlobalVarID(ctx, "font_map");
    cache.mapFindValue = VM_findBuiltin(ctx, "ds_map_find_value");
    cache.drawText = VM_findBuiltin(ctx, "draw_text_transformed");
    if (cache.mapFindValue != nullptr && cache.drawText != nullptr)
        VM_registerNativeScript(ctx, "gml_Object_obj_spamton_wordbullet_Draw_0", spamtonWordBulletDraw);
}
