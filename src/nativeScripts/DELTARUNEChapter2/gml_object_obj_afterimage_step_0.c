#include "nativeScripts/native_runtime.h"

#include "instance.h"
#include "runner.h"

#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

static int32_t fadeSpeedVar;

static bool afterimageCreate(VMContext* ctx, RValue* outResult) {
    Instance_setSelfVar(ctx->currentCallFrame->self, fadeSpeedVar, RValue_makeReal(0.04));
    *outResult = RValue_makeUndefined();
    return true;
}

static bool afterimageStep(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    GMLReal fadeSpeed = RValue_toReal(Instance_getSelfVar(self, fadeSpeedVar));
    self->imageAlpha = (float)((GMLReal)self->imageAlpha - fadeSpeed);
    if (NativeScript_compareReals(self->imageAlpha, 0, ctx->runner->mathEpsilon) < 0)
        Runner_destroyInstance(ctx->runner, self, true);
    *outResult = RValue_makeUndefined();
    return true;
}

void NativeChapter2AfterimageStep_register(VMContext* ctx) {
    fadeSpeedVar = NativeScript_getSelfVarID(ctx, "fadeSpeed");
    VM_registerNativeScript(ctx, "gml_Object_obj_afterimage_Create_0", afterimageCreate);
    VM_registerNativeScript(ctx, "gml_Object_obj_afterimage_Step_0", afterimageStep);
}
