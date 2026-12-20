#include "nativeScripts/native_runtime.h"

#include "gml_array.h"
#include "instance.h"
#include "renderer.h"
#include "stb_ds.h"
#include "runner.h"
#include "text_utils.h"

#include <string.h>

#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

#define CHARBOX_SELF_VARS(X) \
    X(c) X(havechar) X(hpcolor) X(charcolor) X(gc) X(xchunk) X(charpos) X(chartotal) \
    X(xx) X(yy) X(bp) X(bpoff) X(bcolor) X(mmy) X(btc) X(spare_glow) X(pacify_glow) \
    X(sglowi) X(b_offset) X(disablesusieralseiattack) X(name) X(flowerbuttonactive) \
    X(rouxlsgridenabled) X(rouxlsbuttoncount_y)

#define CHARBOX_GLOBAL_VARS(X) \
    X(charturn) X(myfight) X(bmenucoord) X(fighting) X(monster) X(mercymod) \
    X(monsterstatus) X(tension) X(encounterno) X(time) X(charselect) X(faceaction) \
    X(hpfont) X(hp) X(maxhp) X(chemg_sprite_map) X(chapter) X(interact) X(lang)

enum {
    CHARBOX_MMY_OWNER = 0x858838,
    CHARBOX_BTC_OWNER = 0x858839,
    CHARBOX_FIGHT = 0,
    CHARBOX_ACT,
    CHARBOX_TECH,
    CHARBOX_ITEM,
    CHARBOX_SPARE,
    CHARBOX_DEFEND,
    CHARBOX_KRIS_NAME,
    CHARBOX_SUSIE_NAME,
    CHARBOX_RALSEI_NAME,
    CHARBOX_NOELLE_NAME,
    CHARBOX_THRASH_NAME,
    CHARBOX_LOCAL_SPRITES,
};

static const char* const localizedSprites[CHARBOX_LOCAL_SPRITES] = {
    "spr_btfight", "spr_btact", "spr_bttech", "spr_btitem", "spr_btspare", "spr_btdefend",
    "spr_bnamekris", "spr_bnamesusie", "spr_bnameralsei", "spr_bnamenoelle", "spr_bnamethrash",
};

static struct {
#define DECLARE_ID(name) int32_t name;
    CHARBOX_SELF_VARS(DECLARE_ID)
    CHARBOX_GLOBAL_VARS(DECLARE_ID)
#undef DECLARE_ID
    int32_t heads[4], hpname, hpslash, thrashHead, boxingObject, rouxlsObject;
    int32_t boxingHeads[4], boxingDead, boxingHeadsprite;
    BuiltinFunc mapFind;
    NativeCallBinding selectionMatrix;
    bool chapter5;
    int32_t caterpillarObject, floweryEnemyObject, roomManObject, platswapObject, transitionYscale;
    int32_t floweryHead, floweryAct, soloFloweryRoom;
} cache;

typedef struct {
    VMContext* ctx;
    Instance* self;
    Instance* global;
    Renderer* renderer;
    GMLReal x, y, bp, bpoff, epsilon;
    Instance* boxing;
    bool boxingDead;
    bool haveFlowery, soloFlowery, roomMan;
    GMLReal floweryX, floweryY;
    unsigned resolvedSprites;
    int32_t sprites[CHARBOX_LOCAL_SPRITES];
} CharboxDraw;

#define CHARBOX_GET(inst, name) Instance_getSelfVar((inst), cache.name)
#define CHARBOX_REAL(inst, name) RValue_toReal(CHARBOX_GET(inst, name))
#define CHARBOX_SET(inst, name, value) Instance_setSelfVar((inst), cache.name, RValue_makeReal((GMLReal)(value)))

static GMLArray* charboxArray(RValue value) {
    return value.type == RVALUE_ARRAY ? value.array : nullptr;
}

static bool charboxEqual(RValue a, RValue b, GMLReal epsilon) {
    if (a.type == RVALUE_UNDEFINED || b.type == RVALUE_UNDEFINED) return a.type == b.type;
    return NativeScript_compareReals(RValue_toReal(a), RValue_toReal(b), epsilon) == 0;
}

static int32_t charboxXChunk(RValue partySize, RValue position, GMLReal epsilon) {
    if (charboxEqual(partySize, RValue_makeReal(3.0), epsilon)) {
        if (charboxEqual(position, RValue_makeReal(1.0), epsilon)) return 213;
        if (charboxEqual(position, RValue_makeReal(2.0), epsilon)) return 426;
    } else if (charboxEqual(partySize, RValue_makeReal(2.0), epsilon)) {
        if (charboxEqual(position, RValue_makeReal(0.0), epsilon)) return 108;
        if (charboxEqual(position, RValue_makeReal(1.0), epsilon)) return 322;
    } else if (charboxEqual(partySize, RValue_makeReal(1.0), epsilon) &&
        charboxEqual(position, RValue_makeReal(0.0), epsilon)) {
        return 213;
    }
    return 0;
}

static int32_t charboxLocalizedSprite(CharboxDraw* draw, int32_t slot) {
    unsigned bit = 1u << slot;
    if ((draw->resolvedSprites & bit) == 0) {
        RValue args[] = {
            CHARBOX_GET(draw->global, chemg_sprite_map),
            RValue_makeString(localizedSprites[slot]),
        };
        RValue result = cache.mapFind(draw->ctx, args, 2);
        draw->sprites[slot] = RValue_toInt32(result);
        RValue_free(&result);
        draw->resolvedSprites |= bit;
    }
    return draw->sprites[slot];
}

static void charboxRectangle(Renderer* renderer, GMLReal x1, GMLReal y1, GMLReal x2, GMLReal y2) {
    renderer->vtable->drawRectangle(renderer, (float)x1, (float)y1, (float)x2, (float)y2,
        renderer->drawColor, renderer->drawAlpha, false);
}

static void charboxDrawHP(CharboxDraw* draw, RValue value, GMLReal x, GMLReal y) {
    Renderer* renderer = draw->renderer;
    if (value.type == RVALUE_INT32 || value.type == RVALUE_REAL) {
        GMLReal number = RValue_toReal(value);
        if (number >= 0 && number <= 9999 && (GMLReal)(uint32_t)number == number) {
            uint32_t hp = (uint32_t)number;
            char digits[5];
            char* start = digits + sizeof(digits) - 1;
            *start = '\0';
            do {
                *--start = (char)('0' + hp % 10);
                hp /= 10;
            } while (hp != 0);
            renderer->vtable->drawText(renderer, start, (float)x, (float)y, 1.0f, 1.0f, 0.0f, -1.0f);
            return;
        }
    }

    PreprocessedText text = value.type == RVALUE_STRING
        ? TextUtils_preprocessGmlText(value.string != nullptr ? value.string : "")
        : (PreprocessedText){ .text = RValue_toString(value, draw->ctx->dataWin), .owning = true };
    renderer->vtable->drawText(renderer, text.text, (float)x, (float)y, 1.0f, 1.0f, 0.0f, -1.0f);
    PreprocessedText_free(text);
}

static GMLReal charboxUpdateOffset(CharboxDraw* draw, int32_t character, bool selected) {
    RValue* slot = IntRValueHashMap_getOrInsertUndefined(&draw->self->selfVars, cache.mmy);
    RValue previous = GMLArray_get(charboxArray(*slot), character);
    GMLReal offset = RValue_toReal(previous);
    GMLReal epsilon = draw->epsilon;
    bool literal = false;
    if (selected) {
        if (previous.type == RVALUE_UNDEFINED) return offset;
        bool moved = NativeScript_compareReals(offset, -32, epsilon) > 0;
        if (moved) {
            draw->ctx->currentArrayOwner = (void*)(intptr_t)CHARBOX_MMY_OWNER;
            offset -= 2;
        }
        if (NativeScript_compareReals(offset, -24, epsilon) > 0) offset -= 4;
        if (NativeScript_compareReals(offset, -16, epsilon) > 0) offset -= 6;
        if (NativeScript_compareReals(offset, -8, epsilon) > 0) offset -= 8;
        if (NativeScript_compareReals(offset, -32, epsilon) < 0) {
            offset = -64;
            literal = true;
        } else if (!moved) {
            return offset;
        }
    } else {
        draw->ctx->currentArrayOwner = (void*)(intptr_t)CHARBOX_MMY_OWNER;
        literal = previous.type == RVALUE_UNDEFINED || NativeScript_compareReals(offset, -14, epsilon) >= 0;
        offset = literal ? 0 : offset + 15;
    }
    bool integer = cache.chapter5 && (literal || previous.type == RVALUE_INT32);
    VM_setArrayElement(draw->ctx, slot, character, integer ? RValue_makeInt32((int32_t)offset) : RValue_makeReal(offset));
    return offset;
}

static RValue charboxFlag(bool value) {
    return cache.chapter5 ? RValue_makeInt32(value) : RValue_makeReal(value);
}

static int32_t charboxUpdateButtons(CharboxDraw* draw, bool selected, RValue turn) {
    int32_t button = -1;
    if (selected) {
        GMLArray* rows = charboxArray(CHARBOX_GET(draw->global, bmenucoord));
        GMLArray* row = charboxArray(GMLArray_get(rows, 0));
        button = RValue_toInt32(GMLArray_get(row, RValue_toInt32(turn)));
    }

    draw->ctx->currentArrayOwner = (void*)(intptr_t)CHARBOX_BTC_OWNER;
    RValue* slot = IntRValueHashMap_getOrInsertUndefined(&draw->self->selfVars, cache.btc);
    VM_setArrayElement(draw->ctx, slot, 4, charboxFlag(button == 4));
    for (int32_t i = 0; i < 4; ++i) {
        RValue_copyIntoSlot(GMLArray_slot(slot->array, i), charboxFlag(button == i));
    }
    if (selected && (uint32_t)button >= 5) {
        VM_setArrayElement(draw->ctx, slot, button, charboxFlag(true));
    }
    return button;
}

static void charboxFindGlow(CharboxDraw* draw, bool* spare, bool* pacify) {
    Instance* global = draw->global;
    GMLReal epsilon = draw->epsilon;
    GMLArray* monsters = charboxArray(CHARBOX_GET(global, monster));
    GMLArray* mercy = charboxArray(CHARBOX_GET(global, mercymod));
    GMLArray* status = charboxArray(CHARBOX_GET(global, monsterstatus));
    RValue tension = CHARBOX_GET(global, tension);
    bool canPacify = !charboxEqual(CHARBOX_GET(global, encounterno), RValue_makeReal(31.0), epsilon) &&
        tension.type != RVALUE_UNDEFINED;

    for (int32_t i = 0; i < 3; ++i) {
        if (!charboxEqual(GMLArray_get(monsters, i), RValue_makeReal(1.0), epsilon)) continue;
        RValue amount = GMLArray_get(mercy, i);
        if (amount.type != RVALUE_UNDEFINED &&
            NativeScript_compareReals(RValue_toReal(amount), 100, epsilon) >= 0) *spare = true;
        if (canPacify && charboxEqual(GMLArray_get(status, i), RValue_makeReal(1.0), epsilon)) *pacify = true;
    }
}

static Instance* charboxFirst(VMContext* ctx, int32_t objectIndex) {
    if (objectIndex < 0) return nullptr;
    Instance** instances = ctx->runner->instancesByObject[objectIndex];
    for (size_t i = 0; i < arrlenu(instances); ++i) {
        if (instances[i]->active) return instances[i];
    }
    return nullptr;
}

static int32_t charboxFloweryName(CharboxDraw* draw) {
    RValue lang = CHARBOX_GET(draw->global, lang);
    return lang.type == RVALUE_STRING && lang.string != nullptr && strcmp(lang.string, "ja") == 0 ? 5514 : 4069;
}

static void charboxDrawButtons(CharboxDraw* draw, int32_t character, int32_t button, GMLReal left,
    bool spare, bool pacify) {
    Renderer* renderer = draw->renderer;
    int32_t action = character == 0 ? CHARBOX_ACT : CHARBOX_TECH;
    const int32_t sprites[5] = {CHARBOX_FIGHT, action, CHARBOX_ITEM, CHARBOX_SPARE, CHARBOX_DEFEND};
    float y = (float)((485 - draw->bp) + draw->y);
    const int32_t iconOffset = 5;
    for (int32_t i = 0; i < 5; ++i) {
        int32_t sprite = charboxLocalizedSprite(draw, sprites[i]);
        int32_t frame = button == i;
        if (cache.chapter5 && i == 0 && charboxEqual(CHARBOX_GET(draw->self, disablesusieralseiattack), RValue_makeReal(1), draw->epsilon)) {
            RValue turn = CHARBOX_GET(draw->global, charturn);
            if (charboxEqual(turn, RValue_makeReal(1), draw->epsilon) || charboxEqual(turn, RValue_makeReal(2), draw->epsilon)) frame = 2;
        }
        if (cache.chapter5 && i == 1 && character == 0 && charboxEqual(CHARBOX_GET(draw->global, chapter), RValue_makeReal(5), draw->epsilon)) {
            Instance* flowery = charboxFirst(draw->ctx, cache.floweryEnemyObject);
            if (flowery != nullptr && charboxEqual(CHARBOX_GET(flowery, flowerbuttonactive), RValue_makeReal(1), draw->epsilon)) sprite = cache.floweryAct;
        }
        Renderer_drawSprite(renderer, sprite, frame, (float)(left + (15 + i * 35 + iconOffset)), y);
    }

    if (spare || pacify) {
        GMLReal time = CHARBOX_REAL(draw->global, time);
        float alpha = (float)((GMLReal)0.4 + GMLReal_sin(time / (GMLReal)6) * (GMLReal)0.4);
        if (spare) {
            Renderer_drawSpriteExt(renderer, draw->sprites[CHARBOX_SPARE], 2,
                (float)(left + 120 + iconOffset), y, 1.0f, 1.0f, 0.0f, 0xFFFFFFu, alpha);
        }
        if (pacify) {
            Renderer_drawSpriteExt(renderer, draw->sprites[CHARBOX_TECH], 2,
                (float)(left + 50 + iconOffset), y, 1.0f, 1.0f, 0.0f, 0xFFFFFFu, alpha);
        }
    }
}

static bool charboxDrawBoxingHead(CharboxDraw* draw, GMLReal chunk, GMLReal lower, GMLReal offset) {
    if (draw->boxing == nullptr) return false;

    int32_t head = RValue_toInt32(Instance_getSelfVar(draw->boxing, cache.boxingHeadsprite));
    for (int32_t i = 0; i < 4; ++i) {
        if (head != cache.boxingHeads[i]) continue;

        GMLReal x = draw->x + (i == 0 ? 41 : i == 3 ? 36 : 43) + chunk;
        float scale = i == 3 ? 1.6f : 2.0f;
        Renderer_drawSpriteExt(draw->renderer, cache.thrashHead, i == 0 ? 1 : i == 1 ? 3 : i == 2 ? 2 : 0,
            (float)x, (float)(lower + 8 + offset), scale, scale, 0.0f, 0xFFFFFFu, 1.0f);
        break;
    }
    Renderer_drawSprite(draw->renderer, charboxLocalizedSprite(draw, CHARBOX_THRASH_NAME), 0,
        (float)(draw->x + 51 + chunk), (float)(lower + 3 + offset));
    return true;
}

static void charboxDrawPanel(CharboxDraw* draw, int32_t character, RValue position, int32_t chunk,
    GMLReal offset, GMLReal bottom, uint32_t color, bool selected) {
    Renderer* renderer = draw->renderer;
    Instance* global = draw->global;
    GMLReal left = draw->x + chunk;
    GMLReal top = 480 - draw->bp;
    GMLReal lower = draw->bpoff + bottom;
    GMLReal epsilon = draw->epsilon;

    RValue select = CHARBOX_GET(global, charselect);
    renderer->drawColor = selected || charboxEqual(select, position, epsilon) ||
        charboxEqual(select, RValue_makeReal(3.0), epsilon) ? color : RValue_toColour(CHARBOX_GET(draw->self, bcolor));
    charboxRectangle(renderer, left, ((top - 3) + draw->y) + offset, left + 212, (top - 2) + draw->y);
    renderer->drawColor = 0;
    GMLReal innerTop = ((top - 1) + draw->y) + offset;
    charboxRectangle(renderer, left + 2, innerTop, left + 210, cache.chapter5 ? ((top + draw->y) + offset) + 33 : innerTop + 33);
    CHARBOX_SET(draw->self, b_offset, bottom);

    GMLArray* faces = charboxArray(CHARBOX_GET(global, faceaction));
    if (character == 0 && draw->soloFlowery) {
        Renderer_drawSprite(renderer, cache.floweryHead, RValue_toInt32(GMLArray_get(faces, RValue_toInt32(position))),
            (float)((draw->x + 13) + chunk), (float)((lower + offset) - 11));
        Renderer_drawSprite(renderer, charboxFloweryName(draw), 0, (float)((draw->x + 51) + chunk), (float)((lower + 3) + offset));
    } else if (character == 2 && draw->haveFlowery) {
        Renderer_drawSprite(renderer, charboxFloweryName(draw), 0, (float)(draw->floweryX + 41), (float)(draw->floweryY + 12));
        int32_t face = RValue_toInt32(GMLArray_get(faces, RValue_toInt32(position)));
        RValue faceValue = GMLArray_get(faces, RValue_toInt32(position));
        if (charboxEqual(faceValue, RValue_makeReal(0), draw->epsilon) || charboxEqual(faceValue, RValue_makeReal(5), draw->epsilon) ||
            charboxEqual(faceValue, RValue_makeReal(9), draw->epsilon))
            Renderer_drawSprite(renderer, cache.floweryHead, 0, (float)(draw->x + 240 + 198), (float)((lower + offset) - 11));
        else
            Renderer_drawSprite(renderer, cache.heads[character], face, (float)((draw->x + 13) + chunk), (float)(lower + offset));
    } else if (character != 0 || !charboxDrawBoxingHead(draw, chunk, lower, offset)) {
        int32_t frame = RValue_toInt32(GMLArray_get(faces, RValue_toInt32(position)));
        Renderer_drawSprite(renderer, cache.heads[character], frame,
            (float)((draw->x + 13) + chunk), (float)(lower + offset));
        int32_t name = charboxLocalizedSprite(draw, CHARBOX_KRIS_NAME + character);
        Renderer_drawSprite(renderer, name, 0, (float)((draw->x + 51) + chunk), (float)((lower + 3) + offset));
    }
    Renderer_drawSprite(renderer, cache.hpname, 0, (float)((draw->x + 109) + chunk), (float)((lower + 11) + offset));

    renderer->drawColor = 0xFFFFFFu;
    renderer->drawFont = RValue_toInt32(CHARBOX_GET(global, hpfont));
    RValue current = GMLArray_get(charboxArray(CHARBOX_GET(global, hp)), character + 1);
    RValue maximum = GMLArray_get(charboxArray(CHARBOX_GET(global, maxhp)), character + 1);
    bool floweryBar = draw->haveFlowery && (draw->soloFlowery || character == 2);
    if (floweryBar) {
        current = RValue_makeReal(999);
        maximum = RValue_makeReal(999);
    }
    if (draw->roomMan && character == 0) {
        maximum = RValue_makeReal(90);
        GMLReal hpValue = RValue_toReal(current);
        current = RValue_makeReal(hpValue < 90 ? hpValue : 90);
    }
    GMLReal hp = RValue_toReal(current);
    GMLReal max = RValue_toReal(maximum);
    GMLReal fraction = hp / max;
    if (NativeScript_compareReals(fraction, (GMLReal)0.25, epsilon) <= 0) renderer->drawColor = 0x00FFFFu;
    if (current.type != RVALUE_UNDEFINED && NativeScript_compareReals(hp, 0, epsilon) <= 0) renderer->drawColor = 0x0000FFu;

    renderer->drawHalign = 2;
    GMLReal textY = (lower - 2) + offset;
    charboxDrawHP(draw, draw->boxingDead ? RValue_makeReal(0) : current, (draw->x + 160) + chunk, textY);
    Renderer_drawSprite(renderer, cache.hpslash, 0, (float)((draw->x + 159) + chunk), (float)((lower - 4) + offset));
    charboxDrawHP(draw, maximum, (draw->x + 205) + chunk, textY);
    renderer->drawHalign = 0;
    renderer->drawColor = 0x000080u;
    GMLReal barY = (lower + 11) + offset;
    GMLReal barBottom = (lower + 19) + offset;
    charboxRectangle(renderer, (draw->x + 128) + chunk, barY, (draw->x + 203) + chunk, barBottom);
    if (current.type != RVALUE_UNDEFINED && maximum.type != RVALUE_UNDEFINED &&
        NativeScript_compareReals(hp, 0, epsilon) > 0 && NativeScript_compareReals(max, 0, epsilon) > 0) {
        if (floweryBar) {
            CHARBOX_SET(draw->self, charcolor, 189950);
            color = 189950;
        }
        renderer->drawColor = color;
        GMLReal fill = draw->boxingDead ? 0 : GMLReal_ceil(fraction * (GMLReal)75);
        charboxRectangle(renderer, (draw->x + 128) + chunk, barY, (left + 128) + fill, barBottom);
    }
}

static bool charboxDraw(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    Runner* runner = ctx->runner;
    if (self == nullptr || runner->renderer == nullptr) return false;
    Instance* global = ctx->globalScopeInstance;
    GMLReal epsilon = runner->mathEpsilon;
    if (!charboxEqual(CHARBOX_GET(global, fighting), RValue_makeReal(0), epsilon) ||
        RValue_toBool(CHARBOX_GET(self, rouxlsgridenabled)) ||
        RValue_toReal(CHARBOX_GET(self, rouxlsbuttoncount_y)) != 0 ||
        (cache.rouxlsObject >= 0 && VM_findInstanceByTarget(ctx, cache.rouxlsObject) != nullptr))
        return false;
    CharboxDraw draw = {
        .ctx = ctx, .self = self, .global = global, .renderer = runner->renderer,
        .x = CHARBOX_REAL(self, xx), .y = CHARBOX_REAL(self, yy),
        .bp = CHARBOX_REAL(self, bp), .bpoff = CHARBOX_REAL(self, bpoff), .epsilon = epsilon,
    };
    if (charboxEqual(CHARBOX_GET(global, chapter), RValue_makeReal(2), epsilon) && cache.boxingObject >= 0) {
        Instance** instances = runner->instancesByObject[cache.boxingObject];
        for (size_t i = 0; i < arrlenu(instances); ++i) {
            if (instances[i]->active && !instances[i]->destroyed) {
                draw.boxing = instances[i];
                draw.boxingDead = !charboxEqual(Instance_getSelfVar(draw.boxing, cache.boxingDead), RValue_makeReal(0), epsilon);
                break;
            }
        }
    }
    if (cache.chapter5) {
        if (cache.caterpillarObject >= 0) {
            int32_t base = Runner_pushInstancesOfObject(runner, cache.caterpillarObject);
            int32_t end = (int32_t)arrlen(runner->instanceSnapshots);
            for (int32_t i = base; end > i; i++) {
                Instance* caterpillar = runner->instanceSnapshots[i];
                if (!caterpillar->active) continue;
                RValue name = CHARBOX_GET(caterpillar, name);
                if (name.type == RVALUE_STRING && name.string != nullptr && strcmp(name.string, "flowery") == 0) draw.haveFlowery = true;
            }
            Runner_popInstanceSnapshot(runner, base);
        }
        draw.soloFlowery = draw.haveFlowery && runner->currentRoomIndex == cache.soloFloweryRoom;
        GMLCamera* camera = Runner_getCameraForView(runner, 0);
        draw.floweryX = (camera != nullptr ? (GMLReal)camera->viewX : -1) + 436;
        draw.floweryY = (draw.bpoff + 421) - CHARBOX_REAL(global, fighting) * 94;
        draw.roomMan = charboxFirst(ctx, cache.roomManObject) != nullptr;
    }
    GMLArray* present = charboxArray(CHARBOX_GET(self, havechar));
    GMLArray* positions = charboxArray(CHARBOX_GET(self, charpos));
    GMLArray* colors = charboxArray(CHARBOX_GET(self, hpcolor));
    RValue partySize = CHARBOX_GET(self, chartotal);
    RValue turn = CHARBOX_GET(global, charturn);
    RValue fighting = CHARBOX_GET(global, fighting);
    bool inBattle = charboxEqual(fighting, RValue_makeReal(1.0), epsilon);
    GMLReal bottom = inBattle ? 336 : charboxEqual(fighting, RValue_makeReal(0.0), epsilon) ? 430 : 480;
    if (cache.chapter5 && charboxEqual(fighting, RValue_makeReal(0.0), epsilon)) {
        GMLReal scale = 0;
        Instance* platswap = charboxFirst(ctx, cache.platswapObject);
        if (platswap != nullptr) {
            RValue yscale = CHARBOX_GET(platswap, transitionYscale);
            scale = RValue_toReal(GMLArray_get(charboxArray(yscale), 0));
        }
        bottom = 430 + (20 * scale) * !charboxEqual(CHARBOX_GET(global, interact), RValue_makeReal(5), epsilon);
    }
    bool spare = false, pacify = false;
    if (inBattle) charboxFindGlow(&draw, &spare, &pacify);

    for (int32_t c = 0; c < 4; ++c) {
        CHARBOX_SET(self, c, c);
        if (!charboxEqual(GMLArray_get(present, c), RValue_makeReal(1.0), epsilon)) continue;
        RValue tint = GMLArray_get(colors, c);
        Instance_setSelfVar(self, cache.charcolor, tint);
        Instance_setSelfVar(self, cache.gc, turn);
        RValue position = GMLArray_get(positions, c);
        int32_t chunk = charboxXChunk(partySize, position, epsilon);
        CHARBOX_SET(self, xchunk, chunk);
        bool selected = charboxEqual(turn, position, epsilon);
        GMLReal offset = charboxUpdateOffset(&draw, c, selected);
        if (selected && charboxEqual(CHARBOX_GET(global, myfight), RValue_makeReal(0.0), epsilon)) {
            RValue args[] = {RValue_makeReal(draw.x + chunk), RValue_makeReal((480 - draw.bp) + draw.y)};
            RValue result = NativeScript_call(ctx, &cache.selectionMatrix, "gml_Script_scr_selectionmatrix", args, 2);
            RValue_free(&result);
        }

        int32_t button = charboxUpdateButtons(&draw, selected, turn);
        if (inBattle) {
            bool canPacify = (c == 2 || c == 3 || (cache.chapter5 && c == 1)) && pacify &&
                NativeScript_compareReals(RValue_toReal(CHARBOX_GET(global, tension)), c == 3 ? 80 : c == 1 ? 160 : 40, epsilon) >= 0;
            CHARBOX_SET(self, spare_glow, spare);
            CHARBOX_SET(self, pacify_glow, canPacify);
            CHARBOX_SET(self, sglowi, 3);
            charboxDrawButtons(&draw, c, button, draw.x + chunk, selected && spare, selected && canPacify);
        }
        charboxDrawPanel(&draw, c, position, chunk, offset, bottom, RValue_toColour(tint), selected);
    }
    CHARBOX_SET(self, c, 4);
    *outResult = RValue_makeUndefined();
    return true;
}

static int32_t charboxSpriteID(const DataWin* dataWin, const char* name) {
    for (uint32_t i = 0; i < dataWin->sprt.count; ++i) {
        const Sprite* sprite = &dataWin->sprt.sprites[i];
        if (sprite->present && strcmp(sprite->name, name) == 0) return (int32_t)i;
    }
    return -1;
}

void NativeChapter3Charbox_register(VMContext* ctx) {
    const char* title = ctx->dataWin->gen8.displayName;
    if (title == nullptr) return;
    cache.chapter5 = strcmp(title, "DELTARUNE Chapter 5") == 0;
    if (strcmp(title, "DELTARUNE Chapter 3") != 0 ||
        !DataWin_isVersionAtLeast(ctx->dataWin, 2, 3, 1, 0)) return;

    cache.selectionMatrix = (NativeCallBinding)NATIVE_CALL_BINDING_INIT;
    cache.mapFind = VM_findBuiltin(ctx, "ds_map_find_value");
    if (cache.mapFind == nullptr ||
        !NativeScript_canCall(ctx, &cache.selectionMatrix, "gml_Script_scr_selectionmatrix") ||
        !VM_registerNativeScript(ctx, "gml_Script_scr_charbox", charboxDraw)) return;

#define RESOLVE_SELF(name) cache.name = NativeScript_getSelfVarID(ctx, #name);
#define RESOLVE_GLOBAL(name) cache.name = VM_getOrAllocateVarID(ctx, #name);
    CHARBOX_SELF_VARS(RESOLVE_SELF)
    CHARBOX_GLOBAL_VARS(RESOLVE_GLOBAL)
#undef RESOLVE_GLOBAL
#undef RESOLVE_SELF

    cache.heads[0] = charboxSpriteID(ctx->dataWin, "spr_headkris");
    cache.heads[1] = charboxSpriteID(ctx->dataWin, "spr_headsusie");
    cache.heads[2] = charboxSpriteID(ctx->dataWin, "spr_headralsei");
    cache.heads[3] = charboxSpriteID(ctx->dataWin, "spr_headnoelle");
    cache.thrashHead = charboxSpriteID(ctx->dataWin, "spr_headthrash");
    const char* boxingHeads[] = {"spr_bhero_head_a", "spr_bhero_head_b", "spr_bhero_head_c", "spr_bhero_head_d"};
    for (int32_t i = 0; i < 4; ++i) cache.boxingHeads[i] = charboxSpriteID(ctx->dataWin, boxingHeads[i]);
    cache.boxingObject = -1;
    cache.rouxlsObject = -1;
    cache.caterpillarObject = -1;
    cache.floweryEnemyObject = -1;
    cache.roomManObject = -1;
    cache.platswapObject = -1;
    for (uint32_t i = 0; i < ctx->dataWin->objt.count; ++i) {
        const GameObject* object = &ctx->dataWin->objt.objects[i];
        if (!object->present) continue;
        if (strcmp(object->name, "obj_rouxls_ch3_enemy") == 0) cache.rouxlsObject = (int32_t)i;
        if (strcmp(object->name, "o_boxingcontroller") == 0) cache.boxingObject = (int32_t)i;
        else if (strcmp(object->name, "obj_caterpillar_generic") == 0) cache.caterpillarObject = (int32_t)i;
        else if (strcmp(object->name, "obj_flowery_enemy") == 0) cache.floweryEnemyObject = (int32_t)i;
        else if (strcmp(object->name, "obj_room_man") == 0) cache.roomManObject = (int32_t)i;
        else if (strcmp(object->name, "obj_platswap") == 0) cache.platswapObject = (int32_t)i;
    }
    cache.soloFloweryRoom = -1;
    for (uint32_t i = 0; i < ctx->dataWin->room.count; ++i) {
        if (strcmp(ctx->dataWin->room.rooms[i].name, "room_dw_post_fountain_close") == 0) {
            cache.soloFloweryRoom = (int32_t)i;
            break;
        }
    }
    cache.transitionYscale = NativeScript_getSelfVarID(ctx, "__transition_yscale");
    cache.floweryHead = charboxSpriteID(ctx->dataWin, "spr_headflowery");
    cache.floweryAct = charboxSpriteID(ctx->dataWin, "spr_btact_flower");
    cache.boxingDead = NativeScript_getSelfVarID(ctx, "dead");
    cache.boxingHeadsprite = NativeScript_getSelfVarID(ctx, "headsprite");
    cache.hpname = charboxSpriteID(ctx->dataWin, "spr_hpname");
    cache.hpslash = charboxSpriteID(ctx->dataWin, "spr_hpslash");
}
