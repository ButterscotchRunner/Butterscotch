#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

#include "chapter5_native_common.h"

#include "gml_array.h"
#include "renderer.h"

enum {
    TOWER_CIRCUMFERENCE = 360,
    TOWER_HEIGHT = 360,
    TOWER_WIDTH = 120,
    TOWER_SCALING = 2,
    TOWER_RATIO = 3,
    TOWER_TINT = 10075033,
    TOWER_SEGMENT = 8,
};

static struct {
    int32_t enemyObject, orangeHeartObject, rotatingControllerObject, decorationObject, particleObject;
    int32_t climbRoom, debugRoom, vinesSprite, vinesDepthSprite;
    int32_t init, pillars, knockback, extraspin, rotation, height, partyHp, spin, finalSpin, halt, finalRise, rise;
    int32_t petals, spawner, petalCon, petalTimer, bonusPetals, camylast, dashstate, hitstop, hp;
    int32_t camUpdate, camy, finalheight, fixedPosition, towerSurface, towerFront, towerBack, finalSurface, layers;
    int32_t instanceI, shader, uRotation, uTexel, uHeight, uScale, uFace, uBlendCol, towerCol, outlineCol, brightness;
    int32_t scaleY, beatTimer, horizon, beat, siner;
    Chapter3Builtin surfaceExists, surfaceSetTarget, surfaceResetTarget, drawClearAlpha, drawSurfacePartExt;
    Chapter3Builtin drawSurfaceExt, shaderSetUniformF, shaderSetUniformI, gpuSetFog;
#ifdef PLATFORM_3DS
    Chapter3Builtin gpuSetAlphaTestEnable, gpuSetAlphaTestRef, gpuSetBlendEnable;
#endif
    NativeCallBinding setHook, resetHook;
} cache;

#define SELF(name) Chapter3_getReal(self, cache.name)
#define SET_SELF(name, value) Chapter3_setReal(self, cache.name, (value))

static bool instanceExists(VMContext* ctx, int32_t object) {
    return Chapter3_resolveInstance(ctx->runner, RValue_makeReal(object)) != nullptr;
}

static bool heartHitstop(VMContext* ctx) {
    Instance* heart = Chapter3_resolveInstance(ctx->runner, RValue_makeReal(cache.orangeHeartObject));
    return heart != nullptr && Chapter3_compare(ctx, Chapter3_getReal(heart, cache.hitstop), 0) > 0;
}

static GMLReal moveTowards(VMContext* ctx, GMLReal value, GMLReal target, GMLReal amount) {
    if (Chapter3_compare(ctx, value, target) == 0) return value;
    if (Chapter3_compare(ctx, value, target) > 0) return value - amount > target ? value - amount : target;
    return value + amount < target ? value + amount : target;
}

static bool towerStep(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    Runner* runner = ctx->runner;
    Instance* global = ctx->globalScopeInstance;
    if (self == nullptr || runner->currentRoomIndex == cache.debugRoom) return false;
    if (!RValue_toBool(Instance_getSelfVar(self, cache.init))) return false;

    bool enemy = instanceExists(ctx, cache.enemyObject);
    bool stopped = heartHitstop(ctx);
    bool climb = runner->currentRoomIndex == cache.climbRoom;
    bool petalBlock = climb || (enemy && Chapter3_compare(ctx, SELF(petalCon), 0) == 0);
    GMLReal camY = Chapter3_cameraY(runner);
    GMLReal frequency = 10;
    if (climb) {
        GMLReal remapped = Chapter5_lerp(9, 1, Chapter5_inverseLerp(ctx, 11000, 3000, camY));
        frequency = GMLReal_bankersRound(Chapter5_clamp(remapped, 1, 9)) * 10;
    }
    if (!stopped) {
        if (RValue_toBool(Instance_getSelfVar(self, cache.petals)) && Chapter3_compare(ctx, SELF(spawner), 4) >= 0) return false;
        GMLReal timer = SELF(petalTimer);
        if (petalBlock && (Chapter3_compare(ctx, timer, 40) <= 0 || climb) &&
            Chapter3_compare(ctx, GMLReal_fmod(timer, frequency), 0) == 0) return false;
    }

    Instance* pillars = Chapter3_resolveInstance(runner, Instance_getSelfVar(self, cache.pillars));
    if (pillars != nullptr && Chapter3_compare(ctx, RValue_toReal(Instance_getSelfVar(self, cache.pillars)), 0) > 0) {
        Chapter3_setBuiltin(ctx, pillars, BUILTIN_VAR_DEPTH, "depth", Chapter3_getBuiltin(ctx, self, BUILTIN_VAR_DEPTH, "depth") + 40);
    }

    if (Chapter3_compare(ctx, SELF(knockback), 0) != 0) {
        SET_SELF(knockback, moveTowards(ctx, SELF(knockback), 0, R(0.5) + (SELF(extraspin) / 20)));
    }

    SET_SELF(rotation, Chapter5_loop(ctx, SELF(rotation), 360));
    if (pillars != nullptr) {
        Instance_setSelfVar(pillars, cache.rotation, Instance_getSelfVar(self, cache.rotation));
        Instance_setSelfVar(pillars, cache.height, Instance_getSelfVar(self, cache.height));
    }

    if (enemy) {
        RValue hp = Instance_getSelfVar(global, cache.hp);
        if (hp.type != RVALUE_ARRAY) return false;
        GMLReal total = RValue_toReal(GMLArray_get(hp.array, 0)) + RValue_toReal(GMLArray_get(hp.array, 1)) +
            RValue_toReal(GMLArray_get(hp.array, 2));
        SET_SELF(partyHp, total);
        Instance* heart = Chapter3_resolveInstance(runner, RValue_makeReal(cache.orangeHeartObject));
        if (heart != nullptr && Chapter3_compare(ctx, Chapter3_getReal(heart, cache.dashstate), 2) >= 0) {
            SET_SELF(extraspin, 5);
        } else {
            SET_SELF(extraspin, moveTowards(ctx, SELF(extraspin), heart != nullptr ? 1 : 0, R(0.5)));
        }
    }

    *outResult = RValue_makeUndefined();
    if (stopped) return true;

    GMLReal knockback = SELF(knockback);
    GMLReal spinPlus = SELF(extraspin) + (knockback > -20 ? knockback : -20);
    SET_SELF(finalSpin, SELF(spin) + spinPlus);
    if (RValue_toBool(Instance_getSelfVar(self, cache.halt))) SET_SELF(finalSpin, 0);
    SET_SELF(rotation, SELF(rotation) + SELF(finalSpin));
    SET_SELF(finalRise, SELF(rise) * ((SELF(spin) / 2) + (spinPlus / 10)));
    SET_SELF(height, SELF(height) + SELF(finalRise));

    if (RValue_toBool(Instance_getSelfVar(self, cache.petals))) {
        Instance_setSelfVar(self, cache.spawner, Chapter3_increment(Instance_getSelfVar(self, cache.spawner)));
    }

    if (petalBlock) {
        SET_SELF(petalTimer, SELF(petalTimer) - 1);
        if (climb) {
            GMLReal maximum = GMLReal_fmod(SELF(petalTimer), 10);
            GMLReal difference = GMLReal_bankersRound((SELF(camylast) - camY) / 2);
            if (Chapter3_compare(ctx, difference, 20) >= 0) SET_SELF(bonusPetals, GMLReal_floor(difference / 10));
            SET_SELF(petalTimer, SELF(petalTimer) - Chapter5_clamp(difference, maximum - 9, maximum));
            SET_SELF(camylast, camY);
        }
    }
    return true;
}

static bool towerEndStep(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    if (self == nullptr) return false;
    Instance_setSelfVar(self, cache.camUpdate, RValue_makeInt32(0));
    *outResult = RValue_makeUndefined();
    return true;
}

static void callVoid(VMContext* ctx, const Chapter3Builtin* builtin, RValue* args, int32_t count) {
    Chapter3_callVoid(ctx, builtin, args, count);
}

#ifndef PLATFORM_3DS
static void setUniformF1(VMContext* ctx, int32_t var, GMLReal value) {
    RValue args[] = { Instance_getSelfVar(ctx->currentCallFrame->self, var), RValue_makeReal(value) };
    callVoid(ctx, &cache.shaderSetUniformF, args, 2);
}

static bool surfaceExists(VMContext* ctx, RValue surface) {
    RValue args[] = { surface };
    return Chapter3_callReal(ctx, &cache.surfaceExists, args, 1) != 0;
}
#endif

#ifdef PLATFORM_3DS
static uint32_t multiplyColor(uint32_t a, uint32_t b) {
    uint32_t result = 0;
    for (int32_t shift = 0; shift < 24; shift += 8) {
        uint32_t channel = (((a >> shift) & 0xFF) * ((b >> shift) & 0xFF) + 127) / 255;
        result |= channel << shift;
    }
    return result;
}

static GMLReal cylinderEdge(GMLReal position) {
    GMLReal left = (GMLReal)((TOWER_CIRCUMFERENCE / 2) - (TOWER_WIDTH / 2)) + (R(1) / TOWER_WIDTH);
    GMLReal uu = ((((left + position) / TOWER_CIRCUMFERENCE) * 2) - 1) * TOWER_RATIO;
    if (uu > 1) uu = 1;
    if (uu < -1) uu = -1;
    return uu;
}

static GMLReal cylinderColumn(GMLReal position, GMLReal rotation) {
    GMLReal cosine = GMLReal_acos(-cylinderEdge(position)) / R(3.14159265358979323846);
    return ((cosine / 2) - R(0.5) + rotation) * TOWER_CIRCUMFERENCE;
}

static void drawCylinderColumn(Renderer* renderer, int32_t sprite, int32_t frame, GMLReal source, GMLReal sourceWidth,
    GMLReal x, GMLReal width, GMLReal top, GMLReal finalheight, GMLReal yStart, GMLReal yEnd, uint32_t color) {
    GMLReal tile = 180;
    GMLReal y = yStart;
    GMLReal row = GMLReal_fmod(((y - top) - finalheight) / 2, tile);
    if (row < 0) row += tile;
    float xscale = (float)(width / sourceWidth);
    while (y < yEnd) {
        GMLReal rows = tile - row;
        GMLReal remaining = (yEnd - y) / 2;
        if (rows > remaining) rows = remaining;
        Renderer_drawSpritePartExt(renderer, sprite, frame, (float)source, (float)row, (float)sourceWidth, (float)rows,
            (float)x, (float)y, xscale, 2.0f, 0.0f, 0.0f, 0.0f, color, 1.0f);
        y += rows * 2;
        row = 0;
    }
}

static void drawCylinder(Renderer* renderer, int32_t sprite, int32_t frame, GMLReal mid, GMLReal top,
    GMLReal rotation, GMLReal finalheight, GMLReal yStart, GMLReal yEnd, uint32_t color) {
    GMLReal tile = 180;
    for (int32_t segment = 0; segment < TOWER_WIDTH; segment += TOWER_SEGMENT) {
        GMLReal first = cylinderColumn(segment, rotation);
        GMLReal last = cylinderColumn(segment + TOWER_SEGMENT, rotation);
        GMLReal x = mid - TOWER_WIDTH + (GMLReal)(segment * 2);
        GMLReal width = TOWER_SEGMENT * 2;
        if (last - first <= 0) continue;
        GMLReal tileIndex = GMLReal_floor(first / tile);
        GMLReal boundary = (tileIndex + 1) * tile;
        GMLReal start = first - (tileIndex * tile);
        if (last <= boundary) {
            drawCylinderColumn(renderer, sprite, frame, start, last - first, x, width, top, finalheight, yStart, yEnd, color);
        } else {
            GMLReal split = width * ((boundary - first) / (last - first));
            drawCylinderColumn(renderer, sprite, frame, start, boundary - first, x, split, top, finalheight, yStart, yEnd, color);
            drawCylinderColumn(renderer, sprite, frame, 0, last - boundary, x + split, width - split, top, finalheight, yStart, yEnd, color);
        }
    }
}

static void drawShadeBands(Renderer* renderer, GMLReal mid, GMLReal yStart, GMLReal yEnd, uint32_t color) {
    int32_t start = 0;
    GMLReal current = -1;
    for (int32_t strip = 0; strip <= TOWER_WIDTH; strip++) {
        GMLReal blend = 0;
        if (strip < TOWER_WIDTH) {
            GMLReal edge = GMLReal_fabs(cylinderEdge((GMLReal)strip + R(0.5)));
            blend = GMLReal_floor(((edge * edge * edge) / 2) * 10) / 10;
        }
        if (strip == TOWER_WIDTH || blend != current) {
            if (strip > 0 && current > 0) {
                float x1 = (float)(mid - TOWER_WIDTH + (GMLReal)(start * 2));
                float x2 = (float)(mid - TOWER_WIDTH + (GMLReal)(strip * 2)) - 1.0f;
                renderer->vtable->drawRectangle(renderer, x1, (float)yStart, x2, (float)yEnd, color, (float)current, false);
            }
            start = strip;
            current = blend;
        }
    }
}

static void towerDrawStrips(VMContext* ctx, Instance* self, GMLReal mid, GMLReal top) {
    Renderer* renderer = ctx->runner->renderer;
    GMLReal camY = Chapter3_cameraY(ctx->runner);
    GMLReal yStart = camY > top ? camY : top;
    GMLReal yEnd = camY + Chapter3_cameraHeight(ctx->runner);
    if (yEnd > top + (TOWER_HEIGHT * TOWER_SCALING)) yEnd = top + (TOWER_HEIGHT * TOWER_SCALING);
    GMLReal rotation = SELF(rotation) / 360;
    GMLReal finalheight = SELF(finalheight);
    uint32_t outline = RValue_toColour(Instance_getSelfVar(self, cache.outlineCol));
    uint32_t tower = RValue_toColour(Instance_getSelfVar(self, cache.towerCol));
    uint32_t tint = multiplyColor(RValue_toColour(Instance_getSelfVar(self, cache.brightness)), TOWER_TINT);

    renderer->vtable->drawRectangle(renderer, (float)(mid - TOWER_WIDTH - 2), (float)yStart,
        (float)(mid + TOWER_WIDTH + 1), (float)yEnd, outline, 1.0f, false);
    for (int32_t frame = 3; frame >= 1; frame--) {
        drawCylinder(renderer, cache.vinesSprite, frame, mid, top, rotation, finalheight, yStart, yEnd, tint);
    }

    RValue on[] = { RValue_makeInt32(1) };
    RValue off[] = { RValue_makeInt32(0) };
    RValue reference[] = { RValue_makeReal(25) };
    callVoid(ctx, &cache.gpuSetAlphaTestEnable, on, 1);
    callVoid(ctx, &cache.gpuSetAlphaTestRef, reference, 1);
    callVoid(ctx, &cache.gpuSetBlendEnable, off, 1);
    drawCylinder(renderer, cache.vinesDepthSprite, 0, mid, top, rotation, finalheight, yStart, yEnd, tint);
    callVoid(ctx, &cache.gpuSetBlendEnable, on, 1);
    callVoid(ctx, &cache.gpuSetAlphaTestEnable, off, 1);
    RValue zero[] = { RValue_makeReal(0) };
    callVoid(ctx, &cache.gpuSetAlphaTestRef, zero, 1);

    drawShadeBands(renderer, mid, yStart, yEnd, tower);
}
#endif

static bool towerDraw(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    Runner* runner = ctx->runner;
    if (self == nullptr) return false;
#ifndef PLATFORM_3DS
    if (runner->currentRoomIndex == cache.debugRoom) return false;
    RValue surfaces = Instance_getSelfVar(self, cache.towerSurface);
    if (surfaces.type != RVALUE_ARRAY || !surfaceExists(ctx, GMLArray_get(surfaces.array, 0)) ||
        !surfaceExists(ctx, Instance_getSelfVar(self, cache.towerFront)) ||
        !surfaceExists(ctx, Instance_getSelfVar(self, cache.towerBack)) ||
        !surfaceExists(ctx, Instance_getSelfVar(self, cache.finalSurface))) return false;
#endif

    if (!RValue_toBool(Instance_getSelfVar(self, cache.camUpdate))) {
        SET_SELF(camy, Chapter3_cameraY(runner));
        SET_SELF(finalheight, GMLReal_bankersRound(SELF(height) - (SELF(camy) / 2)));
        Instance_setSelfVar(self, cache.camUpdate, RValue_makeInt32(1));
    }

    GMLReal mid = RValue_toBool(Instance_getSelfVar(self, cache.fixedPosition)) ? 320 : Chapter3_getBuiltin(ctx, self, BUILTIN_VAR_X, "x");
    GMLReal top = Chapter3_cameraY(runner) - 120;

    SET_SELF(scaleY, R(0.5));
    Instance_setSelfVar(self, cache.beatTimer, Chapter3_increment(Instance_getSelfVar(self, cache.beatTimer)));
    SET_SELF(horizon, R(0.35));
    SET_SELF(scaleY, 0);
    if (Chapter3_compare(ctx, SELF(beat), 0) > 0) SET_SELF(beat, SELF(beat) - R(0.2));

#ifdef PLATFORM_3DS
    towerDrawStrips(ctx, self, mid, top);
#else
    GMLReal left = (GMLReal)((TOWER_CIRCUMFERENCE / 2) - (TOWER_WIDTH / 2)) + (R(1) / TOWER_WIDTH);
    GMLReal midmid = (GMLReal)(TOWER_WIDTH / 2) * TOWER_SCALING;
    GMLReal thickness = R(2) / (TOWER_WIDTH * TOWER_SCALING);
    GMLReal rotation = SELF(rotation) / 360;
    RValue shaderArgs[] = { Instance_getSelfVar(self, cache.shader) };
    RValue result = NativeScript_call(ctx, &cache.setHook, "gml_Script_shader_replace_simple_set_hook", shaderArgs, 1);
    RValue_free(&result);
    setUniformF1(ctx, cache.uRotation, Chapter5_loop(ctx, rotation + R(0.5), 1));
    RValue texelArgs[] = { Instance_getSelfVar(self, cache.uTexel), RValue_makeReal(TOWER_CIRCUMFERENCE), RValue_makeReal(TOWER_HEIGHT) };
    callVoid(ctx, &cache.shaderSetUniformF, texelArgs, 3);
    setUniformF1(ctx, cache.uHeight, SELF(finalheight) / TOWER_HEIGHT / TOWER_SCALING);
    setUniformF1(ctx, cache.uScale, TOWER_RATIO);
    RValue faceArgs[] = { Instance_getSelfVar(self, cache.uFace), RValue_makeReal(0) };
    callVoid(ctx, &cache.shaderSetUniformI, faceArgs, 2);
    uint32_t towerCol = RValue_toColour(Instance_getSelfVar(self, cache.towerCol));
    RValue blendArgs[] = {
        Instance_getSelfVar(self, cache.uBlendCol), RValue_makeReal((GMLReal)(towerCol & 0xFF) / 255),
        RValue_makeReal((GMLReal)((towerCol >> 8) & 0xFF) / 255), RValue_makeReal((GMLReal)((towerCol >> 16) & 0xFF) / 255),
    };
    callVoid(ctx, &cache.shaderSetUniformF, blendArgs, 4);

    int32_t layers = RValue_toInt32(Instance_getSelfVar(self, cache.layers));
    GMLReal scaleY = SELF(scaleY);
    GMLReal horizon = SELF(horizon);
    RValue brightness = Instance_getSelfVar(self, cache.brightness);
    RValue backArgs[] = { Instance_getSelfVar(self, cache.towerBack) };
    callVoid(ctx, &cache.surfaceSetTarget, backArgs, 1);
    RValue clearArgs[] = { RValue_makeReal(0), RValue_makeReal(0) };
    callVoid(ctx, &cache.drawClearAlpha, clearArgs, 2);
    for (int32_t i = 0; i < layers; i++) {
        GMLReal scale = TOWER_SCALING - (i * thickness);
        GMLReal yscale = Chapter5_lerp(TOWER_SCALING, scale, scaleY);
        GMLReal ypos = GMLReal_bankersRound(TOWER_HEIGHT * (TOWER_SCALING - scale) * scaleY * horizon);
        RValue args[] = {
            GMLArray_get(surfaces.array, i), RValue_makeReal(left), RValue_makeReal(0), RValue_makeReal(TOWER_WIDTH),
            RValue_makeReal(TOWER_HEIGHT), RValue_makeReal(midmid - ((GMLReal)(TOWER_WIDTH / 2) * scale)), RValue_makeReal(ypos),
            RValue_makeReal(scale), RValue_makeReal(yscale), brightness, RValue_makeReal(1),
        };
        callVoid(ctx, &cache.drawSurfacePartExt, args, 11);
    }
    SET_SELF(instanceI, layers);
    callVoid(ctx, &cache.surfaceResetTarget, nullptr, 0);
    RValue frontArgs[] = { Instance_getSelfVar(self, cache.towerFront) };
    callVoid(ctx, &cache.surfaceSetTarget, frontArgs, 1);
    callVoid(ctx, &cache.drawClearAlpha, clearArgs, 2);
    setUniformF1(ctx, cache.uRotation, rotation);
    faceArgs[1] = RValue_makeReal(1);
    callVoid(ctx, &cache.shaderSetUniformI, faceArgs, 2);
    for (int32_t i = layers - 1; i >= 0; i--) {
        GMLReal scale = TOWER_SCALING - (i * thickness);
        GMLReal yscale = Chapter5_lerp(TOWER_SCALING, scale, scaleY);
        GMLReal ypos = TOWER_HEIGHT * (TOWER_SCALING - scale) * scaleY * horizon;
        RValue args[] = {
            GMLArray_get(surfaces.array, i), RValue_makeReal(left), RValue_makeReal(0), RValue_makeReal(TOWER_WIDTH),
            RValue_makeReal(TOWER_HEIGHT), RValue_makeReal(midmid - ((GMLReal)(TOWER_WIDTH / 2) * scale)), RValue_makeReal(ypos),
            RValue_makeReal(scale), RValue_makeReal(yscale), brightness, RValue_makeReal(1),
        };
        callVoid(ctx, &cache.drawSurfacePartExt, args, 11);
    }
    callVoid(ctx, &cache.surfaceResetTarget, nullptr, 0);
    result = NativeScript_call(ctx, &cache.resetHook, "gml_Script_shader_replace_simple_reset_hook", nullptr, 0);
    RValue_free(&result);

    RValue outline = Instance_getSelfVar(self, cache.outlineCol);
    RValue fogOn[] = { RValue_makeInt32(1), outline, RValue_makeReal(0), RValue_makeReal(1) };
    callVoid(ctx, &cache.gpuSetFog, fogOn, 4);
    RValue front = Instance_getSelfVar(self, cache.towerFront);
    RValue back = Instance_getSelfVar(self, cache.towerBack);
    struct { RValue surface; GMLReal x, xscale; } outlines[] = {
        { front, mid - TOWER_WIDTH - 2, 1 }, { front, (mid - TOWER_WIDTH) + 2, 1 },
        { back, (mid + TOWER_WIDTH) - 2, -1 }, { back, mid + TOWER_WIDTH + 2, -1 },
    };
    for (int32_t i = 0; i < 4; i++) {
        RValue args[] = {
            outlines[i].surface, RValue_makeReal(outlines[i].x), RValue_makeReal(top), RValue_makeReal(outlines[i].xscale),
            RValue_makeReal(1), RValue_makeReal(0), outline, RValue_makeReal(1),
        };
        callVoid(ctx, &cache.drawSurfaceExt, args, 8);
    }
    RValue fogOff[] = { RValue_makeInt32(0), outline, RValue_makeReal(0), RValue_makeReal(1) };
    callVoid(ctx, &cache.gpuSetFog, fogOff, 4);
    RValue backDraw[] = {
        back, RValue_makeReal(mid + TOWER_WIDTH), RValue_makeReal(top), RValue_makeReal(-1), RValue_makeReal(1),
        RValue_makeReal(0), RValue_makeReal(16777215), RValue_makeReal(1),
    };
    callVoid(ctx, &cache.drawSurfaceExt, backDraw, 8);
    RValue frontDraw[] = {
        front, RValue_makeReal(mid - TOWER_WIDTH), RValue_makeReal(top), RValue_makeReal(1), RValue_makeReal(1),
        RValue_makeReal(0), RValue_makeReal(16777215), RValue_makeReal(1),
    };
    callVoid(ctx, &cache.drawSurfaceExt, frontDraw, 8);
#endif

    if (!heartHitstop(ctx)) Instance_setSelfVar(self, cache.siner, Chapter3_increment(Instance_getSelfVar(self, cache.siner)));
    *outResult = RValue_makeUndefined();
    return true;
}

static int32_t findRoom(VMContext* ctx, const char* name) {
    for (uint32_t i = 0; i < ctx->dataWin->room.count; i++) {
        const char* roomName = ctx->dataWin->room.rooms[i].name;
        if (roomName != nullptr && strcmp(roomName, name) == 0) return (int32_t)i;
    }
    return -1;
}

void NativeChapter5FloweryTowery_register(VMContext* ctx) {
    if (!Chapter5_isGame(ctx)) return;
    cache.enemyObject = Chapter3_findObject(ctx, "obj_flowery_enemy");
    cache.orangeHeartObject = Chapter3_findObject(ctx, "obj_orangeheart");
    cache.climbRoom = findRoom(ctx, "room_dw_fcastle_flowerclimb");
    cache.debugRoom = findRoom(ctx, "room_plat_lab");
    cache.vinesSprite = Chapter3_findSprite(ctx, "spr_towery_vines");
    cache.vinesDepthSprite = Chapter3_findSprite(ctx, "spr_towery_vines_depth");
    if (cache.enemyObject < 0 || cache.orangeHeartObject < 0 || cache.climbRoom < 0 || cache.vinesSprite < 0 ||
        cache.vinesDepthSprite < 0) return;
    if (!Chapter3_bindBuiltin(ctx, &cache.surfaceExists, "surface_exists") ||
        !Chapter3_bindBuiltin(ctx, &cache.surfaceSetTarget, "surface_set_target") ||
        !Chapter3_bindBuiltin(ctx, &cache.surfaceResetTarget, "surface_reset_target") ||
        !Chapter3_bindBuiltin(ctx, &cache.drawClearAlpha, "draw_clear_alpha") ||
        !Chapter3_bindBuiltin(ctx, &cache.drawSurfacePartExt, "draw_surface_part_ext") ||
        !Chapter3_bindBuiltin(ctx, &cache.drawSurfaceExt, "draw_surface_ext") ||
        !Chapter3_bindBuiltin(ctx, &cache.shaderSetUniformF, "shader_set_uniform_f") ||
        !Chapter3_bindBuiltin(ctx, &cache.shaderSetUniformI, "shader_set_uniform_i") ||
        !Chapter3_bindBuiltin(ctx, &cache.gpuSetFog, "gpu_set_fog")) return;
#ifdef PLATFORM_3DS
    if (!Chapter3_bindBuiltin(ctx, &cache.gpuSetAlphaTestEnable, "gpu_set_alphatestenable") ||
        !Chapter3_bindBuiltin(ctx, &cache.gpuSetAlphaTestRef, "gpu_set_alphatestref") ||
        !Chapter3_bindBuiltin(ctx, &cache.gpuSetBlendEnable, "gpu_set_blendenable")) return;
#endif
    cache.setHook = (NativeCallBinding)NATIVE_CALL_BINDING_INIT;
    cache.resetHook = (NativeCallBinding)NATIVE_CALL_BINDING_INIT;
    if (!NativeScript_canCall(ctx, &cache.setHook, "gml_Script_shader_replace_simple_set_hook") ||
        !NativeScript_canCall(ctx, &cache.resetHook, "gml_Script_shader_replace_simple_reset_hook")) return;

#define SELF_VAR(field, name) cache.field = NativeScript_getSelfVarID(ctx, name);
    SELF_VAR(init, "init") SELF_VAR(pillars, "pillars") SELF_VAR(knockback, "knockback") SELF_VAR(extraspin, "extraspin")
    SELF_VAR(rotation, "rotation") SELF_VAR(height, "height") SELF_VAR(partyHp, "party_hp") SELF_VAR(spin, "spin")
    SELF_VAR(finalSpin, "final_spin") SELF_VAR(halt, "halt") SELF_VAR(finalRise, "final_rise") SELF_VAR(rise, "rise")
    SELF_VAR(petals, "petals") SELF_VAR(spawner, "spawner") SELF_VAR(petalCon, "petal_con")
    SELF_VAR(petalTimer, "petal_timer") SELF_VAR(bonusPetals, "bonus_petals") SELF_VAR(camylast, "camylast")
    SELF_VAR(dashstate, "dashstate") SELF_VAR(hitstop, "hitstop") SELF_VAR(camUpdate, "cam_update") SELF_VAR(camy, "camy")
    SELF_VAR(finalheight, "finalheight") SELF_VAR(fixedPosition, "fixed_position") SELF_VAR(towerSurface, "tower_surface")
    SELF_VAR(towerFront, "tower_front") SELF_VAR(towerBack, "tower_back") SELF_VAR(finalSurface, "final_surface")
    SELF_VAR(layers, "layers") SELF_VAR(instanceI, "i") SELF_VAR(shader, "shader") SELF_VAR(uRotation, "u_rotation")
    SELF_VAR(uTexel, "u_texel") SELF_VAR(uHeight, "u_height") SELF_VAR(uScale, "u_scale") SELF_VAR(uFace, "u_face")
    SELF_VAR(uBlendCol, "u_blendCol") SELF_VAR(towerCol, "towerCol") SELF_VAR(outlineCol, "outlineCol")
    SELF_VAR(brightness, "brightness") SELF_VAR(scaleY, "scale_y") SELF_VAR(beatTimer, "beat_timer")
    SELF_VAR(horizon, "horizon") SELF_VAR(beat, "beat") SELF_VAR(siner, "siner")
#undef SELF_VAR
    cache.hp = VM_getOrAllocateVarID(ctx, "hp");
    VM_registerNativeScript(ctx, "gml_Object_obj_flowery_towery_Step_0", towerStep);
    VM_registerNativeScript(ctx, "gml_Object_obj_flowery_towery_Step_2", towerEndStep);
    VM_registerNativeScript(ctx, "gml_Object_obj_flowery_towery_Draw_0", towerDraw);
}
