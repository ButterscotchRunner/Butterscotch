#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

#include "chapter5_native_common.h"

enum {
    BLCON_WHITE = 16777215,
    BLCON_GRAY = 8421504,
};

static struct {
    int32_t writerObject, dateController, pinkEnemy, floweryEnemy;
    int32_t sprPinkBalloon2, sprBattleblconLong, sprBattleblconParts;
    int32_t mywriter, type, special, remmsgno, msgno, autoLength, init, reformatted, formatted;
    int32_t initwritingx, initwritingy, writingx, writingy, stringmax, hspace, vspace, linecount;
    int32_t balloonwidth, balloonheight, side, xoffset, flowerySusie, floweryRalsei, sintimer, floatSiner;
    int32_t floweryFloat, floweryAquaFloat, targetaqua, aquafollowballoon, blconDefaultColor, blconscale;
    int32_t chapter, lang, typer;
    Chapter3Builtin drawSetAlpha, drawSetColor, drawSpriteExt, drawRectangle;
} cache;

static bool blconNumeric(RValue value) {
    return value.type == RVALUE_REAL || value.type == RVALUE_INT32;
}

static RValue blconAdd(RValue a, RValue b) {
    if (a.type == RVALUE_INT32 && b.type == RVALUE_INT32) return RValue_makeInt32((int32_t)((uint32_t)a.int32 + (uint32_t)b.int32));
    return RValue_makeReal(RValue_toReal(a) + RValue_toReal(b));
}

static RValue blconSub(RValue a, RValue b) {
    if (a.type == RVALUE_INT32 && b.type == RVALUE_INT32) return RValue_makeInt32((int32_t)((uint32_t)a.int32 - (uint32_t)b.int32));
    return RValue_makeReal(RValue_toReal(a) - RValue_toReal(b));
}

static RValue blconMul(RValue a, RValue b) {
    if (a.type == RVALUE_INT32 && b.type == RVALUE_INT32) return RValue_makeInt32((int32_t)((uint32_t)a.int32 * (uint32_t)b.int32));
    return RValue_makeReal(RValue_toReal(a) * RValue_toReal(b));
}

static RValue blconHalf(RValue a) {
    return RValue_makeReal(RValue_toReal(a) / 2);
}

static bool blconEquals(VMContext* ctx, RValue value, GMLReal number) {
    return blconNumeric(value) && Chapter3_compare(ctx, RValue_toReal(value), number) == 0;
}

static void blconRect(VMContext* ctx, GMLReal x1, GMLReal y1, GMLReal x2, GMLReal y2) {
    GMLReal off = ctx->runner->osType == OS_PS4 ? 1 : 0;
    RValue args[] = { RValue_makeReal(x1), RValue_makeReal(y1), RValue_makeReal(x2 + off), RValue_makeReal(y2 + off), RValue_makeBool(false) };
    Chapter3_callVoid(ctx, &cache.drawRectangle, args, 5);
}

static void blconSetWriting(Instance* self, Instance* writer, RValue x, RValue y) {
    Instance_setSelfVar(writer, cache.writingx, x);
    Instance_setSelfVar(writer, cache.writingy, y);
    Instance_setSelfVar(self, cache.writingx, x);
    Instance_setSelfVar(self, cache.writingy, y);
}

static bool blconDraw(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    if (self == nullptr) return false;
    Runner* runner = ctx->runner;
    Instance* global = ctx->globalScopeInstance;
    if (blconEquals(ctx, Instance_getSelfVar(self, cache.aquafollowballoon), 1)) return false;

    RValue writerValue = Instance_getSelfVar(self, cache.mywriter);
    Instance* writer = Chapter3_instanceExists(ctx, writerValue) ? Chapter3_resolveInstance(runner, writerValue) : nullptr;
    bool reformat = false;
    bool drawBalloon = false;
    GMLReal offsetY = 0;
    if (writer != nullptr) {
        if (Chapter3_isString(Instance_getSelfVar(global, cache.lang), "ja")) return false;
        if (Chapter3_resolveInstance(runner, RValue_makeReal(cache.dateController)) != nullptr) return false;
        if (Chapter3_resolveInstance(runner, RValue_makeReal(cache.pinkEnemy)) != nullptr) return false;
        if (!blconEquals(ctx, Instance_getSelfVar(self, cache.autoLength), 1)) return false;
        GMLReal sprite = Chapter3_getBuiltin(ctx, self, BUILTIN_VAR_SPRITE_INDEX, "sprite_index");
        if (Chapter3_compare(ctx, sprite, cache.sprPinkBalloon2) == 0) return false;
        if (!blconEquals(ctx, Instance_getSelfVar(self, cache.targetaqua), -4)) return false;

        // i know this reads weirdly but again parity reasons yes i did try 'correcting' this stuff but its entirely intentional
        Instance* firstWriter = Chapter3_resolveInstance(runner, RValue_makeReal(cache.writerObject));
        if (firstWriter == nullptr) return false;
        RValue remmsgno = Instance_getSelfVar(self, cache.remmsgno);
        RValue msgno = Instance_getSelfVar(firstWriter, cache.msgno);
        if (!blconNumeric(remmsgno) || !blconNumeric(msgno)) return false;
        bool resetFormat = Chapter3_compare(ctx, RValue_toReal(remmsgno), RValue_toReal(msgno)) != 0;
        RValue reformatted = Instance_getSelfVar(self, cache.reformatted);
        if (resetFormat || blconEquals(ctx, reformatted, 0)) {
            RValue formatted = Instance_getSelfVar(writer, cache.formatted);
            if (blconEquals(ctx, formatted, 0)) return false;
            reformat = blconEquals(ctx, formatted, 1);
        }
        if (reformat) {
            if (!blconNumeric(Instance_getSelfVar(writer, cache.writingx)) || !blconNumeric(Instance_getSelfVar(writer, cache.writingy)) ||
                !blconNumeric(Instance_getSelfVar(writer, cache.stringmax)) || !blconNumeric(Instance_getSelfVar(writer, cache.hspace)) ||
                !blconNumeric(Instance_getSelfVar(writer, cache.vspace)) || !blconNumeric(Instance_getSelfVar(writer, cache.linecount))) return false;
            if (!blconEquals(ctx, Instance_getSelfVar(self, cache.init), 0) &&
                (!blconNumeric(Instance_getSelfVar(self, cache.initwritingx)) || !blconNumeric(Instance_getSelfVar(self, cache.initwritingy)))) return false;
        }
        RValue init = Instance_getSelfVar(self, cache.init);
        drawBalloon = blconEquals(ctx, init, 1) || (reformat && blconEquals(ctx, init, 0));
        if (drawBalloon && !reformat &&
            (!blconNumeric(Instance_getSelfVar(self, cache.writingx)) || !blconNumeric(Instance_getSelfVar(self, cache.writingy)) ||
             !blconNumeric(Instance_getSelfVar(self, cache.balloonwidth)) || !blconNumeric(Instance_getSelfVar(self, cache.balloonheight)))) return false;

        Instance* flowery = Chapter3_resolveInstance(runner, RValue_makeReal(cache.floweryEnemy));
        if (blconEquals(ctx, Instance_getSelfVar(global, cache.chapter), 5) && flowery != nullptr &&
            Chapter3_compare(ctx, sprite, cache.sprBattleblconLong) == 0 &&
            blconEquals(ctx, Instance_getSelfVar(self, cache.side), -1)) {
            Instance* flower = Chapter3_resolveInstance(runner, Instance_getSelfVar(flowery, cache.flowerySusie));
            if (flower == nullptr) return false;
            // rounding is weird
            offsetY = GMLReal_sin(RValue_toReal(Instance_getSelfVar(flower, cache.sintimer)) * (GMLReal)0.1) * 6;
            if (blconEquals(ctx, Instance_getSelfVar(global, cache.typer), 74)) {
                flower = Chapter3_resolveInstance(runner, Instance_getSelfVar(flowery, cache.floweryRalsei));
                if (flower == nullptr) return false;
                offsetY = GMLReal_sin(RValue_toReal(Instance_getSelfVar(flower, cache.sintimer)) * (GMLReal)0.1) * 6;
            }
        }
        if (blconEquals(ctx, Instance_getSelfVar(self, cache.floweryFloat), 1)) {
            if (flowery == nullptr) return false;
            offsetY = GMLReal_sin(RValue_toReal(Instance_getSelfVar(flowery, cache.floatSiner)) * (GMLReal)0.33) * 5;
        }
        if (blconEquals(ctx, Instance_getSelfVar(self, cache.floweryAquaFloat), 1)) {
            if (flowery == nullptr) return false;
            offsetY = GMLReal_sin(RValue_toReal(Instance_getSelfVar(flowery, cache.floatSiner)) * (GMLReal)0.5) * 8;
        }
    }

    RValue alpha = RValue_makeReal(1);
    Chapter3_callVoid(ctx, &cache.drawSetAlpha, &alpha, 1);
    if (writer == nullptr) {
        *outResult = RValue_makeUndefined();
        return true;
    }
    if (blconEquals(ctx, Instance_getSelfVar(self, cache.type), 2)) {
        Instance_setSelfVar(writer, cache.special, RValue_makeReal(5));
    }
    Chapter3_setBuiltin(ctx, writer, BUILTIN_VAR_DEPTH, "depth", Chapter3_getBuiltin(ctx, self, BUILTIN_VAR_DEPTH, "depth") - 5);
    Instance* firstWriter = Chapter3_resolveInstance(runner, RValue_makeReal(cache.writerObject));
    if (Chapter3_compare(ctx, RValue_toReal(Instance_getSelfVar(self, cache.remmsgno)), RValue_toReal(Instance_getSelfVar(firstWriter, cache.msgno))) != 0) {
        Instance_setSelfVar(self, cache.reformatted, RValue_makeReal(0));
    }

    if (reformat) {
        if (blconEquals(ctx, Instance_getSelfVar(self, cache.init), 0)) {
            Instance_setSelfVar(self, cache.initwritingx, Instance_getSelfVar(writer, cache.writingx));
            Instance_setSelfVar(self, cache.initwritingy, Instance_getSelfVar(writer, cache.writingy));
            Instance_setSelfVar(self, cache.init, RValue_makeReal(1));
        }
        Instance_setSelfVar(self, cache.writingx, Instance_getSelfVar(writer, cache.writingx));
        Instance_setSelfVar(self, cache.writingy, Instance_getSelfVar(writer, cache.writingy));
        Instance_setSelfVar(self, cache.stringmax, Instance_getSelfVar(writer, cache.stringmax));
        Instance_setSelfVar(self, cache.hspace, Instance_getSelfVar(writer, cache.hspace));
        Instance_setSelfVar(self, cache.vspace, Instance_getSelfVar(writer, cache.vspace));
        Instance_setSelfVar(self, cache.linecount, Instance_getSelfVar(writer, cache.linecount));
        RValue width = blconAdd(blconMul(Instance_getSelfVar(self, cache.stringmax), Instance_getSelfVar(self, cache.hspace)), RValue_makeInt32(10));
        RValue height = blconAdd(blconMul(blconAdd(Instance_getSelfVar(self, cache.linecount), RValue_makeInt32(1)), Instance_getSelfVar(self, cache.vspace)), RValue_makeInt32(5));
        Instance_setSelfVar(self, cache.balloonwidth, width);
        Instance_setSelfVar(self, cache.balloonheight, height);
        RValue initX = Instance_getSelfVar(self, cache.initwritingx);
        RValue initY = Instance_getSelfVar(self, cache.initwritingy);
        RValue side = Instance_getSelfVar(self, cache.side);
        if (blconEquals(ctx, side, 1)) {
            blconSetWriting(self, writer, blconSub(initX, blconAdd(width, RValue_makeInt32(20))), blconSub(initY, blconHalf(height)));
        }
        if (blconEquals(ctx, side, -1)) {
            Instance_setSelfVar(self, cache.xoffset, RValue_makeReal(20));
            blconSetWriting(self, writer, initX, blconSub(initY, blconHalf(height)));
        }
        if (blconEquals(ctx, side, 2)) {
            blconSetWriting(self, writer, blconSub(initX, blconHalf(width)), blconSub(initY, blconAdd(height, RValue_makeInt32(20))));
        }
        if (blconEquals(ctx, side, 3) || blconEquals(ctx, side, 4)) {
            blconSetWriting(self, writer, blconSub(initX, blconHalf(width)), initY);
        }
    }

    if (drawBalloon) {
        GMLReal color = RValue_toReal(Instance_getSelfVar(self, cache.blconDefaultColor));
        if (blconEquals(ctx, Instance_getSelfVar(self, cache.type), 1)) color = Chapter5_mergeColor(0, BLCON_GRAY, (GMLReal)0.1);
        GMLReal balloonheight = RValue_toReal(Instance_getSelfVar(self, cache.balloonheight));
        GMLReal scale = Chapter3_compare(ctx, balloonheight, 40) < 0 ? (GMLReal)0.5 : 1;
        Instance_setSelfVar(self, cache.blconscale, RValue_makeReal(scale));
        GMLReal x = Chapter3_getBuiltin(ctx, self, BUILTIN_VAR_X, "x");
        GMLReal y = Chapter3_getBuiltin(ctx, self, BUILTIN_VAR_Y, "y");
        GMLReal offsetX = 0;
        RValue side = Instance_getSelfVar(self, cache.side);
        GMLReal partX = 0, partY = 0, partXs = 1, partYs = 1, partAngle = 0;
        bool drawPart = true;
        if (blconEquals(ctx, side, 1)) {
            partX = x + offsetX; partY = y + offsetY; partYs = scale;
        } else if (blconEquals(ctx, side, -1)) {
            partX = (x - RValue_toReal(Instance_getSelfVar(self, cache.xoffset))) + offsetX; partY = y + offsetY; partXs = -1; partYs = scale;
        } else if (blconEquals(ctx, side, 2)) {
            partX = x + offsetX; partY = (y + offsetY) - 1; partAngle = -90;
        } else if (blconEquals(ctx, side, 3)) {
            partX = (x + offsetX) - 40; partY = (y - 20) + offsetY; partAngle = 90;
        } else if (blconEquals(ctx, side, 4)) {
            partX = x + offsetX; partY = (y - 20) + offsetY; partAngle = 90;
        } else {
            drawPart = false;
        }
        if (drawPart) {
            RValue args[] = { RValue_makeReal(cache.sprBattleblconParts), RValue_makeReal(4), RValue_makeReal(partX), RValue_makeReal(partY),
                RValue_makeReal(partXs), RValue_makeReal(partYs), RValue_makeReal(partAngle), RValue_makeReal(color), RValue_makeReal(1) };
            Chapter3_callVoid(ctx, &cache.drawSpriteExt, args, 9);
        }
        RValue colorArg = RValue_makeReal(color);
        Chapter3_callVoid(ctx, &cache.drawSetColor, &colorArg, 1);
        Chapter3_setBuiltin(ctx, writer, BUILTIN_VAR_XSTART, "xstart", offsetX);
        GMLReal wx = RValue_toReal(Instance_getSelfVar(self, cache.writingx));
        GMLReal wy = RValue_toReal(Instance_getSelfVar(self, cache.writingy));
        GMLReal bw = RValue_toReal(Instance_getSelfVar(self, cache.balloonwidth));
        GMLReal bh = balloonheight;
        GMLReal localY = 0;
        blconRect(ctx, (wx - 10) + offsetX, ((wy - 5) + localY) + offsetY, (wx + bw) + offsetX, ((((wy + bh) - 5) + localY) + offsetY));
        blconRect(ctx, (wx - 5) + offsetX, ((wy - 10) + localY) + offsetY, ((wx + bw) - 5) + offsetX, (((wy + bh) + localY) + offsetY));
        colorArg = RValue_makeReal(BLCON_WHITE);
        Chapter3_callVoid(ctx, &cache.drawSetColor, &colorArg, 1);
    }

    Instance_setSelfVar(self, cache.remmsgno, Instance_getSelfVar(writer, cache.msgno));
    *outResult = RValue_makeUndefined();
    return true;
}

void NativeChapter5Battleblcon_register(VMContext* ctx) {
    cache.writerObject = Chapter3_findObject(ctx, "obj_writer");
    cache.dateController = Chapter3_findObject(ctx, "obj_date_controller");
    cache.pinkEnemy = Chapter3_findObject(ctx, "obj_pink_enemy");
    cache.floweryEnemy = Chapter3_findObject(ctx, "obj_flowery_enemy");
    cache.sprPinkBalloon2 = Chapter3_findSprite(ctx, "spr_pink_balloon2");
    cache.sprBattleblconLong = Chapter3_findSprite(ctx, "spr_battleblcon_long");
    cache.sprBattleblconParts = Chapter3_findSprite(ctx, "spr_battleblcon_parts");
    if (cache.writerObject < 0 || cache.dateController < 0 || cache.pinkEnemy < 0 || cache.floweryEnemy < 0 ||
        cache.sprPinkBalloon2 < 0 || cache.sprBattleblconLong < 0 || cache.sprBattleblconParts < 0) return;
    if (!Chapter3_bindBuiltin(ctx, &cache.drawSetAlpha, "draw_set_alpha") ||
        !Chapter3_bindBuiltin(ctx, &cache.drawSetColor, "draw_set_color") ||
        !Chapter3_bindBuiltin(ctx, &cache.drawSpriteExt, "draw_sprite_ext") ||
        !Chapter3_bindBuiltin(ctx, &cache.drawRectangle, "draw_rectangle")) return;
    if (!VM_registerNativeScript(ctx, "gml_Object_obj_battleblcon_Draw_0", blconDraw)) return;
    cache.mywriter = NativeScript_getSelfVarID(ctx, "mywriter");
    cache.type = NativeScript_getSelfVarID(ctx, "type");
    cache.special = NativeScript_getSelfVarID(ctx, "special");
    cache.remmsgno = NativeScript_getSelfVarID(ctx, "remmsgno");
    cache.msgno = NativeScript_getSelfVarID(ctx, "msgno");
    cache.autoLength = NativeScript_getSelfVarID(ctx, "auto_length");
    cache.init = NativeScript_getSelfVarID(ctx, "init");
    cache.reformatted = NativeScript_getSelfVarID(ctx, "reformatted");
    cache.formatted = NativeScript_getSelfVarID(ctx, "formatted");
    cache.initwritingx = NativeScript_getSelfVarID(ctx, "initwritingx");
    cache.initwritingy = NativeScript_getSelfVarID(ctx, "initwritingy");
    cache.writingx = NativeScript_getSelfVarID(ctx, "writingx");
    cache.writingy = NativeScript_getSelfVarID(ctx, "writingy");
    cache.stringmax = NativeScript_getSelfVarID(ctx, "stringmax");
    cache.hspace = NativeScript_getSelfVarID(ctx, "hspace");
    cache.vspace = NativeScript_getSelfVarID(ctx, "vspace");
    cache.linecount = NativeScript_getSelfVarID(ctx, "linecount");
    cache.balloonwidth = NativeScript_getSelfVarID(ctx, "balloonwidth");
    cache.balloonheight = NativeScript_getSelfVarID(ctx, "balloonheight");
    cache.side = NativeScript_getSelfVarID(ctx, "side");
    cache.xoffset = NativeScript_getSelfVarID(ctx, "xoffset");
    cache.flowerySusie = NativeScript_getSelfVarID(ctx, "susieflower");
    cache.floweryRalsei = NativeScript_getSelfVarID(ctx, "ralseiflower");
    cache.sintimer = NativeScript_getSelfVarID(ctx, "sintimer");
    cache.floatSiner = NativeScript_getSelfVarID(ctx, "float_siner");
    cache.floweryFloat = NativeScript_getSelfVarID(ctx, "flowery_float");
    cache.floweryAquaFloat = NativeScript_getSelfVarID(ctx, "flowery_aqua_float");
    cache.targetaqua = NativeScript_getSelfVarID(ctx, "targetaqua");
    cache.aquafollowballoon = NativeScript_getSelfVarID(ctx, "aquafollowballoon");
    cache.blconDefaultColor = NativeScript_getSelfVarID(ctx, "blcon_default_color");
    cache.blconscale = NativeScript_getSelfVarID(ctx, "blconscale");
    cache.chapter = NativeScript_getGlobalVarID(ctx, "chapter");
    cache.lang = NativeScript_getGlobalVarID(ctx, "lang");
    cache.typer = NativeScript_getGlobalVarID(ctx, "typer");
}
