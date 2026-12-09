#include "nativeScripts/native_runtime.h"

#include "instance.h"
#include "random.h"
#include "renderer.h"
#include "runner.h"
#include "stb_ds.h"
#include "vm_builtins.h"

#include <string.h>

#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

#define HERO_VARS(X) \
    X(HeroID) X(nitro) X(bump) X(gooffscreen) X(mykeybuffer) X(forceact) \
    X(actoncondelay) X(endscene) X(introanim) X(endscenetimer) X(disabled) \
    X(disabledtimer) X(con) X(siner) X(dashtimer) X(damaged) X(smoketimer) \
    X(back) X(xx) X(yy) X(userealsprite) X(dontshowherosprite) X(hurt) \
    X(actcon) X(timer) X(timermax) X(playerinput) X(buttonspressed) X(bumpactfast) \
    X(coaster_kris) X(coaster_susie) X(coaster_ralsei) X(sinerx) X(sinery) \
    X(coaster_offset_x) X(coaster_offset_y)

#define HERO_SPRITES(X) \
    X(spr_krisb_act) X(spr_krisb_idle) X(spr_krisb_attack) X(spr_krisb_attackready) \
    X(spr_krisb_victory) X(spr_krisb_hurt) X(spr_krisb_defend) X(spr_krisb_item) \
    X(spr_krisb_itemready) X(spr_krisb_actready) X(spr_krisr_dark) \
    X(spr_susie_act) X(spr_susie_idle) X(spr_susie_attack) X(spr_susie_attackready) \
    X(spr_susie_actready) X(spr_susie_defend) X(spr_susie_hurt) X(spr_susie_rudebuster) \
    X(spr_susie_spell) X(spr_susie_spellready) X(spr_susie_right_dw) \
    X(spr_susier_dark) X(spr_susie_walk_right_dw) \
    X(spr_susieb_act) X(spr_susieb_idle) X(spr_susieb_itemready) X(spr_susieb_item) \
    X(spr_susieb_actready) X(spr_susieb_attackready) X(spr_susieb_attack) \
    X(spr_susieb_defend) X(spr_susieb_hurt) X(spr_susieb_spell) X(spr_susieb_spellready) \
    X(spr_ralsei_act) X(spr_ralsei_idle) X(spr_ralsei_battleintro) \
    X(spr_ralsei_walk_right) X(spr_ralsei_right) X(spr_ralsei_victory) \
    X(spr_ralsei_hurt_fixed) X(spr_ralsei_spell) X(spr_ralsei_spellready) \
    X(spr_ralsei_defend) X(spr_ralsei_item) X(spr_ralsei_itemready) \
    X(spr_coaster_hero) X(spr_coaster_hero_hurt)

#define HERO_OBJECTS(X) \
    X(obj_berdlyb_enemy) X(o_coaster_controller) X(obj_battleblcon) \
    X(obj_herokris) X(obj_herosusie) X(obj_heroralsei) X(obj_ch2_scene11a) \
    X(obj_rudebuster_anim)

static struct {
#define DECLARE_ID(name) int32_t name;
    HERO_VARS(DECLARE_ID)
    HERO_SPRITES(DECLARE_ID)
    HERO_OBJECTS(DECLARE_ID)
#undef DECLARE_ID
    int32_t driveSound;
} cache;

#define HERO_GET(inst, name) Instance_getSelfVar((inst), cache.name)
#define HERO_REAL(inst, name) RValue_toReal(HERO_GET(inst, name))
#define HERO_SET(inst, name, value) Instance_setSelfVar((inst), cache.name, RValue_makeReal((GMLReal)(value)))
#define HERO_EQ(inst, name, value) (NativeScript_compareReals(HERO_REAL(inst, name), (value), epsilon) == 0)
#define HERO_CMP(a, b) NativeScript_compareReals((a), (b), epsilon)

static int32_t coasterHeroIndex(Instance* self, GMLReal epsilon) {
    GMLReal hero = HERO_REAL(self, HeroID);
    for (int32_t i = 0; i < 3; ++i) {
        if (HERO_CMP(hero, i) == 0) return i;
    }
    return -1;
}

static int32_t coasterHeroObject(int32_t hero) {
    const int32_t objects[] = { cache.obj_herokris, cache.obj_herosusie, cache.obj_heroralsei };
    return objects[hero];
}

static void coasterSetBuiltin(VMContext* ctx, Instance* inst, int16_t var, GMLReal value) {
    VMBuiltins_setVariable(ctx, inst, var, nullptr, RValue_makeReal(value), -1);
}

static void coasterSetObjectBuiltin(VMContext* ctx, int32_t object, int16_t var, GMLReal value) {
    Runner* runner = ctx->runner;
    int32_t base = Runner_pushInstancesOfObject(runner, object);
    int32_t end = (int32_t)arrlen(runner->instanceSnapshots);
    for (int32_t i = base; i < end; ++i) {
        Instance* inst = runner->instanceSnapshots[i];
        if (inst->active) coasterSetBuiltin(ctx, inst, var, value);
    }
    Runner_popInstanceSnapshot(runner, base);
}

static void coasterSetObjectVar(VMContext* ctx, int32_t object, int32_t var, GMLReal value) {
    Runner* runner = ctx->runner;
    int32_t base = Runner_pushInstancesOfObject(runner, object);
    int32_t end = (int32_t)arrlen(runner->instanceSnapshots);
    for (int32_t i = base; i < end; ++i) {
        Instance* inst = runner->instanceSnapshots[i];
        if (inst->active) Instance_setSelfVar(inst, var, RValue_makeReal(value));
    }
    Runner_popInstanceSnapshot(runner, base);
}

static void coasterSetPosition(VMContext* ctx, Instance* inst, GMLReal x, GMLReal y) {
    coasterSetBuiltin(ctx, inst, BUILTIN_VAR_X, x);
    coasterSetBuiltin(ctx, inst, BUILTIN_VAR_Y, y);
}

static void coasterSetObjectPosition(VMContext* ctx, int32_t object, GMLReal x, GMLReal y) {
    coasterSetObjectBuiltin(ctx, object, BUILTIN_VAR_X, x);
    coasterSetObjectBuiltin(ctx, object, BUILTIN_VAR_Y, y);
}

static GMLReal coasterCameraX(Runner* runner) {
    GMLCamera* camera = Runner_getCameraForView(runner, 0);
    return camera != nullptr ? (GMLReal)camera->viewX : -1;
}

static GMLReal coasterSpriteHeight(VMContext* ctx, int32_t sprite) {
    return (uint32_t)sprite < ctx->dataWin->sprt.count
        ? (GMLReal)ctx->dataWin->sprt.sprites[sprite].height : 0;
}

static GMLReal coasterLerp(GMLReal a, GMLReal b, GMLReal amount) {
    GMLReal result = a + (b - a) * amount;
#ifdef USE_FLOAT_REALS
    if (result == a && a != b) result = GMLReal_nextafter(a, b);
#endif
    return result;
}

static GMLReal coasterSpriteScale(int32_t sprite, bool drawing) {
    static const int32_t* const smallSprites[] = {
        &cache.spr_susieb_actready, &cache.spr_susieb_act, &cache.spr_susieb_attackready,
        &cache.spr_susieb_attack, &cache.spr_susieb_defend, &cache.spr_susie_rudebuster,
        &cache.spr_susie_spell, &cache.spr_susie_spellready, &cache.spr_susie_actready,
        &cache.spr_susie_act, &cache.spr_susie_attackready, &cache.spr_susie_attack,
        &cache.spr_susie_defend,
    };
    for (size_t i = 0; i < sizeof(smallSprites) / sizeof(smallSprites[0]); ++i) {
        if (sprite == *smallSprites[i]) return (GMLReal)1.5;
    }
    return drawing && sprite == cache.spr_susieb_spell ? (GMLReal)1.5 : 2;
}

static void coasterSpriteOffsets(int32_t sprite, int32_t hero, GMLReal* x, GMLReal* y) {
    static const struct {
        const int32_t* sprite;
        int32_t x, y;
    } offsets[] = {
        { &cache.spr_krisb_idle, 4, -11 },
        { &cache.spr_krisb_attack, 0, 8 },
        { &cache.spr_krisb_attackready, 0, 8 },
        { &cache.spr_susie_idle, 0, -9 },
        { &cache.spr_susieb_idle, 0, -9 },
        { &cache.spr_susieb_itemready, 0, -9 },
        { &cache.spr_susieb_item, 0, -9 },
        { &cache.spr_ralsei_idle, -12, -9 },
        { &cache.spr_ralsei_spell, -12, -9 },
        { &cache.spr_ralsei_spellready, -12, -9 },
        { &cache.spr_ralsei_act, -12, 0 },
        { &cache.spr_ralsei_walk_right, 0, -16 },
        { &cache.spr_ralsei_right, 0, -16 },
        { &cache.spr_krisb_victory, 0, -11 },
        { &cache.spr_ralsei_victory, 0, -9 },
        { &cache.spr_krisr_dark, 5, -10 },
        { &cache.spr_susie_right_dw, 10, -13 },
    };
    *x = 0;
    *y = 0;
    for (size_t i = 0; i < sizeof(offsets) / sizeof(offsets[0]); ++i) {
        if (sprite == *offsets[i].sprite) {
            *x = offsets[i].x;
            *y = offsets[i].y;
            break;
        }
    }
    if (hero == 1) *x -= 10;
}

static void coasterStartAct(VMContext* ctx, Instance* self, int32_t hero, GMLReal epsilon) {
    const int32_t sprites[] = { cache.spr_krisb_act, cache.spr_susie_act, cache.spr_ralsei_act };
    const int32_t lastFrames[] = { 9, 8, 11 };
    if (self->spriteIndex != sprites[hero] || HERO_CMP(self->imageIndex, lastFrames[hero]) > 0) {
        coasterSetBuiltin(ctx, self, BUILTIN_VAR_SPRITE_INDEX, sprites[hero]);
        self->imageIndex = 0;
        HERO_SET(self, forceact, 1);
        self->imageSpeed = 0.5f;
    }
}

static void coasterFinishIntro(VMContext* ctx, Instance* self, int32_t hero) {
    const int32_t idle[] = { cache.spr_krisb_idle, cache.spr_susieb_idle, cache.spr_ralsei_idle };
    coasterSetBuiltin(ctx, self, BUILTIN_VAR_SPRITE_INDEX, idle[hero]);
    self->imageSpeed = 0;
    self->imageIndex = hero == 2 ? 9 : 0;
    HERO_SET(self, forceact, 0);
    HERO_SET(self, introanim, 0);
}

static bool coasterHeroStep(VMContext* ctx, RValue* outResult) {
    Runner* runner = ctx->runner;
    Instance* self = ctx->currentCallFrame->self;
    GMLReal epsilon = runner->mathEpsilon;
    int32_t hero = coasterHeroIndex(self, epsilon);
    Instance* controller = VM_findInstanceByTarget(ctx, cache.o_coaster_controller);
    Instance* kris = VM_findInstanceByTarget(ctx, cache.obj_herokris);
    Instance* enemy = VM_findInstanceByTarget(ctx, cache.obj_berdlyb_enemy);
    if (hero < 0 || controller == nullptr || kris == nullptr || enemy == nullptr) return false;
    Instance* scene = VM_findInstanceByTarget(ctx, cache.obj_ch2_scene11a);
    Instance* endCoaster = nullptr;
    if (HERO_EQ(self, endscene, 1) && scene != nullptr) {
        const int32_t vars[] = { cache.coaster_kris, cache.coaster_susie, cache.coaster_ralsei };
        endCoaster = VM_findInstanceByTarget(ctx, RValue_toInt32(Instance_getSelfVar(scene, vars[hero])));
        if (endCoaster == nullptr) return false;
    }

    HERO_SET(self, nitro, HERO_CMP(HERO_REAL(enemy, nitro), 0) > 0 ? 1 : 0);
    if (HERO_EQ(controller, actcon, 1) &&
        HERO_CMP(HERO_REAL(controller, timer), HERO_REAL(controller, timermax)) < 0 &&
        HERO_EQ(self, bump, 1) && HERO_EQ(self, gooffscreen, 0) && self->visible) {
        HERO_SET(self, bump, 0);
        HERO_SET(self, mykeybuffer, 3);
        coasterSetObjectVar(ctx, cache.o_coaster_controller, cache.playerinput, 1);
        coasterStartAct(ctx, self, hero, epsilon);
    }
    if (!HERO_EQ(controller, actcon, 0)) HERO_SET(self, actoncondelay, 1);
    if (VM_findInstanceByTarget(ctx, cache.obj_battleblcon) != nullptr)
        HERO_SET(self, actoncondelay, 0);
    if (HERO_EQ(controller, actcon, 0) && HERO_EQ(self, actoncondelay, 0) &&
        HERO_EQ(self, endscene, 0) && HERO_EQ(self, forceact, 0)) {
        Instance* actor = VM_findInstanceByTarget(ctx, coasterHeroObject(hero));
        if (actor != nullptr) {
            coasterSetBuiltin(ctx, self, BUILTIN_VAR_SPRITE_INDEX, actor->spriteIndex);
            self->imageIndex = (float)((GMLReal)actor->imageIndex - 1);
        }
    }
    if (self->spriteIndex == cache.spr_krisb_act && HERO_CMP(self->imageIndex, 10) > 0) {
        coasterSetObjectBuiltin(ctx, cache.obj_herokris, BUILTIN_VAR_SPRITE_INDEX, cache.spr_krisb_idle);
        self->imageSpeed = 0.25f;
        coasterSetBuiltin(ctx, self, BUILTIN_VAR_SPRITE_INDEX, cache.spr_krisb_idle);
    }
    if (self->spriteIndex == cache.spr_susie_act && HERO_CMP(self->imageIndex, 9) > 0) {
        coasterSetBuiltin(ctx, self, BUILTIN_VAR_SPRITE_INDEX, cache.spr_susieb_idle);
        self->imageSpeed = 0.25f;
    }
    if (self->spriteIndex == cache.spr_susieb_act && HERO_CMP(self->imageIndex, 9) > 0)
        coasterSetBuiltin(ctx, self, BUILTIN_VAR_SPRITE_INDEX, cache.spr_susieb_idle);
    if (self->spriteIndex == cache.spr_ralsei_act && HERO_CMP(self->imageIndex, 11) > 0) {
        coasterSetBuiltin(ctx, self, BUILTIN_VAR_SPRITE_INDEX, cache.spr_ralsei_idle);
        self->imageSpeed = 0.25f;
        HERO_SET(self, forceact, 0);
    }
    if (HERO_EQ(self, forceact, 1) && HERO_EQ(self, introanim, 1)) {
        if (self->spriteIndex == cache.spr_krisb_attack) coasterFinishIntro(ctx, self, 0);
        if (self->spriteIndex == cache.spr_susie_attack) coasterFinishIntro(ctx, self, 1);
        if (self->spriteIndex == cache.spr_ralsei_battleintro) coasterFinishIntro(ctx, self, 2);
    }
    if (endCoaster != nullptr) {
        GMLReal x = (GMLReal)endCoaster->x + (hero == 2 ? 8 : 0);
        x = x + HERO_REAL(endCoaster, sinerx) + HERO_REAL(endCoaster, coaster_offset_x);
        GMLReal y = (GMLReal)endCoaster->y + (hero == 2 ? 44 : 37);
        y = y + HERO_REAL(endCoaster, sinery) + HERO_REAL(endCoaster, coaster_offset_y);
        if (HERO_CMP(HERO_REAL(self, endscenetimer), 10) < 0)
            HERO_SET(self, endscenetimer, HERO_REAL(self, endscenetimer) + 1);
        GMLReal amount = HERO_REAL(self, endscenetimer) / 10;
        coasterSetPosition(ctx, self, coasterLerp(self->x, x, amount), coasterLerp(self->y, y, amount));
    }
    if (HERO_EQ(self, disabled, 1)) {
        GMLReal timer = HERO_REAL(self, disabledtimer) - 1;
        HERO_SET(self, disabledtimer, timer);
        if (HERO_CMP(timer, 0) <= 0) HERO_SET(self, disabled, 0);
    }
    if (HERO_EQ(self, con, 0)) {
        GMLReal siner = HERO_REAL(self, siner) + (GMLReal)0.4;
        HERO_SET(self, siner, siner);
        if (HERO_EQ(self, gooffscreen, 0) && HERO_EQ(self, endscene, 0))
            coasterSetBuiltin(ctx, self, BUILTIN_VAR_X, (GMLReal)self->xstart + GMLReal_sin(siner / 6) * 3);
        if (HERO_CMP(HERO_REAL(self, mykeybuffer), 0) > 0 && HERO_EQ(self, disabled, 0)) {
            HERO_SET(self, con, 1);
            GMLReal pitch = 1 + ((GMLReal)Random_nextUInt32(&runner->random) / (GMLReal)BS_RAND_MAX) * (GMLReal)0.2;
            AudioSystem* audio = runner->audioSystem;
            if (audio != nullptr) {
                int32_t sound = audio->vtable->playSound(audio, cache.driveSound, 50, false);
                audio->vtable->setSoundPitch(audio, sound, (float)pitch);
            }
            HERO_SET(self, dashtimer, 0);
            HERO_SET(self, damaged, 0);
            int32_t base = Runner_pushInstancesOfObject(runner, cache.o_coaster_controller);
            int32_t end = (int32_t)arrlen(runner->instanceSnapshots);
            for (int32_t i = base; i < end; ++i) {
                Instance* inst = runner->instanceSnapshots[i];
                if (inst->active) HERO_SET(inst, buttonspressed, HERO_REAL(inst, buttonspressed) + 1);
            }
            Runner_popInstanceSnapshot(runner, base);
        }
    }
    if (HERO_EQ(self, con, 1)) {
        if (HERO_EQ(self, nitro, 0)) {
            bool fast = HERO_EQ(enemy, bumpactfast, 1);
            GMLReal speed = (GMLReal)self->hspeed + (fast ? 6 : 4);
            coasterSetBuiltin(ctx, self, BUILTIN_VAR_HSPEED, speed);
            if (HERO_CMP(self->hspeed, fast ? 45 : 30) > 0)
                coasterSetBuiltin(ctx, self, BUILTIN_VAR_HSPEED, fast ? 45 : 30);
        }
        if (HERO_EQ(self, nitro, 1)) {
            coasterSetBuiltin(ctx, self, BUILTIN_VAR_HSPEED, (GMLReal)self->hspeed + 8);
            if (HERO_CMP(self->hspeed, 60) > 0)
                coasterSetBuiltin(ctx, self, BUILTIN_VAR_HSPEED, 60);
        }
        GMLReal smoke = HERO_REAL(self, smoketimer) + 2;
        HERO_SET(self, smoketimer, smoke);
        if (HERO_CMP(smoke, 3) >= 0) HERO_SET(self, smoketimer, 0);
        if (HERO_CMP(self->x, coasterCameraX(runner) + 200) >= 0) HERO_SET(self, con, 2);
        if (HERO_EQ(self, damaged, 1)) {
            HERO_SET(self, con, 5);
            coasterSetBuiltin(ctx, self, BUILTIN_VAR_HSPEED, -48);
            if (HERO_EQ(self, nitro, 1)) coasterSetBuiltin(ctx, self, BUILTIN_VAR_HSPEED, -200);
        }
    }
    if (HERO_EQ(self, con, 2)) {
        if (HERO_EQ(self, damaged, 1)) HERO_SET(self, con, 5);
        if (HERO_CMP(self->hspeed, -6) >= 0)
            coasterSetBuiltin(ctx, self, BUILTIN_VAR_HSPEED, (GMLReal)self->hspeed - 2);
        if (HERO_EQ(self, nitro, 1)) {
            coasterSetBuiltin(ctx, self, BUILTIN_VAR_HSPEED, (GMLReal)self->hspeed - 1);
            if (HERO_CMP(self->x, coasterCameraX(runner) + 400) >= 0 && HERO_CMP(self->hspeed, 0) > 0)
                coasterSetBuiltin(ctx, self, BUILTIN_VAR_HSPEED, -2);
        }
        if (HERO_CMP(self->x, (GMLReal)self->xstart + 10) <= 0) {
            HERO_SET(self, damaged, 0);
            coasterSetBuiltin(ctx, self, BUILTIN_VAR_HSPEED, 0);
            HERO_SET(self, siner, 0);
            HERO_SET(self, con, 0);
        }
    }
    if (HERO_EQ(self, con, 5)) {
        coasterSetBuiltin(ctx, self, BUILTIN_VAR_HSPEED, -30);
        if (HERO_EQ(self, nitro, 1)) coasterSetBuiltin(ctx, self, BUILTIN_VAR_HSPEED, -100);
        if (HERO_CMP(self->x, (GMLReal)self->xstart - self->hspeed) <= 0) {
            coasterSetBuiltin(ctx, self, BUILTIN_VAR_HSPEED, 0);
            HERO_SET(self, damaged, 0);
            HERO_SET(self, siner, 0);
            HERO_SET(self, con, 0);
        }
    }
    HERO_SET(self, mykeybuffer, HERO_REAL(self, mykeybuffer) - 1);
    if (HERO_EQ(self, gooffscreen, 2) && hero == 0)
        coasterSetBuiltin(ctx, self, BUILTIN_VAR_X, (GMLReal)self->x - 2);
    *outResult = RValue_makeUndefined();
    return true;
}

static bool coasterHeroEndStep(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    GMLReal epsilon = ctx->runner->mathEpsilon;
    int32_t hero = coasterHeroIndex(self, epsilon);
    Instance* back = VM_findInstanceByTarget(ctx, RValue_toInt32(HERO_GET(self, back)));
    if (hero < 0 || back == nullptr) return false;
    int32_t object = coasterHeroObject(hero);
    Instance* actor = VM_findInstanceByTarget(ctx, object);
    if (hero == 0 && actor == nullptr) return false;
    if (actor != nullptr) {
        coasterSetBuiltin(ctx, self, BUILTIN_VAR_DEPTH, 80 - 5 * hero);
        coasterSetObjectBuiltin(ctx, object, BUILTIN_VAR_DEPTH, self->depth + 1);
    }
    coasterSetPosition(ctx, back, self->x, (GMLReal)self->y + 8);
    GMLReal xx, yy;
    coasterSpriteOffsets(self->spriteIndex, hero, &xx, &yy);
    GMLReal scale = coasterSpriteScale(self->spriteIndex, false);
    GMLReal x = (GMLReal)self->x + 20 + xx;
    GMLReal y = ((GMLReal)self->y - coasterSpriteHeight(ctx, self->spriteIndex) * scale) + yy;
    int32_t sprite = self->spriteIndex;
    bool show = false;
    GMLReal extraY = 8;
    HERO_SET(self, userealsprite, 0);
    if (hero == 0) {
        show = sprite == cache.spr_krisb_hurt ||
            (sprite == cache.spr_krisb_idle && HERO_CMP(HERO_REAL(self, dontshowherosprite), 1) < 0) ||
            sprite == cache.spr_krisb_defend || sprite == cache.spr_krisb_item ||
            sprite == cache.spr_krisb_itemready || sprite == cache.spr_krisb_actready ||
            sprite == cache.spr_krisb_attackready || sprite == cache.spr_krisb_attack;
    }
    if (hero == 1 && actor != nullptr) {
        show = sprite == cache.spr_susie_hurt ||
            (sprite == cache.spr_susieb_idle && HERO_CMP(HERO_REAL(self, dontshowherosprite), 1) < 0) ||
            sprite == cache.spr_susieb_hurt || HERO_CMP(HERO_REAL(actor, hurt), 0) > 0 ||
            sprite == cache.spr_susieb_defend || sprite == cache.spr_susie_rudebuster;
        if (!show) {
            Instance* rudebuster = VM_findInstanceByTarget(ctx, cache.obj_rudebuster_anim);
            if (rudebuster != nullptr) {
                coasterSetObjectPosition(ctx, cache.obj_rudebuster_anim, x, y + 64);
                extraY = 24;
                show = true;
            } else if (sprite == cache.spr_susieb_spell) {
                extraY = 64;
                show = true;
            } else if (sprite == cache.spr_susieb_spellready) {
                extraY = 27;
                show = true;
            } else {
                show = sprite == cache.spr_susieb_actready || sprite == cache.spr_susieb_itemready ||
                    sprite == cache.spr_susieb_item || sprite == cache.spr_susieb_attackready ||
                    sprite == cache.spr_susieb_attack;
            }
        }
    }
    if (hero == 2 && actor != nullptr) {
        show = (sprite == cache.spr_ralsei_idle && HERO_CMP(HERO_REAL(self, dontshowherosprite), 1) < 0) ||
            sprite == cache.spr_ralsei_hurt_fixed || sprite == cache.spr_ralsei_defend ||
            sprite == cache.spr_ralsei_item || sprite == cache.spr_ralsei_itemready ||
            sprite == cache.spr_ralsei_spell || sprite == cache.spr_ralsei_spellready;
        if (sprite == cache.spr_ralsei_defend) x = (GMLReal)self->x + 10 + xx;
    }
    if (actor != nullptr) {
        if (show) {
            coasterSetObjectPosition(ctx, object, x, y + extraY);
            HERO_SET(self, userealsprite, 1);
            coasterSetObjectBuiltin(ctx, object, BUILTIN_VAR_DEPTH, self->depth + 1);
        } else if (HERO_CMP(HERO_REAL(self, dontshowherosprite), 0) > 0) {
            HERO_SET(self, dontshowherosprite, HERO_REAL(self, dontshowherosprite) - 1);
            HERO_SET(self, userealsprite, 0);
        } else {
            coasterSetObjectBuiltin(ctx, object, BUILTIN_VAR_X, coasterCameraX(ctx->runner) - 300);
        }
        if (hero == 2 && actor->spriteIndex == cache.spr_ralsei_idle && sprite == cache.spr_ralsei_spell) {
            coasterSetObjectPosition(ctx, object, (GMLReal)self->x + 20 + xx, y);
            HERO_SET(self, userealsprite, 1);
            coasterSetObjectBuiltin(ctx, object, BUILTIN_VAR_DEPTH, self->depth + 1);
        }
    }
    if (HERO_EQ(self, forceact, 1) && HERO_EQ(self, introanim, 1)) {
        if (self->spriteIndex == cache.spr_krisb_attack && HERO_CMP(self->imageIndex, 6.5) > 0)
            coasterFinishIntro(ctx, self, 0);
        if (self->spriteIndex == cache.spr_susie_attack && HERO_CMP(self->imageIndex, 3.5) > 0)
            coasterFinishIntro(ctx, self, 1);
        if (self->spriteIndex == cache.spr_ralsei_battleintro && HERO_CMP(self->imageIndex, 10) > 0)
            coasterFinishIntro(ctx, self, 2);
    }
    *outResult = RValue_makeUndefined();
    return true;
}

static bool coasterHeroDraw(VMContext* ctx, RValue* outResult) {
    Runner* runner = ctx->runner;
    Instance* self = ctx->currentCallFrame->self;
    GMLReal epsilon = runner->mathEpsilon;
    int32_t hero = coasterHeroIndex(self, epsilon);
    Instance* back = VM_findInstanceByTarget(ctx, RValue_toInt32(HERO_GET(self, back)));
    if (hero < 0 || back == nullptr) return false;
    Instance* actor = VM_findInstanceByTarget(ctx, coasterHeroObject(hero));
    if (hero == 0 && actor == nullptr) return false;
    int32_t sprite = self->spriteIndex;
    GMLReal scale = coasterSpriteScale(sprite, true);
    bool hurt = sprite == cache.spr_krisb_hurt || sprite == cache.spr_susie_hurt ||
        sprite == cache.spr_susieb_hurt || sprite == cache.spr_ralsei_hurt_fixed;
    if (actor != nullptr && HERO_CMP(HERO_REAL(actor, hurt), 0) > 0) hurt = true;
    coasterSetPosition(ctx, back, self->x, (GMLReal)self->y + 8);
    GMLReal xx2 = 0, yy2 = 0;
    if (sprite == cache.spr_susie_act) {
        xx2 = -5;
        yy2 = 5;
    }
    if (sprite == cache.spr_susieb_act) {
        xx2 = -9;
        yy2 = 7;
    }
    if (HERO_CMP(self->imageIndex, 0) < 0) self->imageIndex = 0;
    GMLReal x = (GMLReal)self->x + 20 + HERO_REAL(self, xx);
    GMLReal y = ((GMLReal)self->y - coasterSpriteHeight(ctx, sprite) * scale) + HERO_REAL(self, yy);
    Renderer* renderer = runner->renderer;
    if (HERO_EQ(self, userealsprite, 0) && renderer != nullptr)
        Renderer_drawSpriteExt(renderer, sprite, (int32_t)self->imageIndex,
            (float)(x + xx2), (float)((y + yy2) + 8),
            self->imageXscale, self->imageYscale, 0, 0xFFFFFF, self->imageAlpha);

    Instance* susie = VM_findInstanceByTarget(ctx, cache.obj_herosusie);
    if (susie != nullptr) {
        if (susie->spriteIndex == cache.spr_susier_dark)
            coasterSetObjectBuiltin(ctx, cache.obj_herosusie, BUILTIN_VAR_SPRITE_INDEX, cache.spr_susie_walk_right_dw);
        if (susie->spriteIndex == cache.spr_susie_walk_right_dw) {
            coasterSetObjectBuiltin(ctx, cache.obj_herosusie, BUILTIN_VAR_X, (GMLReal)susie->x + 9);
            coasterSetObjectBuiltin(ctx, cache.obj_herosusie, BUILTIN_VAR_Y, (GMLReal)susie->y + 0);
        }
    }
    Instance* ralsei = VM_findInstanceByTarget(ctx, cache.obj_heroralsei);
    if (ralsei != nullptr && ralsei->spriteIndex == cache.spr_ralsei_walk_right) {
        coasterSetObjectBuiltin(ctx, cache.obj_heroralsei, BUILTIN_VAR_X, (GMLReal)ralsei->x + 7);
        coasterSetObjectBuiltin(ctx, cache.obj_heroralsei, BUILTIN_VAR_Y, (GMLReal)ralsei->y + 3);
    }
    if (renderer != nullptr) {
        int32_t coaster = hurt ? cache.spr_coaster_hero_hurt : cache.spr_coaster_hero;
        Renderer_drawSpriteExt(renderer, coaster, hero, self->x, (float)((GMLReal)self->y + 8),
            self->imageXscale, self->imageYscale, 0, 0xFFFFFF, self->imageAlpha);
        if (HERO_CMP(self->hspeed, 0) < 0 || HERO_EQ(self, disabled, 1)) {
            if (HERO_EQ(self, userealsprite, 0))
                Renderer_drawSpriteExt(renderer, sprite, (int32_t)self->imageIndex,
                    (float)x, (float)(y + 8), self->imageXscale, self->imageYscale, 0, 0, 0.4f);
            Renderer_drawSpriteExt(renderer, coaster, hero, self->x, (float)((GMLReal)self->y + 8),
                self->imageXscale, self->imageYscale, 0, 0, 0.4f);
        }
    }
    *outResult = RValue_makeUndefined();
    return true;
}

void NativeChapter2CoasterHero_register(VMContext* ctx) {
    static const struct {
        const char* name;
        int32_t* index;
    } sprites[] = {
#define SPRITE_BINDING(name) { #name, &cache.name },
        HERO_SPRITES(SPRITE_BINDING)
#undef SPRITE_BINDING
    }, objects[] = {
#define OBJECT_BINDING(name) { #name, &cache.name },
        HERO_OBJECTS(OBJECT_BINDING)
#undef OBJECT_BINDING
    };
    for (size_t i = 0; i < sizeof(sprites) / sizeof(sprites[0]); ++i) {
        *sprites[i].index = -1;
        for (uint32_t j = 0; j < ctx->dataWin->sprt.count; ++j) {
            const Sprite* sprite = &ctx->dataWin->sprt.sprites[j];
            if (sprite->present && strcmp(sprite->name, sprites[i].name) == 0) {
                *sprites[i].index = (int32_t)j;
                break;
            }
        }
        if (*sprites[i].index < 0) return;
    }
    for (size_t i = 0; i < sizeof(objects) / sizeof(objects[0]); ++i) {
        *objects[i].index = -1;
        for (uint32_t j = 0; j < ctx->dataWin->objt.count; ++j) {
            const GameObject* object = &ctx->dataWin->objt.objects[j];
            if (object->present && strcmp(object->name, objects[i].name) == 0) {
                *objects[i].index = (int32_t)j;
                break;
            }
        }
        if (*objects[i].index < 0) return;
    }
    cache.driveSound = -1;
    for (uint32_t i = 0; i < ctx->dataWin->sond.count; ++i) {
        if (strcmp(ctx->dataWin->sond.sounds[i].name, "snd_drive") == 0) {
            cache.driveSound = (int32_t)i;
            break;
        }
    }
    if (cache.driveSound < 0) return;
#define RESOLVE_SELF(name) cache.name = NativeScript_getSelfVarID(ctx, #name);
    HERO_VARS(RESOLVE_SELF)
#undef RESOLVE_SELF
    VM_registerNativeScript(ctx, "gml_Object_o_coaster_hero_Step_0", coasterHeroStep);
    VM_registerNativeScript(ctx, "gml_Object_o_coaster_hero_Step_2", coasterHeroEndStep);
    VM_registerNativeScript(ctx, "gml_Object_o_coaster_hero_Draw_0", coasterHeroDraw);
}
