#include "nativeScripts/native_runtime.h"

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

#define WORD_VARS(X) \
    X(init) X(queenword) X(angry) X(gray) X(timer) X(wordchoice) X(idealxscale) \
    X(idealyscale) X(scaleupx) X(dramatimer_x) X(dramatimer_y) X(active) \
    X(angrycon) X(buffering) X(scale) X(laugh) X(laughpause) X(first) X(buffer)

static struct {
#define FIELD(name) int32_t name;
    WORD_VARS(FIELD)
#undef FIELD
    int32_t heart, growtangle, avatars, wordbullet, bufferController, lang, turntimer;
    NativeCallBinding font;
    BuiltinFunc drawText;
} cache;

#define GET(inst, name) Instance_getSelfVar((inst), cache.name)
#define REAL(inst, name) RValue_toReal(GET(inst, name))
#define SET(inst, name, value) Instance_setSelfVar((inst), cache.name, RValue_makeReal((GMLReal)(value)))
#define CMP(a, b) NativeScript_compareReals((a), (b), epsilon)

static bool bufferActive(VMContext* ctx) {
    Instance* controller = VM_findInstanceByTarget(ctx, cache.bufferController);
    return controller != nullptr &&
        NativeScript_compareReals(REAL(controller, buffering), 1, ctx->runner->mathEpsilon) == 0;
}

static bool explodingHeadDraw(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    GMLReal epsilon = ctx->runner->mathEpsilon;
    bool buffering = bufferActive(ctx);
    if (!buffering && CMP(REAL(self, scale), 1) < 0) return false;
    if (buffering) {
        Instance_setSelfVar(self, cache.buffering, RValue_makeBool(true));
        self->imageBlend = 0x808080;
        if (ctx->runner->renderer != nullptr) Renderer_drawSelf(ctx->runner->renderer, self);
    } else {
        if (RValue_toBool(GET(self, buffering))) {
            Instance_setSelfVar(self, cache.buffering, RValue_makeBool(false));
            self->imageBlend = 0xFFFFFF;
        }
        if (CMP(REAL(self, timer), 0) > 0 && ctx->runner->renderer != nullptr)
            Renderer_drawSelf(ctx->runner->renderer, self);
    }
    *outResult = RValue_makeUndefined();
    return true;
}

static bool explodingHeadStep(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    GMLReal epsilon = ctx->runner->mathEpsilon;
    GMLReal timer = REAL(self, timer);
    if (CMP(RValue_toReal(Instance_getSelfVar(ctx->globalScopeInstance, cache.turntimer)), 2) < 0 ||
        (RValue_toBool(GET(self, laugh)) && bufferActive(ctx)) ||
        CMP(REAL(self, laughpause), 1) == 0 || CMP(timer, 20) == 0)
        return false;
    GMLReal next = timer - 1;
    if (CMP(REAL(self, first), 1) == 0) next -= 1;
    if (CMP(next, 0) == 0 ||
        (CMP(next, 8) == 0 && RValue_toBool(GET(self, buffer)) &&
         VM_findInstanceByTarget(ctx, cache.bufferController) == nullptr))
        return false;
    SET(self, timer, timer - 1);
    if (CMP(REAL(self, first), 1) == 0) SET(self, timer, next);
    *outResult = RValue_makeUndefined();
    return true;
}

static void drawWord(VMContext* ctx, Instance* self, GMLReal x, GMLReal y, GMLReal sx, GMLReal sy) {
    RValue args[] = { RValue_makeReal(x), RValue_makeReal(y), GET(self, wordchoice),
        RValue_makeReal(sx), RValue_makeReal(sy), RValue_makeReal(self->imageAngle) };
    RValue result = cache.drawText(ctx, args, 6);
    RValue_free(&result);
}

static bool wordBulletDraw(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    Runner* runner = ctx->runner;
    Renderer* renderer = runner->renderer;
    if (renderer == nullptr) return false;
    GMLReal epsilon = runner->mathEpsilon;
    if (CMP(REAL(self, init), 0) == 0 && RValue_toBool(GET(self, angry)) &&
        CMP(REAL(self, queenword), 0) == 0)
        return false;

    GMLCamera* camera = Runner_getCameraForView(runner, 0);
    GMLReal cameraY = camera != nullptr ? camera->viewY : -1;
    Instance* heart = VM_findInstanceByTarget(ctx, cache.heart);
    if (heart != nullptr) {
        if (CMP(self->y, cameraY + 290) < 0)
            VMBuiltins_setVariable(ctx, self, BUILTIN_VAR_DEPTH, nullptr, RValue_makeReal(heart->depth - 1), -1);
        if (CMP(self->y, cameraY + 290) > 0)
            VMBuiltins_setVariable(ctx, self, BUILTIN_VAR_DEPTH, nullptr, RValue_makeReal((GMLReal)heart->depth + 100.5), -1);
    }
    if (CMP(REAL(self, init), 0) == 0) {
        SET(self, init, 1);
        if (CMP(REAL(self, queenword), 1) == 0) SET(self, idealxscale, 2);
    }
    RValue arg = RValue_makeString("main");
    RValue result = NativeScript_call(ctx, &cache.font, "gml_Script_scr_84_set_draw_font", &arg, 1);
    RValue_free(&result);
    Instance* grow = VM_findInstanceByTarget(ctx, cache.growtangle);
    if (CMP(REAL(self, queenword), 0) == 0) {
        renderer->drawColor = 0xFFFFFF;
        if (RValue_toBool(GET(self, angry))) renderer->drawColor = 0x0000FF;
        if (RValue_toBool(GET(self, gray))) renderer->drawColor = 0x808080;
        GMLReal timer = REAL(self, timer);
        if (CMP(timer, 5) > 0 && CMP(timer, 11) <= 0)
            SET(self, scaleupx, REAL(self, idealxscale) * ((timer - 5) / 6));
        if (CMP(REAL(self, angry), 1) == 0 || (grow != nullptr && CMP(self->x, grow->x) < 0))
            Instance_setSelfVar(self, cache.scaleupx, GET(self, idealxscale));
        GMLReal sx = REAL(self, scaleupx);
        GMLReal sy = REAL(self, idealyscale);
        drawWord(ctx, self, self->x, self->y, sx, sy);
        RValue lang = Instance_getSelfVar(ctx->globalScopeInstance, cache.lang);
        if (lang.type == RVALUE_STRING && lang.string != nullptr && strcmp(lang.string, "ja") == 0)
            drawWord(ctx, self, (GMLReal)self->x + 1, self->y, sx, sy);
        timer += 1;
        SET(self, timer, timer);
        if (CMP(timer, 90) >= 0) Runner_destroyInstance(runner, self, true);
    }
    if (RValue_toBool(GET(self, queenword))) {
        renderer->drawColor = 0x0000FF;
        renderer->drawAlpha = self->imageAlpha;
        bool reached = grow != nullptr && CMP(self->x, (GMLReal)grow->x - 30) <= 0;
        if (reached) {
            SET(self, dramatimer_x, REAL(self, dramatimer_x) - 2);
            SET(self, dramatimer_y, REAL(self, dramatimer_y) - 1);
        }
        drawWord(ctx, self, (GMLReal)self->x + REAL(self, dramatimer_x),
            (GMLReal)self->y + REAL(self, dramatimer_y), REAL(self, idealxscale), REAL(self, idealyscale));
        renderer->drawAlpha = 1;
        if (reached) {
            SET(self, active, 0);
            VMBuiltins_setVariable(ctx, self, BUILTIN_VAR_HSPEED, nullptr, RValue_makeReal(0), -1);
            self->imageAlpha = (float)((GMLReal)self->imageAlpha - (GMLReal)0.05);
            SET(self, idealxscale, REAL(self, idealxscale) + (GMLReal)0.1);
            SET(self, idealyscale, REAL(self, idealyscale) + (GMLReal)0.1);
            if (CMP(self->imageAlpha, 0) <= 0) {
                int32_t base = Runner_pushInstancesForTarget(runner, cache.avatars);
                int32_t end = (int32_t)arrlen(runner->instanceSnapshots);
                for (int32_t i = base; i < end; ++i)
                    if (runner->instanceSnapshots[i]->active) SET(runner->instanceSnapshots[i], angrycon, 2);
                Runner_popInstanceSnapshot(runner, base);
                base = Runner_pushInstancesForTarget(runner, cache.wordbullet);
                end = (int32_t)arrlen(runner->instanceSnapshots);
                for (int32_t i = base; i < end; ++i)
                    if (runner->instanceSnapshots[i]->active)
                        Runner_destroyInstance(runner, runner->instanceSnapshots[i], true);
                Runner_popInstanceSnapshot(runner, base);
            }
        }
    }
    *outResult = RValue_makeUndefined();
    return true;
}

void NativeChapter2QueenWordDraw_register(VMContext* ctx) {
    cache.heart = cache.growtangle = cache.avatars = cache.wordbullet = cache.bufferController = -1;
    for (uint32_t i = 0; i < ctx->dataWin->objt.count; ++i) {
        const GameObject* object = &ctx->dataWin->objt.objects[i];
        if (!object->present) continue;
        if (strcmp(object->name, "obj_heart") == 0) cache.heart = (int32_t)i;
        else if (strcmp(object->name, "obj_growtangle") == 0) cache.growtangle = (int32_t)i;
        else if (strcmp(object->name, "obj_socialmedia_avatar") == 0) cache.avatars = (int32_t)i;
        else if (strcmp(object->name, "obj_wordbullet") == 0) cache.wordbullet = (int32_t)i;
        else if (strcmp(object->name, "obj_queen_buffercontroller") == 0) cache.bufferController = (int32_t)i;
    }
    if (cache.heart < 0 || cache.growtangle < 0 || cache.avatars < 0 ||
        cache.wordbullet < 0 || cache.bufferController < 0) return;
#define RESOLVE(name) cache.name = NativeScript_getSelfVarID(ctx, #name);
    WORD_VARS(RESOLVE)
#undef RESOLVE
    cache.lang = NativeScript_getGlobalVarID(ctx, "lang");
    cache.turntimer = NativeScript_getGlobalVarID(ctx, "turntimer");
    cache.drawText = VM_findBuiltin(ctx, "draw_text_transformed");
    if (cache.drawText == nullptr || !NativeScript_canCall(ctx, &cache.font, "gml_Script_scr_84_set_draw_font")) return;
    VM_registerNativeScript(ctx, "gml_Object_obj_wordbullet_Draw_0", wordBulletDraw);
    VM_registerNativeScript(ctx, "gml_Object_obj_queen_explodinghead_Draw_0", explodingHeadDraw);
    VM_registerNativeScript(ctx, "gml_Object_obj_queen_explodinghead_Step_0", explodingHeadStep);
}
