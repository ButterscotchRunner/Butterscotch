#include "nativeScripts/native_runtime.h"
#include "nativeScripts/native_scripts.h"

#include "instance.h"
#include "runner.h"

#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

#define LOOPING_TILE_VARS(X) \
    X(init) X(width) X(height) X(x_pos) X(y_pos) X(x_speed) X(y_speed) \
    X(x_scale) X(y_scale) X(room_wide) X(loop_vertical) X(color) X(alpha)

static struct {
#define DECLARE_ID(name) int32_t name;
    LOOPING_TILE_VARS(DECLARE_ID)
#undef DECLARE_ID
} cache;

#define TILE_REAL(name) RValue_toReal(Instance_getSelfVar(self, cache.name))
#define TILE_SET(name, value) Instance_setSelfVar(self, cache.name, RValue_makeReal((GMLReal)(value)))

static bool loopingTiledAreaDraw(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    if ((uint32_t)self->spriteIndex >= ctx->dataWin->sprt.count) return false;
    const Sprite* sprite = &ctx->dataWin->sprt.sprites[self->spriteIndex];
    GMLReal scaleX = TILE_REAL(x_scale);
    GMLReal scaleY = TILE_REAL(y_scale);
    if (!sprite->present || sprite->width <= 0 || sprite->height <= 0 ||
        scaleX <= 0 || scaleY <= 0) return false;

    GMLReal epsilon = ctx->runner->mathEpsilon;
    GMLReal width = TILE_REAL(width);
    GMLReal height = TILE_REAL(height);
    if (!RValue_toBool(Instance_getSelfVar(self, cache.init))) {
        TILE_SET(init, 1);
        if (NativeScript_compareReals(width, -1, epsilon) == 0)
            width = sprite->width * scaleX;
        if (NativeScript_compareReals(height, -1, epsilon) == 0)
            height = sprite->height * scaleY;
        TILE_SET(width, width);
        TILE_SET(height, height);
    }

    GMLCamera* camera = Runner_getCameraForView(ctx->runner, 0);
    GMLReal cameraX = camera != nullptr ? (GMLReal)camera->viewX : -1;
    GMLReal cameraY = camera != nullptr ? (GMLReal)camera->viewY : -1;
    GMLReal x = TILE_REAL(x_pos) + TILE_REAL(x_speed);
    GMLReal referenceX = RValue_toBool(Instance_getSelfVar(self, cache.room_wide)) ? 0 : cameraX;
    if (NativeScript_compareReals(x + width, referenceX, epsilon) < 0)
        x += width;
    if (NativeScript_compareReals(x - width, referenceX, epsilon) > 0)
        x -= width;
    TILE_SET(x_pos, x);
    GMLReal y = TILE_REAL(y_pos);
    GMLReal speedY = TILE_REAL(y_speed);
    if (NativeScript_compareReals(speedY, 0, epsilon) != 0) {
        y += speedY;
        if (NativeScript_compareReals(y + height, cameraY, epsilon) < 0)
            y += height;
        if (NativeScript_compareReals(y - height, cameraY, epsilon) > 0)
            y -= height;
        TILE_SET(y_pos, y);
    }

    int32_t frame = (int32_t)self->imageIndex;
    uint32_t color = RValue_toColour(Instance_getSelfVar(self, cache.color));
    float alpha = (float)TILE_REAL(alpha);
    NativeChapter2_drawSpriteTiledArea(ctx, self->spriteIndex, frame, x - width, y,
        x, y, (x - width) + width, y + height, scaleX, scaleY, color, alpha);
    NativeChapter2_drawSpriteTiledArea(ctx, self->spriteIndex, frame, x, y,
        x, y, x + width, y + height, scaleX, scaleY, color, alpha);
    NativeChapter2_drawSpriteTiledArea(ctx, self->spriteIndex, frame, x + width, y,
        x + width, y, x + width + width, y + height, scaleX, scaleY, color, alpha);
    if (RValue_toBool(Instance_getSelfVar(self, cache.loop_vertical))) {
        NativeChapter2_drawSpriteTiledArea(ctx, self->spriteIndex, frame, x, y - height,
            x, y - height, x + width, (y - height) + height, scaleX, scaleY, color, alpha);
        NativeChapter2_drawSpriteTiledArea(ctx, self->spriteIndex, frame, x, y + height,
            x, y + height, x + width, y + height + height, scaleX, scaleY, color, alpha);
        NativeChapter2_drawSpriteTiledArea(ctx, self->spriteIndex, frame, x - width, y - height,
            x - width, y - height, (x - width) + width, (y - height) + height, scaleX, scaleY, color, alpha);
        NativeChapter2_drawSpriteTiledArea(ctx, self->spriteIndex, frame, x - width, y + height,
            x - width, y + height, (x - width) + width, y + height + height, scaleX, scaleY, color, alpha);
        NativeChapter2_drawSpriteTiledArea(ctx, self->spriteIndex, frame, x + width, y - height,
            x + width, y - height, x + width + width, (y - height) + height, scaleX, scaleY, color, alpha);
        NativeChapter2_drawSpriteTiledArea(ctx, self->spriteIndex, frame, x + width, y + height,
            x + width, y + height, x + width + width, y + height + height, scaleX, scaleY, color, alpha);
    }
    *outResult = RValue_makeUndefined();
    return true;
}

void NativeChapter3LoopingTiledAreaDraw_register(VMContext* ctx) {
#define RESOLVE_SELF(name) cache.name = NativeScript_getSelfVarID(ctx, #name);
    LOOPING_TILE_VARS(RESOLVE_SELF)
#undef RESOLVE_SELF
    VM_registerNativeScript(ctx, "gml_Object_obj_looping_tiled_area_Draw_0", loopingTiledAreaDraw);
}
