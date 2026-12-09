#include "nativeScripts/native_runtime.h"

#include "instance.h"

#include <string.h>

static int32_t lang;

static bool english(VMContext* ctx) {
    Instance* global = ctx->globalScopeInstance;
    if (!IntRValueHashMap_contains(&global->selfVars, lang)) return true;
    RValue value = Instance_getSelfVar(global, lang);
    return value.type == RVALUE_STRING && value.string != nullptr && strcmp(value.string, "en") == 0;
}

static bool isEnglish(VMContext* ctx, RValue* outResult) {
    *outResult = RValue_makeBool(english(ctx));
    return true;
}

static bool stringSetLoc(VMContext* ctx, RValue* outResult) {
    if (!english(ctx) || ctx->currentCallFrame->scriptArgsCount < 2) return false;
    *outResult = NativeScript_getArgument(ctx, 0);
    return true;
}

void NativeChapter2StringSetLoc_register(VMContext* ctx) {
    lang = NativeScript_getGlobalVarID(ctx, "lang");
    VM_registerNativeScript(ctx, "gml_Script_is_english", isEnglish);
    VM_registerNativeScript(ctx, "gml_Script_stringsetloc", stringSetLoc);
}
