#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

#include "chapter5_native_common.h"

enum {
    TB_WHITE = 16777215,
    TB_RED = 255,
    TB_ORANGE = 4235519,
    TB_YELLOW = 65535,
    TB_DKGRAY = 4210752,
};

static struct {
    int32_t pinkEnemy, sprTensionbar, sprTensionmarker, sprTensionbarCutout, sprTplogo;
    int32_t healthbarSurf, yy, apparent, current, changetimer, maxed, glowup, toylet, tsiner;
    int32_t theight, theight2, flashsiner, tamt;
    int32_t tension, maxtension, tensionselect;
    Chapter3Builtin surfaceExists, surfaceCreate, surfaceSetTarget, surfaceResetTarget, drawClearAlpha;
    Chapter3Builtin drawSprite, drawSpriteExt, drawSetColor, drawSetAlpha, drawRectangle, gpuSetFog;
    Chapter3Builtin gpuSetColourwriteenable, gpuSetBlendmode, drawSurface, drawText, string, stringHashToNewline;
    NativeCallBinding setDrawFont, stringsetloc;
} cache;

static bool tbNumeric(RValue value) {
    return value.type == RVALUE_REAL || value.type == RVALUE_INT32;
}

static RValue tbAdd(RValue value, int32_t amount) {
    if (value.type == RVALUE_INT32) return RValue_makeInt32(value.int32 + amount);
    return RValue_makeReal(value.real + amount);
}

static void tbCall2(VMContext* ctx, const Chapter3Builtin* builtin, GMLReal a, GMLReal b) {
    RValue args[] = { RValue_makeReal(a), RValue_makeReal(b) };
    Chapter3_callVoid(ctx, builtin, args, 2);
}

static void tbColor(VMContext* ctx, GMLReal color) {
    RValue args[] = { RValue_makeReal(color) };
    Chapter3_callVoid(ctx, &cache.drawSetColor, args, 1);
}

static void tbAlpha(VMContext* ctx, GMLReal alpha) {
    RValue args[] = { RValue_makeReal(alpha) };
    Chapter3_callVoid(ctx, &cache.drawSetAlpha, args, 1);
}

static void tbRect(VMContext* ctx, GMLReal x1, GMLReal y1, GMLReal x2, GMLReal y2) {
    GMLReal off = ctx->runner->osType == OS_PS4 ? 1 : 0;
    RValue args[] = { RValue_makeReal(x1), RValue_makeReal(y1), RValue_makeReal(x2 + off), RValue_makeReal(y2 + off), RValue_makeBool(false) };
    Chapter3_callVoid(ctx, &cache.drawRectangle, args, 5);
}

static void tbSprite(VMContext* ctx, int32_t sprite, GMLReal index, GMLReal x, GMLReal y) {
    RValue args[] = { RValue_makeReal(sprite), RValue_makeReal(index), RValue_makeReal(x), RValue_makeReal(y) };
    Chapter3_callVoid(ctx, &cache.drawSprite, args, 4);
}

static void tbFog(VMContext* ctx, bool enabled) {
    RValue args[] = { RValue_makeBool(enabled), RValue_makeReal(TB_WHITE), RValue_makeReal(0), RValue_makeReal(1) };
    Chapter3_callVoid(ctx, &cache.gpuSetFog, args, 4);
}

static void tbColourwrite(VMContext* ctx, bool alpha) {
    RValue args[] = { RValue_makeBool(true), RValue_makeBool(true), RValue_makeBool(true), RValue_makeBool(alpha) };
    Chapter3_callVoid(ctx, &cache.gpuSetColourwriteenable, args, 4);
}

static void tbBlend(VMContext* ctx, GMLReal mode) {
    RValue args[] = { RValue_makeReal(mode) };
    Chapter3_callVoid(ctx, &cache.gpuSetBlendmode, args, 1);
}

// gotta use RValue instead of a value here, passing a copy crashes due to string_hash_to_newline builtin shenanigans
static void tbDrawString(VMContext* ctx, GMLReal x, GMLReal y, RValue* text) {
    RValue converted = Chapter3_call(ctx, &cache.stringHashToNewline, text, 1);
    RValue args[] = { RValue_makeReal(x), RValue_makeReal(y), converted };
    Chapter3_callVoid(ctx, &cache.drawText, args, 3);
    RValue_free(&converted);
}

static void tbDrawLoc(VMContext* ctx, GMLReal x, GMLReal y, const char* text, const char* key) {
    RValue args[] = { RValue_makeString(text), RValue_makeString(key) };
    RValue localized = NativeScript_call(ctx, &cache.stringsetloc, "gml_Script_stringsetloc", args, 2);
    tbDrawString(ctx, x, y, &localized);
    RValue_free(&localized);
}

static void tbDrawNumber(VMContext* ctx, GMLReal x, GMLReal y, RValue number) {
    RValue text = Chapter3_call(ctx, &cache.string, &number, 1);
    tbDrawString(ctx, x, y, &text);
    RValue_free(&text);
}

static void tbBars(VMContext* ctx, GMLReal apparent, GMLReal current, GMLReal maxtension, bool maxed, GMLReal sw, GMLReal sh) {
    GMLReal bottom = (0 + sh) - 1;
    GMLReal right = (0 + sw) - 1;
    // rounding is weird (again!! who could have seen this coming)
    GMLReal mixed = Chapter5_mergeColor(TB_YELLOW, TB_ORANGE, (GMLReal)0.5);
    if (Chapter3_compare(ctx, apparent, current) < 0) {
        tbColor(ctx, TB_RED);
        tbRect(ctx, 3, bottom, right, (0 + sh) - ((current / maxtension) * sh));
        tbColor(ctx, TB_ORANGE);
        tbRect(ctx, 3, bottom, right, (0 + sh) - ((apparent / maxtension) * sh));
    }
    if (Chapter3_compare(ctx, apparent, current) > 0) {
        tbColor(ctx, TB_WHITE);
        tbRect(ctx, 3, bottom, right, (0 + sh) - ((apparent / maxtension) * sh));
        tbColor(ctx, TB_ORANGE);
        if (maxed) tbColor(ctx, mixed);
        tbRect(ctx, 3, bottom, right, (0 + sh) - ((current / maxtension) * sh));
    }
    if (Chapter3_compare(ctx, apparent, current) == 0) {
        tbColor(ctx, TB_ORANGE);
        if (maxed) tbColor(ctx, mixed);
        tbRect(ctx, 3, bottom, right, (0 + sh) - ((current / maxtension) * sh));
    }
}

static bool tensionbarDraw(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    if (self == nullptr) return false;
    Runner* runner = ctx->runner;
    if (Chapter3_resolveInstance(runner, RValue_makeReal(cache.pinkEnemy)) != nullptr) return false;
    Instance* global = ctx->globalScopeInstance;
    RValue tension = Instance_getSelfVar(global, cache.tension);
    RValue maxtensionValue = Instance_getSelfVar(global, cache.maxtension);
    RValue tensionselect = Instance_getSelfVar(global, cache.tensionselect);
    if (!tbNumeric(tension) || !tbNumeric(maxtensionValue) || !tbNumeric(tensionselect)) return false;
    if (!tbNumeric(Instance_getSelfVar(self, cache.apparent)) || !tbNumeric(Instance_getSelfVar(self, cache.current)) ||
        !tbNumeric(Instance_getSelfVar(self, cache.changetimer)) || !tbNumeric(Instance_getSelfVar(self, cache.glowup)) ||
        !tbNumeric(Instance_getSelfVar(self, cache.tsiner)) || !tbNumeric(Instance_getSelfVar(self, cache.flashsiner))) return false;

    RValue surf = Instance_getSelfVar(self, cache.healthbarSurf);
    if (!RValue_toBool(Chapter3_call(ctx, &cache.surfaceExists, &surf, 1))) {
        RValue size[] = { RValue_makeReal(96), RValue_makeReal(250) };
        Instance_setSelfVar(self, cache.healthbarSurf, Chapter3_call(ctx, &cache.surfaceCreate, size, 2));
    }
    surf = Instance_getSelfVar(self, cache.healthbarSurf);
    Chapter3_callVoid(ctx, &cache.surfaceSetTarget, &surf, 1);
    tbCall2(ctx, &cache.drawClearAlpha, TB_WHITE, 0);
    GMLReal yy = Chapter3_cameraY(runner);
    Instance_setSelfVar(self, cache.yy, RValue_makeReal(yy));
    Chapter3_setBuiltin(ctx, self, BUILTIN_VAR_Y, "y", yy + 40);
    tbSprite(ctx, cache.sprTensionbar, 1, 0, 0);

    GMLReal tensionReal = RValue_toReal(tension);
    RValue apparentValue = Instance_getSelfVar(self, cache.apparent);
    if (Chapter3_compare(ctx, GMLReal_fabs(RValue_toReal(apparentValue) - tensionReal), 20) < 0) {
        Instance_setSelfVar(self, cache.apparent, tension);
    }
    apparentValue = Instance_getSelfVar(self, cache.apparent);
    if (Chapter3_compare(ctx, RValue_toReal(apparentValue), tensionReal) < 0) {
        Instance_setSelfVar(self, cache.apparent, tbAdd(apparentValue, 20));
    }
    apparentValue = Instance_getSelfVar(self, cache.apparent);
    if (Chapter3_compare(ctx, RValue_toReal(apparentValue), tensionReal) > 0) {
        Instance_setSelfVar(self, cache.apparent, tbAdd(apparentValue, -20));
    }

    GMLReal apparent = RValue_toReal(Instance_getSelfVar(self, cache.apparent));
    if (Chapter3_compare(ctx, apparent, RValue_toReal(Instance_getSelfVar(self, cache.current))) != 0) {
        RValue changetimer = tbAdd(Instance_getSelfVar(self, cache.changetimer), 1);
        Instance_setSelfVar(self, cache.changetimer, changetimer);
        if (Chapter3_compare(ctx, RValue_toReal(changetimer), 15) > 0) {
            static const struct { int8_t sign; int16_t threshold; int8_t step; } steps[] = {
                { 1, 0, 2 }, { 1, 10, 2 }, { 1, 25, 3 }, { 1, 50, 4 }, { 1, 100, 5 },
                { -1, 0, -2 }, { -1, -10, -2 }, { -1, -25, -3 }, { -1, -50, -4 }, { -1, -100, -5 },
            };
            for (size_t i = 0; i < sizeof(steps) / sizeof(steps[0]); i++) {
                RValue current = Instance_getSelfVar(self, cache.current);
                int cmp = Chapter3_compare(ctx, apparent - RValue_toReal(current), steps[i].threshold);
                if (steps[i].sign > 0 ? cmp > 0 : cmp < 0) {
                    Instance_setSelfVar(self, cache.current, tbAdd(current, steps[i].step));
                }
            }
            RValue current = Instance_getSelfVar(self, cache.current);
            if (Chapter3_compare(ctx, GMLReal_fabs(apparent - RValue_toReal(current)), 3) < 0) {
                Instance_setSelfVar(self, cache.current, Instance_getSelfVar(self, cache.apparent));
            }
        }
    }

    GMLReal current = RValue_toReal(Instance_getSelfVar(self, cache.current));
    GMLReal maxtension = RValue_toReal(maxtensionValue);
    GMLReal sw = Chapter3_getBuiltin(ctx, self, BUILTIN_VAR_SPRITE_WIDTH, "sprite_width");
    GMLReal sh = Chapter3_getBuiltin(ctx, self, BUILTIN_VAR_SPRITE_HEIGHT, "sprite_height");
    bool maxed = Chapter3_compare(ctx, RValue_toReal(Instance_getSelfVar(self, cache.maxed)), 1) == 0;
    if (Chapter3_compare(ctx, current, 0) > 0) {
        tbBars(ctx, apparent, current, maxtension, maxed, sw, sh);
        GMLReal glowup = RValue_toReal(Instance_getSelfVar(self, cache.glowup));
        if (Chapter3_compare(ctx, glowup, 0) > 0) {
            tbFog(ctx, true);
            tbAlpha(ctx, glowup);
            tbColourwrite(ctx, false);
            tbBars(ctx, apparent, current, maxtension, maxed, sw, sh);
            tbFog(ctx, false);
            tbAlpha(ctx, 1);
            tbColourwrite(ctx, true);
            Instance_setSelfVar(self, cache.glowup, RValue_makeReal(RValue_toReal(Instance_getSelfVar(self, cache.glowup)) - (GMLReal)0.1));
        }
    }

    GMLReal select = RValue_toReal(tensionselect);
    Instance_setSelfVar(self, cache.toylet, RValue_makeReal(0));
    if (Chapter3_compare(ctx, select, 0) >= 0) Instance_setSelfVar(self, cache.toylet, RValue_makeReal(1));

    if (Chapter3_compare(ctx, select, 0) > 0) {
        RValue tsiner = tbAdd(Instance_getSelfVar(self, cache.tsiner), 1);
        Instance_setSelfVar(self, cache.tsiner, tsiner);
        tbColor(ctx, TB_WHITE);
        tbAlpha(ctx, GMLReal_fabs(GMLReal_sin(RValue_toReal(tsiner) / 8) * (GMLReal)0.5) + (GMLReal)0.2);
        GMLReal theight = (0 + sh) - ((current / maxtension) * sh);
        Instance_setSelfVar(self, cache.theight, RValue_makeReal(theight));
        GMLReal theight2 = theight + ((select / maxtension) * sh);
        Instance_setSelfVar(self, cache.theight2, RValue_makeReal(theight2));
        if (Chapter3_compare(ctx, theight2, (0 + sh) - 1) > 0) {
            theight2 = (0 + sh) - 1;
            Instance_setSelfVar(self, cache.theight2, RValue_makeReal(theight2));
            tbColor(ctx, TB_DKGRAY);
            tbAlpha(ctx, (GMLReal)0.7);
        }
        tbRect(ctx, 3, theight2, (0 + sw) - 1, theight);
        tbAlpha(ctx, 1);
    }

    if (Chapter3_compare(ctx, apparent, 20) > 0 && Chapter3_compare(ctx, apparent, maxtension) < 0) {
        tbSprite(ctx, cache.sprTensionmarker, 0, 3, (0 + sh) - ((current / maxtension) * sh));
    }
    tbSprite(ctx, cache.sprTensionbar, 0, 0, 0);
    tbBlend(ctx, 3);
    RValue cutout[] = { RValue_makeReal(cache.sprTensionbarCutout), RValue_makeReal(0), RValue_makeReal(0), RValue_makeReal(0),
        RValue_makeReal(1), RValue_makeReal(1), RValue_makeReal(0), RValue_makeReal(TB_WHITE), RValue_makeReal(1) };
    Chapter3_callVoid(ctx, &cache.drawSpriteExt, cutout, 9);
    tbBlend(ctx, 0);
    Chapter3_callVoid(ctx, &cache.surfaceResetTarget, nullptr, 0);

    GMLReal x = Chapter3_getBuiltin(ctx, self, BUILTIN_VAR_X, "x");
    GMLReal y = Chapter3_getBuiltin(ctx, self, BUILTIN_VAR_Y, "y");
    RValue surfaceArgs[] = { Instance_getSelfVar(self, cache.healthbarSurf), RValue_makeReal(x), RValue_makeReal(y) };
    Chapter3_callVoid(ctx, &cache.drawSurface, surfaceArgs, 3);
    tbSprite(ctx, cache.sprTplogo, 0, x - 30, y + 30);
    tbColor(ctx, TB_WHITE);
    RValue fontArgs[] = { RValue_makeString("mainbig") };
    RValue fontResult = NativeScript_call(ctx, &cache.setDrawFont, "gml_Script_scr_84_set_draw_font", fontArgs, 1);
    RValue_free(&fontResult);
    Instance_setSelfVar(self, cache.flashsiner, tbAdd(Instance_getSelfVar(self, cache.flashsiner), 1));

    GMLReal tamt = GMLReal_floor(((apparent / maxtension) * 100) + (GMLReal)0.00001);
    Instance_setSelfVar(self, cache.tamt, RValue_makeReal(tamt));
    if (Chapter3_compare(ctx, tamt, 0) < 0) {
        tamt = 0;
        Instance_setSelfVar(self, cache.tamt, RValue_makeReal(0));
    }
    Instance_setSelfVar(self, cache.maxed, RValue_makeReal(0));
    GMLReal glowup = RValue_toReal(Instance_getSelfVar(self, cache.glowup));

    if (Chapter3_compare(ctx, tamt, 100) < 0) {
        tbDrawNumber(ctx, x - 30, y + 70, RValue_makeReal(tamt));
        tbDrawLoc(ctx, x - 25, y + 95, "%", "obj_tensionbar_slash_Draw_0_gml_18_0");
        if (Chapter3_compare(ctx, glowup, 0) > 0) {
            tbFog(ctx, true);
            tbAlpha(ctx, glowup);
            tbColourwrite(ctx, false);
            tbDrawNumber(ctx, x - 30, y + 70, RValue_makeReal(tamt));
            tbDrawLoc(ctx, x - 25, y + 95, "%", "obj_tensionbar_slash_Draw_0_gml_18_0");
            tbFog(ctx, false);
            tbAlpha(ctx, 1);
            tbColourwrite(ctx, true);
        }
    }

    if (Chapter3_compare(ctx, tamt, 100) >= 0) {
        Instance_setSelfVar(self, cache.maxed, RValue_makeReal(1));
        tbColor(ctx, TB_YELLOW);
        for (int32_t pass = 0; pass < 2; pass++) {
            if (pass == 1) {
                if (Chapter3_compare(ctx, glowup, 0) <= 0) break;
                tbFog(ctx, true);
                tbAlpha(ctx, glowup);
                tbColourwrite(ctx, false);
            }
            tbDrawLoc(ctx, x - 28, y + 70, "M", "obj_tensionbar_slash_Draw_0_gml_25_0");
            tbDrawLoc(ctx, x - 24, y + 90, "A", "obj_tensionbar_slash_Draw_0_gml_26_0");
            tbDrawLoc(ctx, x - 20, y + 110, "X", "obj_tensionbar_slash_Draw_0_gml_27_0");
            if (pass == 1) {
                tbFog(ctx, false);
                tbAlpha(ctx, 1);
                tbColourwrite(ctx, true);
            }
        }
    }

    *outResult = RValue_makeUndefined();
    return true;
}

void NativeChapter5Tensionbar_register(VMContext* ctx) {
    cache.pinkEnemy = Chapter3_findObject(ctx, "obj_pink_enemy");
    cache.sprTensionbar = Chapter3_findSprite(ctx, "spr_tensionbar");
    cache.sprTensionmarker = Chapter3_findSprite(ctx, "spr_tensionmarker");
    cache.sprTensionbarCutout = Chapter3_findSprite(ctx, "spr_tensionbar_cutout");
    cache.sprTplogo = Chapter3_findSprite(ctx, "spr_tplogo");
    if (cache.pinkEnemy < 0 || cache.sprTensionbar < 0 || cache.sprTensionmarker < 0 ||
        cache.sprTensionbarCutout < 0 || cache.sprTplogo < 0) return;
    if (!Chapter3_bindBuiltin(ctx, &cache.surfaceExists, "surface_exists") ||
        !Chapter3_bindBuiltin(ctx, &cache.surfaceCreate, "surface_create") ||
        !Chapter3_bindBuiltin(ctx, &cache.surfaceSetTarget, "surface_set_target") ||
        !Chapter3_bindBuiltin(ctx, &cache.surfaceResetTarget, "surface_reset_target") ||
        !Chapter3_bindBuiltin(ctx, &cache.drawClearAlpha, "draw_clear_alpha") ||
        !Chapter3_bindBuiltin(ctx, &cache.drawSprite, "draw_sprite") ||
        !Chapter3_bindBuiltin(ctx, &cache.drawSpriteExt, "draw_sprite_ext") ||
        !Chapter3_bindBuiltin(ctx, &cache.drawSetColor, "draw_set_color") ||
        !Chapter3_bindBuiltin(ctx, &cache.drawSetAlpha, "draw_set_alpha") ||
        !Chapter3_bindBuiltin(ctx, &cache.drawRectangle, "draw_rectangle") ||
        !Chapter3_bindBuiltin(ctx, &cache.gpuSetFog, "gpu_set_fog") ||
        !Chapter3_bindBuiltin(ctx, &cache.gpuSetColourwriteenable, "gpu_set_colourwriteenable") ||
        !Chapter3_bindBuiltin(ctx, &cache.gpuSetBlendmode, "gpu_set_blendmode") ||
        !Chapter3_bindBuiltin(ctx, &cache.drawSurface, "draw_surface") ||
        !Chapter3_bindBuiltin(ctx, &cache.drawText, "draw_text") ||
        !Chapter3_bindBuiltin(ctx, &cache.string, "string") ||
        !Chapter3_bindBuiltin(ctx, &cache.stringHashToNewline, "string_hash_to_newline")) return;
    if (!VM_registerNativeScript(ctx, "gml_Object_obj_tensionbar_Draw_0", tensionbarDraw)) return;
    cache.healthbarSurf = NativeScript_getSelfVarID(ctx, "healthbar_surf");
    cache.yy = NativeScript_getSelfVarID(ctx, "yy");
    cache.apparent = NativeScript_getSelfVarID(ctx, "apparent");
    cache.current = NativeScript_getSelfVarID(ctx, "current");
    cache.changetimer = NativeScript_getSelfVarID(ctx, "changetimer");
    cache.maxed = NativeScript_getSelfVarID(ctx, "maxed");
    cache.glowup = NativeScript_getSelfVarID(ctx, "glowup");
    cache.toylet = NativeScript_getSelfVarID(ctx, "toylet");
    cache.tsiner = NativeScript_getSelfVarID(ctx, "tsiner");
    cache.theight = NativeScript_getSelfVarID(ctx, "theight");
    cache.theight2 = NativeScript_getSelfVarID(ctx, "theight2");
    cache.flashsiner = NativeScript_getSelfVarID(ctx, "flashsiner");
    cache.tamt = NativeScript_getSelfVarID(ctx, "tamt");
    cache.tension = NativeScript_getGlobalVarID(ctx, "tension");
    cache.maxtension = NativeScript_getGlobalVarID(ctx, "maxtension");
    cache.tensionselect = NativeScript_getGlobalVarID(ctx, "tensionselect");
}
