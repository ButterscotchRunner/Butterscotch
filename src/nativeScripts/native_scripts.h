#ifndef _CINNAMON_NATIVE_SCRIPTS_H_
#define _CINNAMON_NATIVE_SCRIPTS_H_

#include "real_type.h"

#include <stdbool.h>
#include <stdint.h>

typedef struct VMContext VMContext;
struct RValue;

// Registers the native implementations shipped with the runner. Missing CODE entries are ignored,
// which keeps this safe for games that don't have native script compilations
void NativeScripts_registerAll(VMContext* ctx);

bool NativeChapter2_drawSpriteTiledArea(VMContext* ctx, int32_t index, int32_t frame,
    GMLReal originX, GMLReal originY, GMLReal x1, GMLReal y1, GMLReal x2, GMLReal y2,
    GMLReal scaleX, GMLReal scaleY, uint32_t color, float alpha);
bool NativeChapter2_regularBulletStep(VMContext* ctx, struct RValue* outResult);

#ifdef PLATFORM_3DS
struct Runner;
struct Instance;
bool NativeBattleback_getOpaqueDepth(struct Runner* runner, int32_t* depth);
bool NativeChapter2Battleback_getOpaqueDepth(struct Runner* runner, int32_t* depth);
bool NativeChapter2Battleback_isPausedObject(VMContext* ctx, int32_t objectIndex);
bool NativeChapter2Battleback_shouldSkipEvent(struct Runner* runner, struct Instance* instance,
    int32_t eventType, int32_t eventSubtype);
#endif

#endif /* _CINNAMON_NATIVE_SCRIPTS_H_ */
