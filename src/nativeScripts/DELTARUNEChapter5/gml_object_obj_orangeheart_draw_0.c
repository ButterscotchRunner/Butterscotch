#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

#include "chapter5_native_common.h"

#define ORANGE_LANDED ((GMLReal)-3.141592653589793)
#define ORANGE_CONTROLLER_CAP 8

static struct {
    int32_t controllerObject, afterimageObject, wordManagerObject;
    int32_t shadowSprite, chargeSprite, whiteSprite, outlineSprite, dashSprite, pixelSprite;
    int32_t siner, hitstop, prevCoord, heightVal, heightFrames, height, drawAfterimages, dashstate;
    int32_t chargetimer, shakeheart, chargecon, glowtimer;
    int32_t camBase, camAdditional, camSpeed, camX, scrolling, spotlight, doLines, scaleFactor;
    int32_t orangeheartControlled, time;
    Chapter3Builtin drawSpriteExt, drawSpritePartExt, fog, mergeColor, choose, clamp, variableExists;
    NativeCallBinding getBox;
} cache;

static const int32_t orangeControlledObjects[] = {478, 972, 1176, 217, 1240, 1571, 364, 1015, 601, 265, 711};

static RValue orangeAdd(RValue a, RValue b) {
    if (a.type == RVALUE_INT32 && b.type == RVALUE_INT32) return RValue_makeInt32(a.int32 + b.int32);
    return RValue_makeReal(RValue_toReal(a) + RValue_toReal(b));
}

static RValue orangeDecrement(RValue a) {
    if (a.type == RVALUE_INT32) return RValue_makeInt32(a.int32 - 1);
    return RValue_makeReal(RValue_toReal(a) - 1);
}

static GMLReal orangeSign(GMLReal value) {
    return value > 0 ? 1 : 0 > value ? -1 : 0;
}

static void orangeSprite(VMContext* ctx, int32_t sprite, RValue subimg, GMLReal x, GMLReal y,
    GMLReal xscale, GMLReal yscale, GMLReal angle, RValue color, GMLReal alpha) {
    RValue args[] = {RValue_makeReal(sprite), subimg, RValue_makeReal(x), RValue_makeReal(y),
        RValue_makeReal(xscale), RValue_makeReal(yscale), RValue_makeReal(angle), color, RValue_makeReal(alpha)};
    Chapter3_callVoid(ctx, &cache.drawSpriteExt, args, 9);
}

static void orangeSpritePart(VMContext* ctx, GMLReal width, GMLReal x, GMLReal y, GMLReal xscale,
    GMLReal yscale, RValue color) {
    RValue args[] = {RValue_makeReal(cache.outlineSprite), RValue_makeReal(1), RValue_makeReal(0), RValue_makeReal(0),
        RValue_makeReal(width), RValue_makeReal(20), RValue_makeReal(x), RValue_makeReal(y),
        RValue_makeReal(xscale), RValue_makeReal(yscale), color, RValue_makeReal(1)};
    Chapter3_callVoid(ctx, &cache.drawSpritePartExt, args, 12);
}

static void orangeFog(VMContext* ctx, bool enabled, uint32_t color) {
    RValue args[] = {RValue_makeBool(enabled), RValue_makeReal(color), RValue_makeReal(0), RValue_makeReal(0)};
    Chapter3_callVoid(ctx, &cache.fog, args, 4);
}

static RValue orangeMerge(VMContext* ctx, uint32_t a, uint32_t b, GMLReal amount) {
    RValue args[] = {RValue_makeReal(a), RValue_makeReal(b), RValue_makeReal(amount)};
    return Chapter3_call(ctx, &cache.mergeColor, args, 3);
}

static GMLReal orangeChoose(VMContext* ctx) {
    RValue args[] = {RValue_makeInt32(-1), RValue_makeInt32(0), RValue_makeInt32(1)};
    return Chapter3_callReal(ctx, &cache.choose, args, 3);
}

static GMLReal orangeApproach(GMLReal value, GMLReal target, GMLReal amount, GMLReal epsilon) {
    if (NativeScript_compareReals(value, target, epsilon) < 0) {
        value += amount;
        if (NativeScript_compareReals(value, target, epsilon) > 0) return target;
    } else {
        value -= amount;
        if (NativeScript_compareReals(value, target, epsilon) < 0) return target;
    }
    return value;
}

static GMLReal orangeDegToRad(GMLReal degrees) {
    return (GMLReal)((double)degrees * (M_PI / 180.0));
}

static bool orangeheartDraw(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    if (self == nullptr) return false;
    GMLReal epsilon = ctx->runner->mathEpsilon;
    Instance* first = Chapter5_firstInstance(ctx, cache.controllerObject);
    if (first == nullptr) return false;
    Instance* controllers[ORANGE_CONTROLLER_CAP];
    int32_t controllerCount = Chapter5_withCollect(ctx, cache.controllerObject, controllers, ORANGE_CONTROLLER_CAP);
    if (controllerCount <= 0) return false;

    GMLReal heightVal = RValue_toReal(Instance_getSelfVar(self, cache.heightVal));
    bool flying = NativeScript_compareReals(heightVal, ORANGE_LANDED, epsilon) != 0;
    if (flying) {
        heightVal = orangeApproach(heightVal, (GMLReal)M_PI,
            (GMLReal)M_PI / RValue_toReal(Instance_getSelfVar(self, cache.heightFrames)), epsilon);
        if (NativeScript_compareReals(heightVal, (GMLReal)M_PI, epsilon) == 0) return false;
    }
    *outResult = RValue_makeUndefined();

    Instance_setSelfVar(self, cache.siner, Chapter3_increment(Instance_getSelfVar(self, cache.siner)));
    GMLReal camspeed = 0;
    for (int32_t i = 0; i < controllerCount; ++i) {
        GMLReal speed = RValue_toReal(Instance_getSelfVar(controllers[i], cache.camBase)) * (GMLReal)0.25 +
            RValue_toReal(Instance_getSelfVar(controllers[i], cache.camAdditional)) * 2;
        camspeed = speed < 0 ? speed : 0;
    }

    if (!RValue_toBool(Instance_getSelfVar(self, cache.hitstop))) {
        void* owner = ctx->currentArrayOwner;
        ctx->currentArrayOwner = (void*)(intptr_t)self->instanceId;
        RValue* slot = IntRValueHashMap_getOrInsertUndefined(&self->selfVars, cache.prevCoord);
        for (int32_t a = 9; a > 0; --a) {
            GMLArray* coords = slot->type == RVALUE_ARRAY ? slot->array : nullptr;
            RValue previous = GMLArray_get(coords, a - 1);
            GMLArray* pair = previous.type == RVALUE_ARRAY ? previous.array : nullptr;
            GMLArray* created = GMLArray_create(ctx->dataWin, 2);
            GMLArray_set(created, 0, orangeAdd(GMLArray_get(pair, 0), RValue_makeReal(camspeed)));
            GMLArray_set(created, 1, GMLArray_get(pair, 1));
            RValue value = RValue_makeArray(created);
            VM_setArrayElement(ctx, slot, a, value);
            RValue_free(&value);
        }
        GMLArray* created = GMLArray_create(ctx->dataWin, 2);
        GMLArray_set(created, 0, RValue_makeReal((GMLReal)self->x + camspeed));
        GMLArray_set(created, 1, RValue_makeReal((GMLReal)self->y - RValue_toReal(Instance_getSelfVar(self, cache.height))));
        RValue value = RValue_makeArray(created);
        VM_setArrayElement(ctx, slot, 0, value);
        RValue_free(&value);
        ctx->currentArrayOwner = owner;
    }

    if (flying) Instance_setSelfVar(self, cache.heightVal, RValue_makeReal(heightVal));
    heightVal = RValue_toReal(Instance_getSelfVar(self, cache.heightVal));
    GMLReal height = GMLReal_sin(heightVal) * 105;
    Instance_setSelfVar(self, cache.height, RValue_makeReal(height));

    GMLReal x = self->x, y = self->y;
    GMLReal xscale = self->imageXscale, yscale = self->imageYscale;
    RValue blend = RValue_makeReal(self->imageBlend);
    RValue white = RValue_makeReal(0xFFFFFF);
    RValue subimg = RValue_makeReal(self->imageIndex);
    // fuckers stole my floats cant have shit in detroit
    if (NativeScript_compareReals(height, 0, epsilon) > 0) {
        orangeSprite(ctx, cache.shadowSprite, RValue_makeReal(0), x + 10, y + 10,
            3 - GMLReal_sin(heightVal) * 1, (GMLReal)1.5 - GMLReal_sin(heightVal) * (GMLReal)0.5, 0,
            RValue_makeReal(0x203359), 1);
    }

    if (RValue_toBool(Instance_getSelfVar(self, cache.drawAfterimages))) {
        RValue coordsValue = Instance_getSelfVar(self, cache.prevCoord);
        GMLArray* coords = coordsValue.type == RVALUE_ARRAY ? coordsValue.array : nullptr;
        for (int32_t a = 9; a >= 0; --a) {
            RValue entry = GMLArray_get(coords, a);
            GMLArray* pair = entry.type == RVALUE_ARRAY ? entry.array : nullptr;
            GMLReal px = RValue_toReal(GMLArray_get(pair, 0));
            if (a > 0) {
                RValue nextEntry = GMLArray_get(coords, a - 1);
                GMLArray* next = nextEntry.type == RVALUE_ARRAY ? nextEntry.array : nullptr;
                GMLReal delta = GMLReal_fabs(px - RValue_toReal(GMLArray_get(next, 0)));
                if (NativeScript_compareReals(delta, 1, epsilon) < 0) continue;
            }
            orangeSprite(ctx, self->spriteIndex, subimg, px, RValue_toReal(GMLArray_get(pair, 1)), xscale, yscale,
                self->imageAngle, blend, (GMLReal)0.55 - a * (GMLReal)0.05);
        }
    }

    GMLReal dashstate = RValue_toReal(Instance_getSelfVar(self, cache.dashstate));
    GMLReal chargetimer = RValue_toReal(Instance_getSelfVar(self, cache.chargetimer));
    if (NativeScript_compareReals(dashstate, 1, epsilon) == 0 && NativeScript_compareReals(chargetimer, 16, epsilon) < 0) {
        GMLReal charge = GMLReal_fmod(chargetimer * 2, 35);
        for (int32_t i = 0; i < 4; ++i) {
            GMLReal alpha = chargetimer / 10 - (GMLReal)0.2;
            GMLReal rotation = orangeDegToRad(i * 90 + charge * 5);
            GMLReal xx = GMLReal_sin(rotation) * (35 - charge);
            GMLReal yy = GMLReal_cos(rotation) * (35 - charge);
            GMLReal scale = 4 - (charge * 2) / 35;
            orangeSprite(ctx, cache.chargeSprite, RValue_makeReal(0), (x + 9) - xx, ((y + 10) - yy) - height,
                scale, scale, 0, white, (GMLReal)0.25 + alpha * (GMLReal)0.75);
        }
    }

    RValue shake = Instance_getSelfVar(self, cache.shakeheart);
    if (RValue_toBool(shake)) Instance_setSelfVar(self, cache.shakeheart, orangeDecrement(shake));
    GMLReal shakeSign = orangeSign(RValue_toReal(Instance_getSelfVar(self, cache.shakeheart)));
    Instance* controller = controllers[controllerCount - 1];
    GMLReal chs = orangeChoose(ctx);
    GMLReal chs2 = orangeChoose(ctx);
    GMLReal chargecon = RValue_toReal(Instance_getSelfVar(self, cache.chargecon));
    GMLReal alpha = self->imageAlpha;

    if (self->spriteIndex == cache.whiteSprite) {
        orangeSprite(ctx, cache.outlineSprite, RValue_makeReal(0), ((x - 10) + chs * shakeSign) + 10,
            (((y - 10) + chs2 * shakeSign) + 10) - height, xscale, yscale, 0, blend, alpha);
        RValue glow = orangeMerge(ctx, 0x00FFFF, 0x40A0FF, 0.5);
        if (NativeScript_compareReals(chargecon, 5, epsilon) != 0) {
            GMLReal additional = RValue_toReal(Instance_getSelfVar(controller, cache.camAdditional));
            if (NativeScript_compareReals(additional, 0, epsilon) < 0) {
                GMLReal width = GMLReal_fabs(additional * (GMLReal)1.11);
                orangeSpritePart(ctx, 20 < width ? 20 : width, x, y - height, xscale, yscale, glow);
            } else if (NativeScript_compareReals(additional, 0, epsilon) > 0) {
                GMLReal width = GMLReal_fabs(chargetimer * (GMLReal)1.25);
                orangeSpritePart(ctx, 20 < width ? 20 : width, x, y - height, xscale, yscale, glow);
            }
        } else {
            orangeSpritePart(ctx, GMLReal_cos(heightVal * (GMLReal)0.5) * 20, x, y - height, xscale, yscale, glow);
        }
    }

    if (!RValue_toBool(Instance_getSelfVar(first, cache.scrolling))) {
        orangeSprite(ctx, self->spriteIndex, subimg, (x + chs * shakeSign) + 10, ((y + chs2 * shakeSign) + 10) - height,
            xscale, yscale, 0, blend, alpha);
    } else {
        orangeSprite(ctx, self->spriteIndex, subimg, x + chs * shakeSign, (y + chs2 * shakeSign) - height,
            xscale, yscale, 0, blend, alpha);
    }

    if (NativeScript_compareReals(dashstate, 1, epsilon) == 0 && NativeScript_compareReals(chargetimer, 16, epsilon) == 0) {
        GMLReal glowTimer = RValue_toReal(Instance_getSelfVar(self, cache.glowtimer)) + (GMLReal)0.5;
        Instance_setSelfVar(self, cache.glowtimer, RValue_makeReal(glowTimer));
        orangeSprite(ctx, cache.outlineSprite, RValue_makeReal(1), x, y - height, xscale, yscale, 0, white,
            (GMLReal)0.5 + GMLReal_sin(glowTimer) * (GMLReal)0.5);
    }

    if (NativeScript_compareReals(dashstate, 2, epsilon) == 0) {
        RValue time = Instance_getSelfVar(ctx->globalScopeInstance, cache.time);
        GMLReal pulse = GMLReal_sin(RValue_toReal(time) * (GMLReal)1.5);
        bool charged = NativeScript_compareReals(chargecon, 5, epsilon) != 0;
        if (charged) {
            orangeSprite(ctx, cache.dashSprite, time, x - 2, y - height,
                xscale * (GMLReal)1.25 - ((GMLReal)0.45 + pulse * (GMLReal)0.2), yscale, 0, blend,
                (GMLReal)0.45 + pulse * (GMLReal)0.2);
        }
        orangeFog(ctx, true, 0x00FFFF);
        if (charged) {
            orangeSprite(ctx, cache.dashSprite, time, x - 2, y - height,
                xscale * (GMLReal)1.25 - ((GMLReal)0.225 + pulse * (GMLReal)0.1), yscale, 0, blend,
                (GMLReal)0.225 + pulse * (GMLReal)0.1);
        }
        orangeSprite(ctx, cache.whiteSprite, RValue_makeReal(0), x, y - height, xscale, yscale, 0, white,
            (GMLReal)0.45 + pulse * (GMLReal)0.2);
        orangeFog(ctx, false, 0xFFFFFF);
    }
    return true;
}

static bool orangeControllerEndStep(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    if (self == nullptr) return false;
    Runner* runner = ctx->runner;
    RValue hitstop = Instance_getSelfVar(self, cache.hitstop);
    if (NativeScript_compareReals(RValue_toReal(hitstop), 0, runner->mathEpsilon) > 0) {
        Instance_setSelfVar(self, cache.hitstop, orangeDecrement(hitstop));
        *outResult = RValue_makeUndefined();
        return true;
    }
    if (Chapter5_firstInstance(ctx, cache.wordManagerObject) != nullptr) return false;
    *outResult = RValue_makeUndefined();

    RValue speed = orangeAdd(Instance_getSelfVar(self, cache.camBase), Instance_getSelfVar(self, cache.camAdditional));
    Instance_setSelfVar(self, cache.camSpeed, speed);
    Instance_setSelfVar(self, cache.camX, orangeAdd(Instance_getSelfVar(self, cache.camX), speed));
    GMLReal shift = RValue_toReal(Instance_getSelfVar(self, cache.camSpeed));

    RValue name = RValue_makeString("orangeheartControlled");
    for (size_t k = 0; k < sizeof(orangeControlledObjects) / sizeof(orangeControlledObjects[0]); ++k) {
        int32_t base = Runner_pushInstancesOfObject(runner, orangeControlledObjects[k]);
        int32_t end = (int32_t)arrlen(runner->instanceSnapshots);
        for (int32_t i = base; end > i; i++) {
            Instance* inst = runner->instanceSnapshots[i];
            if (!inst->active) continue;
            RValue args[] = {RValue_makeReal(inst->instanceId), name};
            if (!RValue_toBool(Chapter3_call(ctx, &cache.variableExists, args, 2))) continue;
            if (NativeScript_compareReals(RValue_toReal(Instance_getSelfVar(inst, cache.orangeheartControlled)), 1,
                runner->mathEpsilon) != 0) continue;
            VMBuiltins_setVariable(ctx, inst, BUILTIN_VAR_X, "x", RValue_makeReal((GMLReal)inst->x + shift), -1);
            if (inst->objectIndex == cache.afterimageObject) {
                VMBuiltins_setVariable(ctx, inst, BUILTIN_VAR_IMAGE_XSCALE, "image_xscale",
                    RValue_makeReal((GMLReal)inst->imageXscale * (GMLReal)0.95), -1);
                VMBuiltins_setVariable(ctx, inst, BUILTIN_VAR_IMAGE_YSCALE, "image_yscale",
                    RValue_makeReal((GMLReal)inst->imageYscale * (GMLReal)0.95), -1);
            }
        }
        Runner_popInstanceSnapshot(runner, base);
    }
    return true;
}

static bool orangeControllerDraw(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    if (self == nullptr) return false;
    if (NativeScript_compareReals(RValue_toReal(Instance_getSelfVar(self, cache.spotlight)), 0,
        ctx->runner->mathEpsilon) != 0) return false;
    *outResult = RValue_makeUndefined();

    GMLCamera* camera = Runner_getCameraForView(ctx->runner, 0);
    GMLReal cx = camera != nullptr ? (GMLReal)camera->viewX : -1;
    GMLReal screenspace = 680, space = screenspace / 5;
    GMLReal fakecamx = RValue_toReal(Instance_getSelfVar(self, cache.camX));
    GMLReal yscale = 40 + 177 * RValue_toReal(Instance_getSelfVar(self, cache.scaleFactor));
    RValue lines = Instance_getSelfVar(self, cache.doLines);
    for (int32_t i = 0; screenspace / space > i; ++i) {
        GMLReal xpos = (cx + GMLReal_fmod(fakecamx + i * space, screenspace)) + 640;
        RValue clampArgs[] = {RValue_makeReal(xpos / screenspace), RValue_makeReal(0.2), RValue_makeInt32(1)};
        RValue amount = Chapter3_call(ctx, &cache.clamp, clampArgs, 3);
        RValue color = orangeMerge(ctx, 0, 0xFFFFFF, RValue_toReal(amount));
        RValue_free(&amount);
        RValue boxArg = RValue_makeInt32(1);
        RValue box = NativeScript_call(ctx, &cache.getBox, "gml_Script_scr_get_box", &boxArg, 1);
        GMLReal top = RValue_toReal(box) + 4;
        RValue_free(&box);
        orangeSprite(ctx, cache.pixelSprite, RValue_makeReal(0), xpos, top, 8, yscale, 0, color, RValue_toReal(lines));
        RValue_free(&color);
    }
    return true;
}

static int32_t orangeSpriteID(DataWin* dataWin, const char* name) {
    for (uint32_t i = 0; i < dataWin->sprt.count; ++i) {
        const Sprite* sprite = &dataWin->sprt.sprites[i];
        if (sprite->present && strcmp(sprite->name, name) == 0) return (int32_t)i;
    }
    return -1;
}

void NativeChapter5Orangeheart_register(VMContext* ctx) {
    if (!Chapter5_isGame(ctx)) return;
    cache.controllerObject = Chapter3_findObject(ctx, "obj_debug_orangeheartcontroller");
    cache.afterimageObject = Chapter3_findObject(ctx, "obj_afterimage");
    cache.wordManagerObject = Chapter3_findObject(ctx, "obj_orangeheart_word_manager");
    if (cache.controllerObject < 0 || cache.afterimageObject < 0 || cache.wordManagerObject < 0) return;
    cache.shadowSprite = orangeSpriteID(ctx->dataWin, "spr_seth_shadow");
    cache.chargeSprite = orangeSpriteID(ctx->dataWin, "spr_yheart_charge");
    cache.whiteSprite = orangeSpriteID(ctx->dataWin, "spr_orangeheart_white");
    cache.outlineSprite = orangeSpriteID(ctx->dataWin, "spr_orangeheart_outline");
    cache.dashSprite = orangeSpriteID(ctx->dataWin, "spr_orangeheart_dash");
    cache.pixelSprite = orangeSpriteID(ctx->dataWin, "spr_pxwhite");
    if (cache.shadowSprite < 0 || cache.chargeSprite < 0 || cache.whiteSprite < 0 ||
        cache.outlineSprite < 0 || cache.dashSprite < 0 || cache.pixelSprite < 0) return;
    if (!Chapter3_bindBuiltin(ctx, &cache.drawSpriteExt, "draw_sprite_ext") ||
        !Chapter3_bindBuiltin(ctx, &cache.drawSpritePartExt, "draw_sprite_part_ext") ||
        !Chapter3_bindBuiltin(ctx, &cache.fog, "gpu_set_fog") ||
        !Chapter3_bindBuiltin(ctx, &cache.mergeColor, "merge_color") ||
        !Chapter3_bindBuiltin(ctx, &cache.choose, "choose") ||
        !Chapter3_bindBuiltin(ctx, &cache.clamp, "clamp") ||
        !Chapter3_bindBuiltin(ctx, &cache.variableExists, "variable_instance_exists")) return;
    cache.getBox = (NativeCallBinding)NATIVE_CALL_BINDING_INIT;
    if (!NativeScript_canCall(ctx, &cache.getBox, "gml_Script_scr_get_box")) return;

#define SELF_VAR(field, name) cache.field = NativeScript_getSelfVarID(ctx, name);
    SELF_VAR(siner, "siner") SELF_VAR(hitstop, "hitstop") SELF_VAR(prevCoord, "prev_coord")
    SELF_VAR(heightVal, "height_val") SELF_VAR(heightFrames, "height_frames") SELF_VAR(height, "height")
    SELF_VAR(drawAfterimages, "drawafterimages") SELF_VAR(dashstate, "dashstate")
    SELF_VAR(chargetimer, "chargetimer") SELF_VAR(shakeheart, "shakeheart") SELF_VAR(chargecon, "chargecon")
    SELF_VAR(glowtimer, "glowtimer") SELF_VAR(camBase, "fakecamxspeedbase")
    SELF_VAR(camAdditional, "fakecamxspeedadditional") SELF_VAR(camSpeed, "fakecamxspeed")
    SELF_VAR(camX, "fakecamx") SELF_VAR(scrolling, "scrolling") SELF_VAR(spotlight, "spotlight")
    SELF_VAR(doLines, "do_lines") SELF_VAR(scaleFactor, "scale_factor")
    SELF_VAR(orangeheartControlled, "orangeheartControlled")
#undef SELF_VAR
    cache.time = NativeScript_getGlobalVarID(ctx, "time");

    VM_registerNativeScript(ctx, "gml_Object_obj_orangeheart_Draw_0", orangeheartDraw);
    VM_registerNativeScript(ctx, "gml_Object_obj_debug_orangeheartcontroller_Step_2", orangeControllerEndStep);
    VM_registerNativeScript(ctx, "gml_Object_obj_debug_orangeheartcontroller_Draw_0", orangeControllerDraw);
}
