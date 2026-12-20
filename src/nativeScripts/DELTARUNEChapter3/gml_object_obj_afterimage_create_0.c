#include "nativeScripts/native_runtime.h"

#include "instance.h"

static int32_t fadeSpeedVar;

static bool afterimageCreate(VMContext* ctx, RValue* outResult) {
    Instance_setSelfVar(ctx->currentCallFrame->self, fadeSpeedVar, RValue_makeReal(0.04));
    *outResult = RValue_makeUndefined();
    return true;
}

void NativeChapter3AfterimageCreate_register(VMContext* ctx) {
    fadeSpeedVar = NativeScript_getSelfVarID(ctx, "fadeSpeed");
    VM_registerNativeScript(ctx, "gml_Object_obj_afterimage_Create_0", afterimageCreate);
}
