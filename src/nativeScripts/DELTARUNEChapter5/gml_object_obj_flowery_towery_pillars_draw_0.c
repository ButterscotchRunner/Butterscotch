#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

#include "chapter5_native_common.h"

#include "renderer.h"

#include "gml_array.h"

enum {
    PILLAR_WHITE = 16777215,
    PILLAR_BLACK = 0,
    PILLAR_ORANGE = 4235519,
    PILLAR_GRAY = 8421504,
    PILLAR_DARK_GREEN = 71936,
    PILLAR_GOLD = 2595278,
    PILLAR_CLIMB_LIGHT = 16744053,
    PILLAR_CLIMB_DARK = 8198418,
};

static struct {
    int32_t towerObject, enemyObject, particleObject, borderObject, climbRoom;
    int32_t pillarSmall, pillarLarge, camStruct;
    int32_t transition, active, trackpos, climbTransition, cLight, cDark, bgChange, sunrise, siner, borderShow, rotation;
    int32_t towerCol, outlineCol, brightness, petalCon, lifetime, phase, acting, actcon;
    int32_t fighting, batmusic, myfight, console, parallaxFocalLength;
    Chapter3Builtin audioTrackPosition, drawSetColor, drawSetAlpha, drawGetAlpha, drawClear, drawSpriteExt, drawRectangle;
} cache;

#define SELF(name) Chapter3_getReal(self, cache.name)
#define SET_SELF(name, value) Chapter3_setReal(self, cache.name, (value))

typedef struct {
    Instance* self;
    GMLReal bgChange;
    bool matched;
} EnemyScan;

static EnemyScan enemyScan;

static void scanEnemy(VMContext* ctx, Instance* self, Instance* inst) {
    (void)self;
    Instance* global = ctx->globalScopeInstance;
    if (Chapter3_compare(ctx, Chapter3_getReal(global, cache.myfight), 3) != 0) return;
    if (Chapter3_compare(ctx, Chapter3_getReal(inst, cache.phase), 6) != 0) return;
    if (Chapter3_compare(ctx, Chapter3_getReal(inst, cache.acting), 2) < 0) return;
    if (Chapter3_compare(ctx, Chapter3_getReal(inst, cache.actcon), 0) != 0) return;
    enemyScan.matched = true;
    GMLReal value = enemyScan.bgChange;
    GMLReal target = Chapter3_compare(ctx, value, 90) >= 0 ? 150 : 0;
    if (Chapter3_compare(ctx, value, target) < 0) {
        value += 4;
        if (Chapter3_compare(ctx, value, target) > 0) value = target;
    } else {
        value -= 4;
        if (Chapter3_compare(ctx, value, target) < 0) value = target;
    }
    enemyScan.bgChange = value;
}

static void clearParticleLifetime(VMContext* ctx, Instance* self, Instance* inst) {
    (void)ctx;
    (void)self;
    Chapter3_setReal(inst, cache.lifetime, 0);
}

static void setTowerColors(VMContext* ctx, GMLReal towerCol, GMLReal outlineCol, GMLReal brightness) {
    Runner* runner = ctx->runner;
    Instance** list = runner->instancesByObject[cache.towerObject];
    for (int32_t i = 0; i < (int32_t)arrlen(list); i++) {
        if (!list[i]->active) continue;
        Chapter3_setReal(list[i], cache.towerCol, towerCol);
        Chapter3_setReal(list[i], cache.outlineCol, outlineCol);
        Chapter3_setReal(list[i], cache.brightness, brightness);
    }
}

static void setDrawAlpha(VMContext* ctx, GMLReal alpha) {
    RValue args[] = { RValue_makeReal(alpha) };
    Chapter3_callVoid(ctx, &cache.drawSetAlpha, args, 1);
}

static void fullRectangle(VMContext* ctx, GMLReal camX, GMLReal camY) {
    GMLReal offset = ctx->runner->osType == OS_PS4 ? 1 : 0;
    RValue args[] = {
        RValue_makeReal(camX), RValue_makeReal(camY), RValue_makeReal((camX + 640) + offset),
        RValue_makeReal((camY + 480) + offset), RValue_makeInt32(0),
    };
    Chapter3_callVoid(ctx, &cache.drawRectangle, args, 5);
}

static void drawPillar(VMContext* ctx, int32_t sprite, GMLReal x, GMLReal y, GMLReal xscale, GMLReal yscale, GMLReal alpha) {
    Renderer* renderer = ctx->runner->renderer;
    if (renderer == nullptr) return;
    Renderer_drawSpriteExt(renderer, sprite, 1, (float)x, (float)y, (float)xscale, (float)yscale, 0, PILLAR_WHITE, (float)alpha);
}

static GMLReal clamp01(GMLReal value) {
    return Chapter5_clamp(value, 0, 1);
}

static bool pillarsDraw(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    Runner* runner = ctx->runner;
    Instance* global = ctx->globalScopeInstance;
    Instance* tower = Chapter3_resolveInstance(runner, RValue_makeReal(cache.towerObject));
    if (self == nullptr || tower == nullptr) return false;

    GMLReal camX = Chapter3_cameraX(runner);
    GMLReal camY = Chapter3_cameraY(runner);

    GMLReal transition = SELF(transition);
    bool transitionChanged = RValue_toBool(Instance_getSelfVar(self, cache.active)) && Chapter3_compare(ctx, transition, 30) < 0;
    if (transitionChanged) transition += 1;
    GMLReal trans = transition / 30;

    bool fighting = RValue_toBool(Instance_getSelfVar(global, cache.fighting));
    GMLReal trackpos = SELF(trackpos);
    if (fighting) {
        RValue music = Instance_getSelfVar(global, cache.batmusic);
        if (music.type != RVALUE_ARRAY) return false;
        RValue args[] = { GMLArray_get(music.array, 1) };
        GMLReal trueTrackpos = Chapter3_callReal(ctx, &cache.audioTrackPosition, args, 1);
        if (Chapter3_compare(ctx, trueTrackpos, 0) != 0) {
            trackpos = trueTrackpos;
        } else {
            trackpos = Chapter5_loop(ctx, trackpos + ((GMLReal)runner->deltaTime / 1000000), R(192.024));
        }
    }

    bool climbColors = runner->currentRoomIndex == cache.climbRoom && Chapter3_compare(ctx, SELF(climbTransition), 30) < 0;

    GMLReal bgChange = SELF(bgChange);
    bool bgChanged = false;
    if (Chapter3_compare(ctx, trackpos, 95) >= 0 && Chapter3_compare(ctx, trackpos, 143) < 0 && Chapter3_compare(ctx, bgChange, 90) < 0) {
        bgChange += 1;
        bgChanged = true;
    } else if (Chapter3_compare(ctx, bgChange, 0) > 0 && Chapter3_compare(ctx, bgChange, 150) < 0 && Chapter3_compare(ctx, trackpos, 143) > 0) {
        bgChange += 1;
        bgChanged = true;
    }
    if (Chapter3_compare(ctx, bgChange, 150) == 0 || Chapter3_compare(ctx, trackpos, 95) < 0) {
        bgChange = 0;
        bgChanged = true;
    }

    enemyScan = (EnemyScan){ self, bgChange, false };
    Chapter3_with(ctx, self, cache.enemyObject, scanEnemy);
    bool enemyMatched = enemyScan.matched;
    bgChange = enemyScan.bgChange;

    if (RValue_toBool(Instance_getSelfVar(global, cache.console))) {
        bool border = RValue_toBool(Instance_getSelfVar(self, cache.borderShow));
        if (Chapter3_compare(ctx, bgChange, 0) > 0 && Chapter3_compare(ctx, bgChange, 30) < 0 && !border) return false;
        if (Chapter3_compare(ctx, bgChange, 30) >= 0 && Chapter3_compare(ctx, bgChange, 90) < 0) {
            if (border) return false;
        } else if (Chapter3_compare(ctx, bgChange, 90) > 0 && Chapter3_compare(ctx, bgChange, 120) <= 0) {
            if (!border) return false;
        } else if (Chapter3_compare(ctx, bgChange, 120) >= 0 && Chapter3_compare(ctx, bgChange, 150) < 0) {
            if (border) return false;
        }
    }

    Chapter5_skipStruct(ctx, cache.camStruct);
    RValue colorArgs[] = { RValue_makeReal(PILLAR_WHITE) };
    Chapter3_callVoid(ctx, &cache.drawSetColor, colorArgs, 1);
    if (transitionChanged) SET_SELF(transition, transition);
    if (fighting) SET_SELF(trackpos, trackpos);

    if (climbColors) {
        GMLReal climb = SELF(climbTransition) + R(0.5);
        SET_SELF(climbTransition, climb);
        SET_SELF(cLight, Chapter5_mergeColor(PILLAR_CLIMB_LIGHT, PILLAR_WHITE, climb / 30));
        SET_SELF(cDark, Chapter5_mergeColor(PILLAR_CLIMB_DARK, PILLAR_BLACK, climb / 30));
        setTowerColors(ctx, SELF(cDark), SELF(cDark), SELF(cLight));
    }

    if (enemyMatched) {
        Instance** towers = runner->instancesByObject[cache.towerObject];
        for (int32_t i = 0; i < (int32_t)arrlen(towers); i++) {
            if (towers[i]->active) Chapter3_setReal(towers[i], cache.petalCon, 1);
        }
        Chapter3_with(ctx, self, cache.particleObject, clearParticleLifetime);
    }
    if (bgChanged || enemyMatched) SET_SELF(bgChange, bgChange);

    if (Chapter3_compare(ctx, bgChange, 30) < 0) {
        if (Chapter3_compare(ctx, bgChange, 1) == 0) {
            Instance* sunrise = Chapter3_resolveInstance(runner, Instance_getSelfVar(self, cache.sunrise));
            if (sunrise != nullptr) Chapter3_setBuiltin(ctx, sunrise, BUILTIN_VAR_VISIBLE, "visible", 1);
        }
        GMLReal blend = clamp01((bgChange - 15) / 15);
        GMLReal color = Chapter5_mergeColor(PILLAR_DARK_GREEN, PILLAR_WHITE, blend);
        setTowerColors(ctx, color, Chapter5_mergeColor(PILLAR_DARK_GREEN, PILLAR_WHITE, blend),
            Chapter5_mergeColor(SELF(cLight), PILLAR_BLACK, blend));
    }

    Instance_setSelfVar(self, cache.siner, Chapter3_increment(Instance_getSelfVar(self, cache.siner)));

    bool showPillars = Chapter3_compare(ctx, bgChange, 30) < 0 || Chapter3_compare(ctx, bgChange, 120) > 0;
    bool fadingIn = Chapter3_compare(ctx, bgChange, 0) > 0 && Chapter3_compare(ctx, bgChange, 30) < 0;
    if (showPillars) {
        RValue clearArgs[] = { RValue_makeReal(PILLAR_BLACK) };
        Chapter3_callVoid(ctx, &cache.drawClear, clearArgs, 1);
    }
    if (fadingIn) {
        setDrawAlpha(ctx, clamp01(Chapter5_inverseLerp(ctx, 0, 10, bgChange)));
        fullRectangle(ctx, camX, camY);
    }

    GMLReal focal = Chapter3_getReal(global, cache.parallaxFocalLength);
    GMLReal rotation = SELF(rotation);
    if (showPillars) {
        GMLReal base = (300 / focal) + 1;
        GMLReal d = 1 / (base * base);
        for (int32_t i = 0; i < 18; i++) {
            GMLReal pos = Chapter5_loop(ctx, ((rotation - 40) * R(0.25)) + ((GMLReal)10 * i), 180);
            GMLReal xx = (camX + 320) - (Chapter5_dcos(pos) * 876);
            drawPillar(ctx, cache.pillarSmall, xx, camY + 240, 2, 5, R(0.25));
            if (Chapter3_compare(ctx, trans, 1) < 0) {
                if (Chapter3_compare(ctx, xx + 70, camX) < 0 || Chapter3_compare(ctx, xx - 70, camX + 640) > 0) continue;
                xx = Chapter5_lerp(((camX + Chapter5_loop(ctx, camX * -d, 150) + ((GMLReal)150 * i)) - (18 * 75)) + 21, xx, trans);
            }
            drawPillar(ctx, cache.pillarSmall, xx, camY + 240, 2, 5, 1);
        }

        if (fadingIn) {
            setDrawAlpha(ctx, clamp01(Chapter5_inverseLerp(ctx, 8, 18, bgChange)));
            fullRectangle(ctx, camX, camY);
        }

        base = (70 / focal) + 1;
        d = 1 / (base * base);
        for (int32_t i = 0; i < 4; i++) {
            GMLReal pos = Chapter5_loop(ctx, ((rotation - 30) * R(0.25)) + ((GMLReal)45 * i), 180);
            GMLReal xx = (camX + 320) - (Chapter5_dcos(pos) * 480);
            if (Chapter3_compare(ctx, trans, 1) < 0) {
                if (Chapter3_compare(ctx, xx + 70, camX) < 0 || Chapter3_compare(ctx, xx - 70, camX + 640) > 0) continue;
                xx = Chapter5_lerp(((camX + Chapter5_loop(ctx, camX * -d, 400) + ((GMLReal)400 * i)) - (4 * 200)) + 70, xx, trans);
            }
            GMLReal remapped = Chapter5_lerp(0, R(-0.3), Chapter5_inverseLerp(ctx, R(0.71), 1, Chapter5_dsin(pos)));
            GMLReal scale = Chapter5_roundToMultiple(ctx, remapped * trans, R(0.02857142857142857));
            drawPillar(ctx, cache.pillarLarge, xx, camY + 240, 2 + scale, 3, 1);
        }
    }

    Chapter3_callVoid(ctx, &cache.drawSetColor, colorArgs, 1);

    if (fadingIn) {
        setDrawAlpha(ctx, clamp01(Chapter5_inverseLerp(ctx, 13, 23, bgChange)));
        fullRectangle(ctx, camX, camY);
    }

    if (Chapter3_compare(ctx, bgChange, 30) >= 0 && Chapter3_compare(ctx, bgChange, 90) < 0) {
        setDrawAlpha(ctx, clamp01(Chapter5_inverseLerp(ctx, 90, 30, bgChange)));
        fullRectangle(ctx, camX, camY);
        GMLReal alpha = Chapter3_callReal(ctx, &cache.drawGetAlpha, nullptr, 0);
        setTowerColors(ctx, Chapter5_mergeColor(PILLAR_ORANGE, PILLAR_WHITE, alpha), Chapter5_mergeColor(PILLAR_GOLD, PILLAR_WHITE, alpha),
            Chapter5_mergeColor(PILLAR_GRAY, PILLAR_BLACK, alpha));
    } else if (Chapter3_compare(ctx, bgChange, 90) > 0 && Chapter3_compare(ctx, bgChange, 120) <= 0) {
        setDrawAlpha(ctx, clamp01(Chapter5_inverseLerp(ctx, 90, 120, bgChange)));
        fullRectangle(ctx, camX, camY);
        GMLReal alpha = Chapter3_callReal(ctx, &cache.drawGetAlpha, nullptr, 0);
        setTowerColors(ctx, Chapter5_mergeColor(PILLAR_ORANGE, PILLAR_WHITE, alpha), Chapter5_mergeColor(PILLAR_GOLD, PILLAR_WHITE, alpha),
            Chapter5_mergeColor(PILLAR_GRAY, PILLAR_BLACK, alpha));
    } else if (Chapter3_compare(ctx, bgChange, 120) >= 0 && Chapter3_compare(ctx, bgChange, 150) < 0) {
        setDrawAlpha(ctx, clamp01(Chapter5_inverseLerp(ctx, 150, 120, bgChange)));
        fullRectangle(ctx, camX, camY);
        GMLReal alpha = Chapter3_callReal(ctx, &cache.drawGetAlpha, nullptr, 0);
        setTowerColors(ctx, Chapter5_mergeColor(PILLAR_DARK_GREEN, PILLAR_WHITE, alpha), Chapter5_mergeColor(PILLAR_DARK_GREEN, PILLAR_WHITE, alpha),
            Chapter5_mergeColor(SELF(cLight), PILLAR_BLACK, alpha));
        if (Chapter3_compare(ctx, bgChange, 149) == 0) {
            Instance* sunrise = Chapter3_resolveInstance(runner, Instance_getSelfVar(self, cache.sunrise));
            if (sunrise != nullptr) Chapter3_setBuiltin(ctx, sunrise, BUILTIN_VAR_VISIBLE, "visible", 0);
        }
    }

    setDrawAlpha(ctx, 1);
    *outResult = RValue_makeUndefined();
    return true;
}

void NativeChapter5FloweryToweryPillars_register(VMContext* ctx) {
    if (!Chapter5_isGame(ctx)) return;
    cache.towerObject = Chapter3_findObject(ctx, "obj_flowery_towery");
    cache.enemyObject = Chapter3_findObject(ctx, "obj_flowery_enemy");
    cache.particleObject = Chapter3_findObject(ctx, "obj_towery_particle");
    cache.borderObject = Chapter3_findObject(ctx, "obj_border_controller");
    cache.pillarSmall = Chapter3_findSprite(ctx, "spr_dw_parallaxpillar_3_solo");
    cache.pillarLarge = Chapter3_findSprite(ctx, "spr_dw_parallaxpillar_1_solo");
    cache.camStruct = Chapter5_findCode(ctx, "gml_Object_obj_flowery_towery_pillars_Draw_0");
    cache.climbRoom = -1;
    for (uint32_t i = 0; i < ctx->dataWin->room.count; i++) {
        const char* name = ctx->dataWin->room.rooms[i].name;
        if (name != nullptr && strcmp(name, "room_dw_fcastle_flowerclimb") == 0) cache.climbRoom = (int32_t)i;
    }
    if (cache.towerObject < 0 || cache.enemyObject < 0 || cache.particleObject < 0 || cache.pillarSmall < 0 ||
        cache.pillarLarge < 0 || cache.climbRoom < 0) return;
    if (!Chapter3_bindBuiltin(ctx, &cache.audioTrackPosition, "audio_sound_get_track_position") ||
        !Chapter3_bindBuiltin(ctx, &cache.drawSetColor, "draw_set_color") ||
        !Chapter3_bindBuiltin(ctx, &cache.drawSetAlpha, "draw_set_alpha") ||
        !Chapter3_bindBuiltin(ctx, &cache.drawGetAlpha, "draw_get_alpha") ||
        !Chapter3_bindBuiltin(ctx, &cache.drawClear, "draw_clear") ||
        !Chapter3_bindBuiltin(ctx, &cache.drawSpriteExt, "draw_sprite_ext") ||
        !Chapter3_bindBuiltin(ctx, &cache.drawRectangle, "draw_rectangle")) return;

#define SELF_VAR(field, name) cache.field = NativeScript_getSelfVarID(ctx, name);
    SELF_VAR(transition, "transition") SELF_VAR(active, "active") SELF_VAR(trackpos, "trackpos")
    SELF_VAR(climbTransition, "climb_transition") SELF_VAR(cLight, "c_light") SELF_VAR(cDark, "c_dark")
    SELF_VAR(bgChange, "bg_change") SELF_VAR(sunrise, "sunrise") SELF_VAR(siner, "siner")
    SELF_VAR(borderShow, "border_show") SELF_VAR(rotation, "rotation") SELF_VAR(towerCol, "towerCol")
    SELF_VAR(outlineCol, "outlineCol") SELF_VAR(brightness, "brightness") SELF_VAR(petalCon, "petal_con")
    SELF_VAR(lifetime, "lifetime") SELF_VAR(phase, "phase") SELF_VAR(acting, "acting") SELF_VAR(actcon, "actcon")
#undef SELF_VAR
    cache.fighting = VM_getOrAllocateVarID(ctx, "fighting");
    cache.batmusic = VM_getOrAllocateVarID(ctx, "batmusic");
    cache.myfight = VM_getOrAllocateVarID(ctx, "myfight");
    cache.console = VM_getOrAllocateVarID(ctx, "console");
    cache.parallaxFocalLength = VM_getOrAllocateVarID(ctx, "parallax_focal_length");
    VM_registerNativeScript(ctx, "gml_Object_obj_flowery_towery_pillars_Draw_0", pillarsDraw);
}
