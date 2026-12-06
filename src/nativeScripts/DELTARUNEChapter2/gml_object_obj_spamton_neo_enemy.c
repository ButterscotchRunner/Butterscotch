#include "nativeScripts/native_runtime.h"

#include "gml_array.h"
#include "instance.h"
#include "runner.h"

static struct {
    int32_t actcon, endcon, balloonend, talked, talktimer, myself;
    int32_t canact, actactor, actname, actdesc, actcost;
    NativeCallBinding localize, menuSetup;
} cache;

static bool spamtonAlarm4(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    GMLReal actcon = RValue_toReal(Instance_getSelfVar(self, cache.actcon));
    Instance_setSelfVar(self, cache.actcon, RValue_makeReal(actcon + 1));
    *outResult = RValue_makeUndefined();
    return true;
}

static bool spamtonAlarm6(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    GMLReal epsilon = ctx->runner->mathEpsilon;
    GMLReal endcon = RValue_toReal(Instance_getSelfVar(self, cache.endcon));
    GMLReal balloonend = RValue_toReal(Instance_getSelfVar(self, cache.balloonend));
    if (NativeScript_compareReals(endcon, 0, epsilon) > 0) {
        if (NativeScript_compareReals(balloonend, 1, epsilon) == 0) {
            Instance_setSelfVar(self, cache.endcon, RValue_makeReal(4));
        } else {
            Instance_setSelfVar(self, cache.endcon, RValue_makeReal(2));
            Instance_setSelfVar(self, cache.talktimer, RValue_makeReal(0));
        }
    } else if (NativeScript_compareReals(balloonend, 1, epsilon) == 0) {
        Instance_setSelfVar(self, cache.talked, RValue_makeReal(1));
    } else {
        Instance_setSelfVar(self, cache.talked, RValue_makeReal(0.6));
        Instance_setSelfVar(self, cache.talktimer, RValue_makeReal(0));
    }
    *outResult = RValue_makeUndefined();
    return true;
}

static void setAction(VMContext* ctx, int32_t variable, int32_t row, int32_t column, RValue value) {
    RValue* outer = IntRValueHashMap_getOrInsertUndefined(&ctx->globalScopeInstance->selfVars, variable);
    RValue inner = GMLArray_getOnArrayRef(outer, row);
    VM_setArrayElement(ctx, outer, row, inner);
    VM_setArrayElement(ctx, GMLArray_slot(outer->array, row), column, value);
}

static bool spamtonOther11(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    int32_t row = RValue_toInt32(Instance_getSelfVar(self, cache.myself));
    setAction(ctx, cache.canact, row, 0, RValue_makeReal(1));
    setAction(ctx, cache.actactor, row, 0, RValue_makeReal(1));
    RValue args[] = { RValue_makeString(""),
        RValue_makeString("obj_spamton_neo_enemy_slash_Other_11_gml_7_0") };
    RValue name = NativeScript_call(ctx, &cache.localize, "gml_Script_stringsetloc", args, 2);
    setAction(ctx, cache.actname, row, 0, name);
    RValue_free(&name);
    setAction(ctx, cache.actdesc, row, 0, RValue_makeString(""));
    setAction(ctx, cache.actcost, row, 0, RValue_makeReal(0));
    for (int32_t i = 1; i < 3; ++i) {
        setAction(ctx, cache.canact, row, i, RValue_makeReal(0));
        setAction(ctx, cache.actactor, row, i, RValue_makeReal(0));
        setAction(ctx, cache.actname, row, i, RValue_makeString(""));
        setAction(ctx, cache.actdesc, row, i, RValue_makeString(""));
        setAction(ctx, cache.actcost, row, i, RValue_makeReal(0));
    }
    RValue result = NativeScript_call(ctx, &cache.menuSetup, "gml_Script_scr_spellmenu_setup", nullptr, 0);
    RValue_free(&result);
    *outResult = RValue_makeUndefined();
    return true;
}

void NativeChapter2SpamtonNeoEnemy_register(VMContext* ctx) {
    cache.actcon = NativeScript_getSelfVarID(ctx, "actcon");
    cache.endcon = NativeScript_getSelfVarID(ctx, "endcon");
    cache.balloonend = NativeScript_getSelfVarID(ctx, "balloonend");
    cache.talked = NativeScript_getSelfVarID(ctx, "talked");
    cache.talktimer = NativeScript_getSelfVarID(ctx, "talktimer");
    VM_registerNativeScript(ctx, "gml_Object_obj_spamton_neo_enemy_Alarm_4", spamtonAlarm4);
    VM_registerNativeScript(ctx, "gml_Object_obj_spamton_neo_enemy_Alarm_6", spamtonAlarm6);
    if (!NativeScript_canCall(ctx, &cache.localize, "gml_Script_stringsetloc") ||
        !NativeScript_canCall(ctx, &cache.menuSetup, "gml_Script_scr_spellmenu_setup")) return;
    cache.myself = NativeScript_getSelfVarID(ctx, "myself");
    cache.canact = NativeScript_getGlobalVarID(ctx, "canact");
    cache.actactor = NativeScript_getGlobalVarID(ctx, "actactor");
    cache.actname = NativeScript_getGlobalVarID(ctx, "actname");
    cache.actdesc = NativeScript_getGlobalVarID(ctx, "actdesc");
    cache.actcost = NativeScript_getGlobalVarID(ctx, "actcost");
    VM_registerNativeScript(ctx, "gml_Object_obj_spamton_neo_enemy_Other_11", spamtonOther11);
}
