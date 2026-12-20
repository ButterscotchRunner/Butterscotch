#include "nativeScripts/native_runtime.h"
#include "nativeScripts/native_scripts.h"

#include <math.h>

static bool tiledArea(VMContext* ctx, RValue* outResult) {
    if (ctx->currentCallFrame->scriptArgsCount < 10) return false;
    GMLReal arguments[10];
    for (int32_t i = 0; i < 10; ++i)
        arguments[i] = RValue_toReal(NativeScript_getArgument(ctx, i));
    if (!isfinite(arguments[1])) return false;
    uint32_t color = ctx->currentCallFrame->scriptArgsCount > 10 ?
        RValue_toColour(NativeScript_getArgument(ctx, 10)) : 0xFFFFFF;
    float alpha = ctx->currentCallFrame->scriptArgsCount > 11 ?
        RValue_toReal(NativeScript_getArgument(ctx, 11)) : 1;
    if (!NativeChapter2_drawSpriteTiledArea(ctx,
        RValue_toInt32(NativeScript_getArgument(ctx, 0)),
        RValue_toInt32(NativeScript_getArgument(ctx, 1)),
        arguments[2], arguments[3], arguments[4], arguments[5], arguments[6], arguments[7],
        arguments[8], arguments[9], color, alpha)) return false;
    *outResult = RValue_makeReal(0);
    return true;
}

static bool tiledAreaExtended(VMContext* ctx, RValue* outResult) {
    if (ctx->currentCallFrame->scriptArgsCount < 12) return false;
    return tiledArea(ctx, outResult);
}

void NativeChapter3TiledArea_register(VMContext* ctx) {
    (void)VM_registerNativeScript(ctx, "gml_Script_scr_draw_sprite_tiled_area", tiledArea);
    (void)VM_registerNativeScript(ctx, "gml_Script_draw_sprite_tiled_area", tiledAreaExtended);
}
