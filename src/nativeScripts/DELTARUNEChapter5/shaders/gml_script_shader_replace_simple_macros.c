#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

#include "../chapter5_native_common.h"

static struct {
    Chapter3Builtin shaderSet, shaderReset;
} cache;

static bool shaderSetHook(VMContext* ctx, RValue* outResult) {
    RValue shader = NativeScript_getArgument(ctx, 0);
    Chapter3_callVoid(ctx, &cache.shaderSet, &shader, 1);
    *outResult = RValue_makeUndefined();
    return true;
}

static bool shaderResetHook(VMContext* ctx, RValue* outResult) {
    Chapter3_callVoid(ctx, &cache.shaderReset, nullptr, 0);
    *outResult = RValue_makeUndefined();
    return true;
}

void NativeChapter5ShaderHooks_register(VMContext* ctx) {
    if (!Chapter5_isGame(ctx)) return;
    if (!Chapter3_bindBuiltin(ctx, &cache.shaderSet, "shader_set") ||
        !Chapter3_bindBuiltin(ctx, &cache.shaderReset, "shader_reset")) return;
    VM_registerNativeScript(ctx, "gml_Script_shader_replace_simple_set_hook", shaderSetHook);
    VM_registerNativeScript(ctx, "gml_Script_shader_replace_simple_reset_hook", shaderResetHook);
}
