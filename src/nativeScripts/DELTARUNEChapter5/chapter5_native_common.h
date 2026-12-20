#ifndef _CINNAMON_CHAPTER5_NATIVE_COMMON_H_
#define _CINNAMON_CHAPTER5_NATIVE_COMMON_H_

#include "nativeScripts/DELTARUNEChapter3/chapter3_native_common.h"

#include "utils.h"
#include "gml_array.h"

#include <math.h>

static inline bool Chapter5_isGame(VMContext* ctx) {
    const char* title = ctx->dataWin->gen8.displayName;
    return title != nullptr && strcmp(title, "DELTARUNE Chapter 5") == 0;
}

static inline GMLReal Chapter5_loop(VMContext* ctx, GMLReal value, GMLReal range) {
    if (Chapter3_compare(ctx, range, 0) == 0) return value;
    GMLReal result = GMLReal_fmod(value, range);
    if (Chapter3_compare(ctx, value, 0) < 0) result += range;
    return result;
}

static inline GMLReal Chapter5_loopExt(VMContext* ctx, GMLReal value, GMLReal low, GMLReal high) {
    GMLReal range = high - low;
    if (Chapter3_compare(ctx, range, 0) == 0) return value;
    GMLReal amount = value - low;
    GMLReal result = GMLReal_fmod(amount, range);
    if (Chapter3_compare(ctx, amount, 0) < 0) result += range;
    return result + low;
}

static inline GMLReal Chapter5_roundToMultiple(VMContext* ctx, GMLReal value, GMLReal multiple) {
    if (Chapter3_compare(ctx, multiple, 0) == 0) return value;
    return GMLReal_bankersRound(value / multiple) * multiple;
}

static inline GMLReal Chapter5_mergeColor(GMLReal a, GMLReal b, GMLReal amount) {
    int32_t first = (int32_t)RValue_toColour(RValue_makeReal(a));
    int32_t second = (int32_t)RValue_toColour(RValue_makeReal(b));
    return (GMLReal)Color_lerp(first, second, (float)amount);
}

static inline GMLReal Chapter5_lerp(GMLReal a, GMLReal b, GMLReal t) {
    GMLReal result = a + (b - a) * t;
#ifdef USE_FLOAT_REALS
    if (result == a && a != b) result = GMLReal_nextafter(a, b);
#endif
    return result;
}

static inline GMLReal Chapter5_clamp(GMLReal value, GMLReal low, GMLReal high) {
    if (low > value) value = low;
    if (value > high) value = high;
    return value;
}

static inline GMLReal Chapter5_dsin(GMLReal degrees) {
    return GMLReal_sin(degrees * (M_PI / 180.0));
}

static inline GMLReal Chapter5_dcos(GMLReal degrees) {
    return GMLReal_cos(degrees * (M_PI / 180.0));
}

static inline GMLReal Chapter5_degtorad(GMLReal degrees) {
    return degrees * (M_PI / 180.0);
}

static inline GMLReal Chapter5_inverseLerp(VMContext* ctx, GMLReal a, GMLReal b, GMLReal value) {
    if (Chapter3_compare(ctx, b, a) == 0) return 0;
    return (value - a) / (b - a);
}

static inline int32_t Chapter5_findCode(VMContext* ctx, const char* name) {
    ptrdiff_t index = shgeti(ctx->codeIndexByName, (char*)name);
    return index >= 0 ? ctx->codeIndexByName[index].value : -1;
}

static inline void Chapter5_skipStruct(VMContext* ctx, int32_t constructorCode) {
    ctx->runner->nextInstanceId++;
    if (constructorCode >= 0) VM_getOrCreateStaticStruct(ctx, constructorCode);
}

static inline Instance* Chapter5_withFirst(VMContext* ctx, int32_t objectIndex) {
    Runner* runner = ctx->runner;
    if (0 > objectIndex || runner->dataWin->objt.count <= (uint32_t)objectIndex) return nullptr;
    Instance** source = runner->instancesByObject[objectIndex];
    int32_t count = 0;
    Instance* first = nullptr;
    Instance* last = nullptr;
    for (int32_t i = 0; i < (int32_t)arrlen(source); i++) {
        if (!source[i]->active) continue;
        if (first == nullptr) first = source[i];
        last = source[i];
        count++;
    }
    return count >= 3 ? last : first;
}

static inline Instance** Chapter5_withList(VMContext* ctx, int32_t objectIndex) {
    Runner* runner = ctx->runner;
    if (0 > objectIndex || runner->dataWin->objt.count <= (uint32_t)objectIndex) return nullptr;
    Instance** source = runner->instancesByObject[objectIndex];
    Instance** list = nullptr;
    for (int32_t i = 0; i < (int32_t)arrlen(source); i++) {
        if (source[i]->active) arrput(list, source[i]);
    }
    int32_t count = (int32_t)arrlen(list);
    if (count >= 3) {
        for (int32_t i = 0, j = count - 1; j > i; i++, j--) {
            Instance* swap = list[i];
            list[i] = list[j];
            list[j] = swap;
        }
    }
    return list;
}

static inline GMLReal Chapter5_platswapScale(VMContext* ctx, int32_t platswapObject, int32_t yscaleVar) {
    Instance* platswap = Chapter5_withFirst(ctx, platswapObject);
    if (platswap == nullptr) return 0;
    RValue scale = Instance_getSelfVar(platswap, yscaleVar);
    return scale.type == RVALUE_ARRAY ? RValue_toReal(GMLArray_get(scale.array, 0)) : RValue_toReal(scale);
}

static inline Instance* Chapter5_firstInstance(VMContext* ctx, int32_t objectIndex) {
    Runner* runner = ctx->runner;
    if (0 > objectIndex || runner->dataWin->objt.count <= (uint32_t)objectIndex) return nullptr;
    Instance** source = runner->instancesByObject[objectIndex];
    for (int32_t i = 0; i < (int32_t)arrlen(source); i++) {
        if (source[i]->active) return source[i];
    }
    return nullptr;
}

static inline int32_t Chapter5_withCollect(VMContext* ctx, int32_t objectIndex, Instance** out, int32_t capacity) {
    Runner* runner = ctx->runner;
    if (0 > objectIndex || runner->dataWin->objt.count <= (uint32_t)objectIndex) return 0;
    Instance** source = runner->instancesByObject[objectIndex];
    int32_t count = 0;
    for (int32_t i = 0; i < (int32_t)arrlen(source); i++) {
        if (!source[i]->active) continue;
        if (count >= capacity) return -1;
        out[count++] = source[i];
    }
    if (count >= 3) {
        for (int32_t i = 0, j = count - 1; j > i; i++, j--) {
            Instance* swap = out[i];
            out[i] = out[j];
            out[j] = swap;
        }
    }
    return count;
}

static inline void Chapter5_setReal(Instance* inst, int32_t varID, GMLReal value) {
    RValue* slot = IntRValueHashMap_getOrInsertUndefined(&inst->selfVars, varID);
    if (slot->type != RVALUE_REAL) RValue_free(slot);
    *slot = RValue_makeReal(value);
}

#endif /* _CINNAMON_CHAPTER5_NATIVE_COMMON_H_ */
