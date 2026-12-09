#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

#include "chapter5_native_common.h"

static struct {
    int32_t variable, varname, pointa, pointb, time, maxtime, target, init, easetype, easeinout;
    int32_t respectPlatPause, respectGlobalInteract, iscolor, isvector;
    int32_t pausePlat, fighting, interact, lerpvarRef, lerpvarRefOuter, lerpvarObject;
    Chapter3Builtin lerp, mergeColor, instanceExists;
    Chapter3InstanceCreator instanceCreate;
    Chapter3Builtin variableInstanceGet, variableInstanceSet, variableStructGet, variableStructSet;
    NativeCallBinding easeOut, easeIn, easeInOut;
} cache;

static bool lerpvarCreate(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    if (self == nullptr) return false;
    Instance_setSelfVar(self, cache.variable, RValue_makeReal(0));
    Instance_setSelfVar(self, cache.varname, RValue_makeString("variable"));
    Instance_setSelfVar(self, cache.pointa, RValue_makeReal(0));
    Instance_setSelfVar(self, cache.pointb, RValue_makeReal(0));
    Instance_setSelfVar(self, cache.time, RValue_makeReal(0));
    Instance_setSelfVar(self, cache.maxtime, RValue_makeReal(30));
    Instance_setSelfVar(self, cache.target, RValue_makeReal(-1));
    Instance_setSelfVar(self, cache.init, RValue_makeReal(0));
    Instance_setSelfVar(self, cache.easetype, RValue_makeReal(0));
    Instance_setSelfVar(self, cache.easeinout, RValue_makeString("out"));
    Instance_setSelfVar(self, cache.respectPlatPause, RValue_makeInt32(1));
    Instance_setSelfVar(self, cache.respectGlobalInteract, RValue_makeInt32(0));
    Instance_setSelfVar(self, cache.iscolor, RValue_makeInt32(0));
    Instance_setSelfVar(self, cache.isvector, RValue_makeInt32(0));
    *outResult = RValue_makeUndefined();
    return true;
}

static RValue lerpvarBlend(VMContext* ctx, bool color, RValue a, RValue b, GMLReal amount) {
    RValue args[] = { a, b, RValue_makeReal(amount) };
    return Chapter3_call(ctx, color ? &cache.mergeColor : &cache.lerp, args, 3);
}

static void lerpvarSet(VMContext* ctx, bool isStruct, RValue target, RValue varname, RValue value) {
    RValue args[] = { target, varname, value };
    Chapter3_callVoid(ctx, isStruct ? &cache.variableStructSet : &cache.variableInstanceSet, args, 3);
}

static bool lerpvarStep(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    if (self == nullptr) return false;
    Instance* global = ctx->globalScopeInstance;
    RValue pausePlat = Instance_getSelfVar(global, cache.pausePlat);
    if (pausePlat.type == RVALUE_UNDEFINED) return false;
    if (RValue_toBool(pausePlat) && RValue_toBool(Instance_getSelfVar(self, cache.respectPlatPause))) {
        RValue fighting = Instance_getSelfVar(global, cache.fighting);
        if (fighting.type == RVALUE_UNDEFINED) return false;
        if (!RValue_toBool(fighting)) {
            *outResult = RValue_makeUndefined();
            return true;
        }
    }
    if (RValue_toBool(Instance_getSelfVar(self, cache.isvector))) return false;
    *outResult = RValue_makeUndefined();

    bool color = RValue_toBool(Instance_getSelfVar(self, cache.iscolor));
    RValue target = Instance_getSelfVar(self, cache.target);
    bool isStruct = target.type == RVALUE_STRUCT;
    bool exists = isStruct;
    if (!exists) {
        RValue args[] = { target };
        exists = RValue_toBool(Chapter3_call(ctx, &cache.instanceExists, args, 1));
    }
    if (!exists) {
        Runner_destroyInstance(ctx->runner, self, true);
        return true;
    }

    if (Chapter3_compare(ctx, Chapter3_getReal(self, cache.init), 0) == 0) {
        if (Instance_getSelfVar(self, cache.pointa).type == RVALUE_STRING) {
            RValue args[] = { target, Instance_getSelfVar(self, cache.varname) };
            RValue value = Chapter3_call(ctx, isStruct ? &cache.variableStructGet : &cache.variableInstanceGet, args, 2);
            Instance_setSelfVar(self, cache.pointa, value);
            RValue_free(&value);
        }
        Instance_setSelfVar(self, cache.init, RValue_makeReal(1));
    }

    bool cont = true;
    if (Chapter3_compare(ctx, Chapter3_getReal(self, cache.respectGlobalInteract), 1) == 0 &&
        Chapter3_compare(ctx, Chapter3_getReal(global, cache.interact), 0) != 0)
        cont = false;
    if (cont) Instance_setSelfVar(self, cache.time, Chapter3_increment(Instance_getSelfVar(self, cache.time)));

    GMLReal t = Chapter3_getReal(self, cache.time) / Chapter3_getReal(self, cache.maxtime);
    RValue easetype = Instance_getSelfVar(self, cache.easetype);
    if (Chapter3_compare(ctx, RValue_toReal(easetype), 0) == 0) {
        RValue value = lerpvarBlend(ctx, color, Instance_getSelfVar(self, cache.pointa), Instance_getSelfVar(self, cache.pointb), t);
        lerpvarSet(ctx, isStruct, Instance_getSelfVar(self, cache.target), Instance_getSelfVar(self, cache.varname), value);
        RValue_free(&value);
    } else {
        static const char* const modes[] = { "out", "in", "inout" };
        static const char* const scripts[] = { "gml_Script_lerp_ease_out", "gml_Script_lerp_ease_in", "gml_Script_lerp_ease_inout" };
        NativeCallBinding* bindings[] = { &cache.easeOut, &cache.easeIn, &cache.easeInOut };
        for (int32_t i = 0; 3 > i; i++) {
            if (!Chapter3_isString(Instance_getSelfVar(self, cache.easeinout), modes[i])) continue;
            t = Chapter3_getReal(self, cache.time) / Chapter3_getReal(self, cache.maxtime);
            RValue easeArgs[] = { RValue_makeReal(0), RValue_makeReal(1), RValue_makeReal(t), Instance_getSelfVar(self, cache.easetype) };
            RValue eased = NativeScript_call(ctx, bindings[i], scripts[i], easeArgs, 4);
            RValue value = lerpvarBlend(ctx, color, Instance_getSelfVar(self, cache.pointa), Instance_getSelfVar(self, cache.pointb), RValue_toReal(eased));
            RValue_free(&eased);
            lerpvarSet(ctx, isStruct, Instance_getSelfVar(self, cache.target), Instance_getSelfVar(self, cache.varname), value);
            RValue_free(&value);
        }
    }

    if (Chapter3_compare(ctx, Chapter3_getReal(self, cache.time), Chapter3_getReal(self, cache.maxtime)) >= 0)
        Runner_destroyInstance(ctx->runner, self, true);
    return true;
}

static RValue createLerpvar(VMContext* ctx, RValue target, int32_t argOffset, int32_t argCount, bool color) {
    Instance* self = ctx->currentCallFrame->self;
    RValue id = Chapter3_instanceCreate(ctx, &cache.instanceCreate, RValue_makeReal(0), RValue_makeReal(0), RValue_makeReal((GMLReal)cache.lerpvarObject));
    Instance_setSelfVar(self, cache.lerpvarRef, id);
    Instance* lerpvar = Chapter3_resolveInstance(ctx->runner, id);
    if (lerpvar != nullptr) {
        Instance_setSelfVar(lerpvar, cache.target, target);
        Instance_setSelfVar(lerpvar, cache.varname, NativeScript_getArgument(ctx, argOffset));
        Instance_setSelfVar(lerpvar, cache.pointa, NativeScript_getArgument(ctx, argOffset + 1));
        Instance_setSelfVar(lerpvar, cache.pointb, NativeScript_getArgument(ctx, argOffset + 2));
        Instance_setSelfVar(lerpvar, cache.maxtime, NativeScript_getArgument(ctx, argOffset + 3));
        if (color) Instance_setSelfVar(lerpvar, cache.iscolor, RValue_makeInt32(1));
        if (argCount >= 5) Instance_setSelfVar(lerpvar, cache.easetype, NativeScript_getArgument(ctx, argOffset + 4));
        if (argCount >= 6) Instance_setSelfVar(lerpvar, cache.easeinout, NativeScript_getArgument(ctx, argOffset + 5));
    }
    return id;
}

static bool callerIsInstance(VMContext* ctx) {
    Instance* self = ctx->currentCallFrame->self;
    return self != nullptr && self != ctx->globalScopeInstance && self->objectIndex != STRUCT_OBJECT_INDEX;
}

static bool scrLerpOwn(VMContext* ctx, RValue* outResult, bool color) {
    int32_t argCount = ctx->currentCallFrame->scriptArgsCount;
    if (!callerIsInstance(ctx) || 4 > argCount) return false;
    Instance* self = ctx->currentCallFrame->self;
    RValue selfId = VMBuiltins_getVariable(ctx, self, BUILTIN_VAR_ID, "id", -1);
    // toby fox when i get you
    RValue id = createLerpvar(ctx, selfId, 0, argCount >= 6 ? 6 : 4, color);
    RValue_free(&selfId);
    Instance_setSelfVar(self, cache.lerpvarRefOuter, id);
    *outResult = id;
    return true;
}

static bool scrLerpInstance(VMContext* ctx, RValue* outResult, bool color) {
    int32_t argCount = ctx->currentCallFrame->scriptArgsCount;
    if (!callerIsInstance(ctx) || 5 > argCount) return false;
    *outResult = createLerpvar(ctx, NativeScript_getArgument(ctx, 0), 1, argCount - 1, color);
    return true;
}

static bool scrLerpvar(VMContext* ctx, RValue* outResult) { return scrLerpOwn(ctx, outResult, false); }
static bool scrLerpcol(VMContext* ctx, RValue* outResult) { return scrLerpOwn(ctx, outResult, true); }
static bool scrLerpvarInstance(VMContext* ctx, RValue* outResult) { return scrLerpInstance(ctx, outResult, false); }
static bool scrLerpcolInstance(VMContext* ctx, RValue* outResult) { return scrLerpInstance(ctx, outResult, true); }

void NativeChapter5Lerpvar_register(VMContext* ctx) {
    if (!Chapter5_isGame(ctx)) return;
    cache.lerpvarObject = Chapter3_findObject(ctx, "obj_lerpvar");
    if (cache.lerpvarObject < 0 || !Chapter3_bindInstanceCreate(ctx, &cache.instanceCreate)) return;
    if (!Chapter3_bindBuiltin(ctx, &cache.lerp, "lerp") ||
        !Chapter3_bindBuiltin(ctx, &cache.mergeColor, "merge_color") ||
        !Chapter3_bindBuiltin(ctx, &cache.instanceExists, "instance_exists") ||
        !Chapter3_bindBuiltin(ctx, &cache.variableInstanceGet, "variable_instance_get") ||
        !Chapter3_bindBuiltin(ctx, &cache.variableInstanceSet, "variable_instance_set") ||
        !Chapter3_bindBuiltin(ctx, &cache.variableStructGet, "variable_struct_get") ||
        !Chapter3_bindBuiltin(ctx, &cache.variableStructSet, "variable_struct_set")) return;
    cache.easeOut = (NativeCallBinding)NATIVE_CALL_BINDING_INIT;
    cache.easeIn = (NativeCallBinding)NATIVE_CALL_BINDING_INIT;
    cache.easeInOut = (NativeCallBinding)NATIVE_CALL_BINDING_INIT;
    if (!NativeScript_canCall(ctx, &cache.easeOut, "gml_Script_lerp_ease_out") ||
        !NativeScript_canCall(ctx, &cache.easeIn, "gml_Script_lerp_ease_in") ||
        !NativeScript_canCall(ctx, &cache.easeInOut, "gml_Script_lerp_ease_inout")) return;

#define SELF_VAR(field, name) cache.field = NativeScript_getSelfVarID(ctx, name);
    SELF_VAR(variable, "variable") SELF_VAR(varname, "varname") SELF_VAR(pointa, "pointa") SELF_VAR(pointb, "pointb")
    SELF_VAR(time, "time") SELF_VAR(maxtime, "maxtime") SELF_VAR(target, "target") SELF_VAR(init, "init")
    SELF_VAR(easetype, "easetype") SELF_VAR(easeinout, "easeinout") SELF_VAR(respectPlatPause, "respect_plat_pause")
    SELF_VAR(respectGlobalInteract, "respectglobalinteract") SELF_VAR(iscolor, "iscolor") SELF_VAR(isvector, "isvector")
#undef SELF_VAR
    cache.pausePlat = NativeScript_getGlobalVarID(ctx, "pause_plat");
    cache.fighting = NativeScript_getGlobalVarID(ctx, "fighting");
    cache.interact = NativeScript_getGlobalVarID(ctx, "interact");
    cache.lerpvarRef = NativeScript_getSelfVarID(ctx, "__lerpvar");
    cache.lerpvarRefOuter = NativeScript_getSelfVarID(ctx, "___lerpvar");

    VM_registerNativeScript(ctx, "gml_Object_obj_lerpvar_Create_0", lerpvarCreate);
    VM_registerNativeScript(ctx, "gml_Object_obj_lerpvar_Step_0", lerpvarStep);
    VM_registerNativeScript(ctx, "gml_Script_scr_lerpvar", scrLerpvar);
    VM_registerNativeScript(ctx, "gml_Script_scr_lerpcol", scrLerpcol);
    VM_registerNativeScript(ctx, "gml_Script_scr_lerpvar_instance", scrLerpvarInstance);
    VM_registerNativeScript(ctx, "gml_Script_scr_lerpcol_instance", scrLerpcolInstance);
}
