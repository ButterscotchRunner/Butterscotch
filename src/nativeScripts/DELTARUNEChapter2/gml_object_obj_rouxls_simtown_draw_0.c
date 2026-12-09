#include "nativeScripts/native_runtime.h"

#include "gml_array.h"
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

#define SIMTOWN_VARS(X) \
    X(siner) X(MyTurn) X(TurnCon) X(i) X(j) X(TileHasHouse) X(TileLand) X(tileHouseY) \
    X(TileYouCanBuild) X(CursorX) X(CursorY) X(base_xpos) X(base_ypos) X(StatusMessage) \
    X(part) X(gamepad_active) X(specialCursor) X(CursorVisualX) X(CursorVisualY) X(flyaway)

static struct {
#define DECLARE_ID(name) int32_t name;
    SIMTOWN_VARS(DECLARE_ID)
#undef DECLARE_ID
    int32_t enemy, machine, controller, tunnel, houseSprite, tileSprite;
    int32_t isConsole, lang, inputG;
    NativeCallBinding localize, substitute, drawFont, buttonSprite, inputName;
    BuiltinFunc replaceAll, hashToNewline, drawText, stringValue;
} cache;

#define SIM_GET(inst, name) Instance_getSelfVar((inst), cache.name)
#define SIM_REAL(inst, name) RValue_toReal(SIM_GET(inst, name))
#define SIM_SET(inst, name, value) Instance_setSelfVar((inst), cache.name, RValue_makeReal((GMLReal)(value)))
#define SIM_CMP(a, b) NativeScript_compareReals((a), (b), epsilon)

static GMLReal simtownCell(Instance* self, int32_t variable, int32_t x, int32_t y) {
    RValue outer = Instance_getSelfVar(self, variable);
    RValue row = GMLArray_getOnArrayRef(&outer, x);
    return RValue_toReal(GMLArray_getOnArrayRef(&row, y));
}

static void simtownSetCell(VMContext* ctx, Instance* self, int32_t variable,
    int32_t x, int32_t y, GMLReal value) {
    RValue* outer = IntRValueHashMap_getOrInsertUndefined(&self->selfVars, variable);
    RValue row = GMLArray_getOnArrayRef(outer, x);
    VM_setArrayElement(ctx, outer, x, row);
    RValue* rowSlot = GMLArray_slot(outer->array, x);
    VM_setArrayElement(ctx, rowSlot, y, RValue_makeReal(value));
}

static RValue simtownLocalize(VMContext* ctx, const char* text, const char* key) {
    RValue args[] = { RValue_makeString(text), RValue_makeString(key) };
    return NativeScript_call(ctx, &cache.localize, "gml_Script_stringsetloc", args, 2);
}

static void simtownStatus(VMContext* ctx, Instance* self, const char* text, const char* key) {
    RValue value = simtownLocalize(ctx, text, key);
    Instance_setSelfVar(self, cache.StatusMessage, value);
    RValue_free(&value);
}

static void simtownText(VMContext* ctx, GMLReal x, GMLReal y, RValue text) {
    RValue args[] = { RValue_makeReal(x), RValue_makeReal(y), text };
    RValue result = cache.drawText(ctx, args, 3);
    RValue_free(&result);
}

static void simtownCursorPosition(VMContext* ctx, int32_t target, int16_t variable, GMLReal value) {
    if (target >= INSTANCE_ID_BASE) {
        Instance* inst = VM_findInstanceByTarget(ctx, target);
        if (inst != nullptr) VMBuiltins_setVariable(ctx, inst, variable, nullptr, RValue_makeReal(value), -1);
        return;
    }
    Runner* runner = ctx->runner;
    int32_t base = Runner_pushInstancesForTarget(runner, target);
    int32_t end = (int32_t)arrlen(runner->instanceSnapshots);
    for (int32_t i = base; i < end; ++i) {
        Instance* inst = runner->instanceSnapshots[i];
        if (inst->active)
            VMBuiltins_setVariable(ctx, inst, variable, nullptr, RValue_makeReal(value), -1);
    }
    Runner_popInstanceSnapshot(runner, base);
}

static bool rouxlsSimtownDraw(VMContext* ctx, RValue* outResult) {
    Runner* runner = ctx->runner;
    Renderer* renderer = runner->renderer;
    if (renderer == nullptr) return false;
    Instance* self = ctx->currentCallFrame->self;
    Instance* global = ctx->globalScopeInstance;
    GMLReal epsilon = runner->mathEpsilon;
    GMLReal siner = SIM_REAL(self, siner) + 1;
    SIM_SET(self, siner, siner);
    GMLReal turn = SIM_REAL(self, MyTurn);
    Instance* enemy = VM_findInstanceByTarget(ctx, cache.enemy);
    if (enemy != nullptr) {
        GMLReal depth = 840000;
        if (SIM_CMP(turn, 1) == 0)
            depth = -50;
        else if (runner->currentRoomIndex != cache.tunnel)
            depth = (GMLReal)enemy->depth + 9997;
        VMBuiltins_setVariable(ctx, self, BUILTIN_VAR_DEPTH, nullptr, RValue_makeReal(depth), -1);
    } else if (runner->currentRoomIndex != cache.tunnel) {
        VMBuiltins_setVariable(ctx, self, BUILTIN_VAR_DEPTH, nullptr, RValue_makeReal(900000), -1);
    }
    GMLReal baseX = SIM_REAL(self, base_xpos);
    GMLReal baseY = SIM_REAL(self, base_ypos);
    GMLReal cursorX = SIM_REAL(self, CursorX);
    GMLReal cursorY = SIM_REAL(self, CursorY);
    GMLReal pulse = GMLReal_sin(siner / 8);
    for (int32_t i = 0; i < 16; ++i) {
        SIM_SET(self, i, i);
        for (int32_t j = 0; j < 6; ++j) {
            SIM_SET(self, j, j);
            GMLReal house = simtownCell(self, cache.TileHasHouse, i, j);
            GMLReal x = baseX + i * 40;
            GMLReal y = baseY + j * 40 + 80;
            GMLReal houseY = y + simtownCell(self, cache.tileHouseY, i, j);
            if (SIM_CMP(house, 0) == 0 && SIM_CMP(simtownCell(self, cache.TileLand, i, j), 1) == 0)
                Renderer_drawSpriteExt(renderer, cache.houseSprite, 2, x, houseY, 1, 1, 0, 0xFFFFFF, 1);
            if (SIM_CMP(house, 1) == 0)
                Renderer_drawSpriteExt(renderer, cache.houseSprite, 0, x, houseY, 1, 1, 0, 0xFFFFFF, 1);
            if (SIM_CMP(house, 2) == 0)
                Renderer_drawSpriteExt(renderer, cache.houseSprite, 1, x, houseY, 1, 1, 0, 0xFFFFFF, 1);
            if (SIM_CMP(turn, 1) == 0 && SIM_CMP(simtownCell(self, cache.TileYouCanBuild, i, j), 1) == 0) {
                if (SIM_CMP(cursorX, i) == 0 && SIM_CMP(cursorY, j) == 0) {
                    Renderer_drawSpriteExt(renderer, cache.tileSprite, 0, x, y, 1, 1, 0, 0x00FFFF,
                        (float)((GMLReal)0.6 + pulse * (GMLReal)0.2));
                    Renderer_drawSpriteExt(renderer, cache.houseSprite, 0, x, y, 1, 1, 0, 0xFFFFFF,
                        (float)((GMLReal)0.2 + pulse * (GMLReal)0.1));
                } else {
                    Renderer_drawSpriteExt(renderer, cache.houseSprite, 0, x, y, 1, 1, 0, 0x00FFFF,
                        (float)((GMLReal)0.6 + pulse * (GMLReal)0.2));
                }
            }
        }
        SIM_SET(self, j, 6);
    }
    SIM_SET(self, i, 16);
    int32_t cx = (int32_t)cursorX, cy = (int32_t)cursorY;
    GMLReal house = simtownCell(self, cache.TileHasHouse, cx, cy);
    simtownStatus(ctx, self, "* You can take this tile!", "obj_rouxls_simtown_slash_Draw_0_gml_47_0");
    if (SIM_CMP(house, 0) != 0)
        simtownStatus(ctx, self, "* Press arrows to move!", "obj_rouxls_simtown_slash_Draw_0_gml_48_0");
    if (SIM_CMP(simtownCell(self, cache.TileYouCanBuild, cx, cy), 0) == 0 && SIM_CMP(house, 1) != 0)
        simtownStatus(ctx, self, "* Too far from own territory!", "obj_rouxls_simtown_slash_Draw_0_gml_49_0");
    if (SIM_CMP(simtownCell(self, cache.TileLand, cx, cy), 1) != 0)
        simtownStatus(ctx, self, "* Can't build on acid!", "obj_rouxls_simtown_slash_Draw_0_gml_50_0");
    if (SIM_CMP(house, 2) == 0)
        simtownStatus(ctx, self, "* Can't build on enemy territory!", "obj_rouxls_simtown_slash_Draw_0_gml_51_0");
    static const char* const swanKeys[2][2] = {
        { "obj_rouxls_simtown_slash_Draw_0_gml_53_0", "obj_rouxls_simtown_slash_Draw_0_gml_54_0" },
        { "obj_rouxls_simtown_slash_Draw_0_gml_55_0", "obj_rouxls_simtown_slash_Draw_0_gml_56_0" },
    };
    for (int32_t x = 2; x <= 3; ++x) {
        for (int32_t y = 2; y <= 3; ++y) {
            if (SIM_CMP(cursorX, x) == 0 && SIM_CMP(cursorY, y) == 0)
                simtownStatus(ctx, self, "* Swan is lacking#structural support", swanKeys[x - 2][y - 2]);
        }
    }
    RValue machineText = simtownLocalize(ctx, "* A familiar-looking machine.",
        "obj_rouxls_simtown_slash_Draw_0_gml_58_0");
    Instance* machine = VM_findInstanceByTarget(ctx, cache.machine);
    if (machine != nullptr) {
        RValue parts = SIM_GET(machine, part);
        if (SIM_CMP(RValue_toReal(GMLArray_getOnArrayRef(&parts, 1)), 3) == 0) {
            RValue_free(&machineText);
            machineText = simtownLocalize(ctx, "* It seems to be in love with your swan.",
                "obj_rouxls_simtown_slash_Draw_0_gml_59_0");
        }
    }
    for (int32_t y = 1; y <= 3; ++y) {
        for (int32_t x = 12; x <= 15; ++x) {
            if (SIM_CMP(cursorX, x) == 0 && SIM_CMP(cursorY, y) == 0)
                Instance_setSelfVar(self, cache.StatusMessage, machineText);
        }
    }
    RValue_free(&machineText);
    if (SIM_CMP(cursorX, 13) == 0 && SIM_CMP(cursorY, 1) == 0)
        simtownStatus(ctx, self, "* Thoust admireth moi...?", "obj_rouxls_simtown_slash_Draw_0_gml_72_0");
    if (SIM_CMP(turn, 0) == 0) {
        RValue arg = SIM_GET(self, TurnCon);
        RValue value = cache.stringValue(ctx, &arg, 1);
        RValue message = NativeScript_binary(ctx, NATIVE_OP_ADD, RValue_makeString("* Rouxls Turn. TurnCon:"), value);
        Instance_setSelfVar(self, cache.StatusMessage, message);
        RValue_free(&value);
        RValue_free(&message);
    }
    int32_t cursor = RValue_toInt32(SIM_GET(self, specialCursor));
    if (SIM_CMP(turn, 1) == 0) {
        RValue fontArg = RValue_makeString("mainbig");
        RValue result = NativeScript_call(ctx, &cache.drawFont, "gml_Script_scr_84_set_draw_font", &fontArg, 1);
        RValue_free(&result);
        renderer->drawColor = 0xFFFFFF;
        RValue replaceArgs[] = { SIM_GET(self, StatusMessage), RValue_makeString("&"), RValue_makeString("#") };
        RValue replaced = cache.replaceAll(ctx, replaceArgs, 3);
        Instance_setSelfVar(self, cache.StatusMessage, replaced);
        RValue_free(&replaced);
        RValue status = SIM_GET(self, StatusMessage);
        RValue text = cache.hashToNewline(ctx, &status, 1);
        simtownText(ctx, baseX + 66, baseY + 415, text);
        RValue_free(&text);
        Instance* controller = VM_findInstanceByTarget(ctx, cache.controller);
        bool console = RValue_toBool(Instance_getSelfVar(global, cache.isConsole)) ||
            (controller != nullptr && RValue_toBool(SIM_GET(controller, gamepad_active)));
        RValue lang = Instance_getSelfVar(global, cache.lang);
        bool english = lang.type == RVALUE_STRING && lang.string != nullptr && strcmp(lang.string, "en") == 0;
        if (console) {
            RValue inputs = Instance_getSelfVar(global, cache.inputG);
            RValue args[] = { GMLArray_getOnArrayRef(&inputs, 4), RValue_makeBool(false) };
            RValue sprite = NativeScript_call(ctx, &cache.buttonSprite, "gml_Script_scr_getbuttonsprite", args, 2);
            Renderer_drawSpriteExt(renderer, RValue_toInt32(sprite), 0, baseX + 233 + (english ? 0 : -122),
                baseY + 391, 2, 2, 0, 0xFFFFFF, 1);
            RValue_free(&sprite);
            if (!english) simtownText(ctx, baseX + 66, baseY + 387, RValue_makeString("＊ "));
            text = simtownLocalize(ctx, "* Claim with", "obj_rouxls_simtown_slash_Draw_0_gml_103_0");
            simtownText(ctx, baseX + (english ? 66 : 140), baseY + 387, text);
            RValue_free(&text);
        } else {
            RValue index = RValue_makeReal(4);
            RValue input = NativeScript_call(ctx, &cache.inputName, "gml_Script_scr_get_input_name", &index, 1);
            RValue args[] = { RValue_makeString("* Claim with ~1!"), input,
                RValue_makeString("obj_rouxls_simtown_slash_Draw_0_gml_80_0") };
            text = NativeScript_call(ctx, &cache.substitute, "gml_Script_stringsetsubloc", args, 3);
            simtownText(ctx, baseX + 66, baseY + 387, text);
            RValue_free(&text);
            RValue_free(&input);
        }
        GMLReal x = SIM_REAL(self, CursorVisualX);
        if (runner->currentRoomIndex == cache.tunnel) {
            GMLCamera* camera = Runner_getCameraForView(runner, 0);
            x += (camera != nullptr ? (GMLReal)camera->viewX : -1) + 8;
        }
        simtownCursorPosition(ctx, cursor, BUILTIN_VAR_X, x);
        simtownCursorPosition(ctx, cursor, BUILTIN_VAR_Y, SIM_REAL(self, CursorVisualY));
    } else {
        simtownCursorPosition(ctx, cursor, BUILTIN_VAR_Y, -999);
    }
    if (SIM_CMP(SIM_REAL(self, flyaway), 1) == 0) {
        static const int32_t positions[][3] = {
            { 6, 2, 16 }, { 7, 2, 17 }, { 8, 2, 16 },
            { 7, 3, 18 }, { 8, 3, 15 }, { 9, 3, 19 },
        };
        for (size_t i = 0; i < sizeof(positions) / sizeof(positions[0]); ++i) {
            int32_t x = positions[i][0], y = positions[i][1];
            simtownSetCell(ctx, self, cache.tileHouseY, x, y,
                simtownCell(self, cache.tileHouseY, x, y) - positions[i][2]);
        }
    }
    *outResult = RValue_makeUndefined();
    return true;
}

void NativeChapter2RouxlsSimtownDraw_register(VMContext* ctx) {
    cache.enemy = cache.machine = cache.controller = cache.tunnel = -1;
    cache.houseSprite = cache.tileSprite = -1;
    for (uint32_t i = 0; i < ctx->dataWin->objt.count; ++i) {
        const GameObject* object = &ctx->dataWin->objt.objects[i];
        if (!object->present) continue;
        if (strcmp(object->name, "obj_rouxls_enemy") == 0) cache.enemy = (int32_t)i;
        else if (strcmp(object->name, "obj_thrashmachine") == 0) cache.machine = (int32_t)i;
        else if (strcmp(object->name, "obj_gamecontroller") == 0) cache.controller = (int32_t)i;
    }
    for (uint32_t i = 0; i < ctx->dataWin->sprt.count; ++i) {
        const Sprite* sprite = &ctx->dataWin->sprt.sprites[i];
        if (!sprite->present) continue;
        if (strcmp(sprite->name, "spr_acid_house") == 0) cache.houseSprite = (int32_t)i;
        else if (strcmp(sprite->name, "spr_simtown_tile") == 0) cache.tileSprite = (int32_t)i;
    }
    for (uint32_t i = 0; i < ctx->dataWin->room.count; ++i) {
        const char* name = ctx->dataWin->room.rooms[i].name;
        if (name != nullptr && strcmp(name, "room_dw_mansion_acid_tunnel_loop_rouxls") == 0)
            cache.tunnel = (int32_t)i;
    }
    cache.replaceAll = VM_findBuiltin(ctx, "string_replace_all");
    cache.hashToNewline = VM_findBuiltin(ctx, "string_hash_to_newline");
    cache.drawText = VM_findBuiltin(ctx, "draw_text");
    cache.stringValue = VM_findBuiltin(ctx, "string");
    if (cache.enemy < 0 || cache.machine < 0 || cache.controller < 0 || cache.tunnel < 0 ||
        cache.houseSprite < 0 || cache.tileSprite < 0 || cache.replaceAll == nullptr ||
        cache.hashToNewline == nullptr || cache.drawText == nullptr || cache.stringValue == nullptr ||
        !NativeScript_canCall(ctx, &cache.localize, "gml_Script_stringsetloc") ||
        !NativeScript_canCall(ctx, &cache.substitute, "gml_Script_stringsetsubloc") ||
        !NativeScript_canCall(ctx, &cache.drawFont, "gml_Script_scr_84_set_draw_font") ||
        !NativeScript_canCall(ctx, &cache.buttonSprite, "gml_Script_scr_getbuttonsprite") ||
        !NativeScript_canCall(ctx, &cache.inputName, "gml_Script_scr_get_input_name")) return;
#define RESOLVE_SELF(name) cache.name = NativeScript_getSelfVarID(ctx, #name);
    SIMTOWN_VARS(RESOLVE_SELF)
#undef RESOLVE_SELF
    cache.isConsole = NativeScript_getGlobalVarID(ctx, "is_console");
    cache.lang = NativeScript_getGlobalVarID(ctx, "lang");
    cache.inputG = NativeScript_getGlobalVarID(ctx, "input_g");
    VM_registerNativeScript(ctx, "gml_Object_obj_rouxls_simtown_Draw_0", rouxlsSimtownDraw);
}
