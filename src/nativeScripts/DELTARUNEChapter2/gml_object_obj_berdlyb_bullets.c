#include "nativeScripts/native_runtime.h"
#include "nativeScripts/native_scripts.h"

#include "instance.h"
#include "random.h"
#include "renderer.h"
#include "runner.h"
#include "stb_ds.h"
#include "vm_builtins.h"

#include <math.h>
#include <string.h>

#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

#define BERDLY_BULLET_VARS(X) \
    X(grazed) X(grazetimer) X(destroyonhit) X(target) X(inv) X(damage) X(element) \
    X(grazepoints) X(timepoints) X(active) X(updateimageangle) X(wall_destroy) \
    X(maxSpeed) X(flipSpeed) X(flipTimer) X(timer) X(middespawn) X(traveldistance) \
    X(maxdistance) X(firstwave) X(spindir) X(start_angle) X(init) X(fadetimer) X(i) X(xflip) \
    X(bulletPath) X(spawnrate) X(spawntimer) X(spawnchild) X(childOffset) X(childgraze) X(d) \
    X(___myrememberx) X(___myremembery) X(startx) X(starty) X(phase) X(lerpPoint) \
    X(rotationSpeed) X(rotationDir) X(fireoffset) X(targetAngle) X(delay) X(difficulty) \
    X(color_timer) X(ease) X(spin) X(spinspeed) X(bottomfade)

enum {
    BERDLY_TORNADO,
    BERDLY_SPEAR,
    BERDLY_TRAIL,
    BERDLY_CHIRASHI,
    BERDLY_MINI,
    BERDLY_HEART,
    BERDLY_ARENA,
    BERDLY_OBJECT_COUNT
};

static struct {
#define DECLARE_ID(name) int32_t name;
    BERDLY_BULLET_VARS(DECLARE_ID)
#undef DECLARE_ID
    int32_t objects[BERDLY_OBJECT_COUNT];
    int32_t rocketSound;
    float firstWaveSpeed;
    BuiltinFunc pathStart;
} cache;

#define BULLET_GET(inst, name) Instance_getSelfVar((inst), cache.name)
#define BULLET_REAL(inst, name) RValue_toReal(BULLET_GET(inst, name))
#define BULLET_SET(inst, name, value) Instance_setSelfVar((inst), cache.name, RValue_makeReal((GMLReal)(value)))
#define BULLET_CMP(a, b) NativeScript_compareReals((a), (b), epsilon)
#define BULLET_EQ(inst, name, value) (BULLET_CMP(BULLET_REAL(inst, name), (value)) == 0)

static void berdlyBulletInit(Instance* self) {
    BULLET_SET(self, grazed, 0);
    BULLET_SET(self, grazetimer, 0);
    BULLET_SET(self, destroyonhit, 1);
    BULLET_SET(self, target, 0);
    BULLET_SET(self, inv, 60);
    BULLET_SET(self, damage, 10);
    BULLET_SET(self, element, 0);
    BULLET_SET(self, grazepoints, 1);
    BULLET_SET(self, timepoints, 1);
    BULLET_SET(self, active, 1);
    BULLET_SET(self, updateimageangle, 0);
}

static void berdlyBulletSet(VMContext* ctx, Instance* inst, int16_t var, GMLReal value) {
    VMBuiltins_setVariable(ctx, inst, var, nullptr, RValue_makeReal(value), -1);
}

static GMLReal berdlyBulletLerp(GMLReal a, GMLReal b, GMLReal amount) {
    GMLReal result = a + (b - a) * amount;
#ifdef USE_FLOAT_REALS
    if (result == a && a != b) result = GMLReal_nextafter(a, b);
#endif
    return result;
}

static GMLReal berdlyBulletDirection(GMLReal x1, GMLReal y1, GMLReal x2, GMLReal y2) {
    GMLReal x = x2 - x1;
    GMLReal y = y2 - y1;
    if (x == 0) {
        if (y > 0) return 270;
        if (y < 0) return 90;
        return 0;
    }
    GMLReal angle = 180.0 * GMLReal_atan2(y, x) / M_PI;
    angle = GMLReal_bankersRound(angle * 1000000.0) / 1000000.0;
    return angle <= 0 ? -angle : 360 - angle;
}

static GMLReal berdlyBulletAngleDifference(GMLReal source, GMLReal destination) {
    return GMLReal_fmod(GMLReal_fmod(source - destination, 360.0) + 540.0, 360.0) - 180.0;
}

static GMLReal berdlyBulletLengthX(GMLReal length, GMLReal direction) {
    GMLReal angle = direction * (M_PI / 180.0);
    GMLReal value = length * GMLReal_cos(angle);
    return GMLReal_fabs(value) < (GMLReal)1e-4 ? 0 : value;
}

static GMLReal berdlyBulletLengthY(GMLReal length, GMLReal direction) {
    GMLReal angle = direction * (M_PI / 180.0);
    GMLReal value = -length * GMLReal_sin(angle);
    return GMLReal_fabs(value) < (GMLReal)1e-4 ? 0 : value;
}

static GMLReal berdlyBulletRandom(Runner* runner, GMLReal low, GMLReal high) {
    return low + ((GMLReal)Random_nextUInt32(&runner->random) / (GMLReal)BS_RAND_MAX) * (high - low);
}

static Instance* berdlyChildBullet(VMContext* ctx, Instance* parent, int32_t object) {
    Instance* child = Runner_createInstance(ctx->runner, parent->x, parent->y, object);
    if (child == nullptr) return nullptr;
    if (ctx->creatorVarID >= 0)
        Instance_setSelfVar(child, ctx->creatorVarID, RValue_makeReal((GMLReal)parent->instanceId));
    const int32_t inherited[] = {
        cache.damage, cache.grazepoints, cache.timepoints, cache.inv,
        cache.target, cache.grazed, cache.grazetimer,
    };
    GMLReal epsilon = ctx->runner->mathEpsilon;
    for (size_t i = 0; i < sizeof(inherited) / sizeof(inherited[0]); ++i) {
        RValue value = Instance_getSelfVar(parent, inherited[i]);
        if (BULLET_CMP(RValue_toReal(value), -1) != 0)
            Instance_setSelfVar(child, inherited[i], value);
    }
    Instance_setSelfVar(child, cache.element, BULLET_GET(parent, element));
    return child;
}

static bool berdlyTornadoCreate(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    berdlyBulletInit(self);
    self->imageAlpha = 0;
    if (VM_findInstanceByTarget(ctx, cache.objects[BERDLY_HEART]) == nullptr)
        Runner_destroyInstance(ctx->runner, self, true);
    BULLET_SET(self, wall_destroy, 1);
    BULLET_SET(self, maxSpeed, 8);
    berdlyBulletSet(ctx, self, BUILTIN_VAR_SPEED, 0);
    BULLET_SET(self, destroyonhit, 0);
    BULLET_SET(self, flipSpeed, 4);
    BULLET_SET(self, flipTimer, 0);
    BULLET_SET(self, timer, -10);
    BULLET_SET(self, middespawn, 0);
    BULLET_SET(self, traveldistance, 0);
    BULLET_SET(self, maxdistance, 400);
    BULLET_SET(self, firstwave, 0);
    BULLET_SET(self, spindir, 0);
    BULLET_SET(self, start_angle, 0);
    Instance_setSelfVar(self, cache.init, RValue_makeBool(false));
    *outResult = RValue_makeUndefined();
    return true;
}

static bool berdlyTornadoBeginStep(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    GMLReal epsilon = ctx->runner->mathEpsilon;
    if (BULLET_EQ(self, firstwave, 1)) {
        berdlyBulletSet(ctx, self, BUILTIN_VAR_SPEED, cache.firstWaveSpeed);
        BULLET_SET(self, i, 50);
        BULLET_SET(self, firstwave, 2);
    } else if (BULLET_EQ(self, firstwave, 2)) {
        berdlyBulletSet(ctx, self, BUILTIN_VAR_SPEED, 0);
        BULLET_SET(self, fadetimer, 50);
        BULLET_SET(self, firstwave, -1);
    } else if (BULLET_CMP(BULLET_REAL(self, timer), 0) >= 0) {
        GMLReal speed = -(-(GMLReal)3.5 +
            GMLReal_sin((BULLET_REAL(self, timer) + (GMLReal)15.707963267948966) / 10) * (GMLReal)3.5);
        berdlyBulletSet(ctx, self, BUILTIN_VAR_SPEED, speed);
        if (RValue_toBool(BULLET_GET(self, middespawn)) &&
            BULLET_CMP(BULLET_REAL(self, traveldistance), 110) < 0)
            berdlyBulletSet(ctx, self, BUILTIN_VAR_SPEED, (GMLReal)self->speed / 2);
    }
    BULLET_SET(self, traveldistance, BULLET_REAL(self, traveldistance) + self->speed);
    BULLET_SET(self, timer, BULLET_REAL(self, timer) + 1);
    *outResult = RValue_makeUndefined();
    return true;
}

static bool berdlyTornadoStep(VMContext* ctx, RValue* outResult) {
    Runner* runner = ctx->runner;
    Instance* self = ctx->currentCallFrame->self;
    GMLReal epsilon = runner->mathEpsilon;
    if (!RValue_toBool(BULLET_GET(self, init))) {
        Instance_setSelfVar(self, cache.init, RValue_makeBool(true));
        BULLET_SET(self, start_angle, GMLReal_fmod((GMLReal)self->direction + 180, 360) + 15);
    }
    if (RValue_toBool(BULLET_GET(self, middespawn)) &&
        BULLET_CMP(BULLET_REAL(self, traveldistance), BULLET_REAL(self, maxdistance)) >= 0)
        Runner_destroyInstance(runner, self, true);
    GMLReal spin = BULLET_REAL(self, spindir);
    if (BULLET_CMP(spin, 0) != 0) {
        Instance* arena = VM_findInstanceByTarget(ctx, cache.objects[BERDLY_ARENA]);
        GMLReal centerX = arena != nullptr ? (GMLReal)arena->x : 0;
        GMLReal centerY = arena != nullptr ? (GMLReal)arena->y : 0;
        GMLReal dx = centerX - self->x;
        GMLReal dy = centerY - self->y;
        GMLReal distance = GMLReal_sqrt(dx * dx + dy * dy);
        GMLReal angle = BULLET_REAL(self, start_angle) +
            ((distance / 103) * spin * (GMLReal)22.5) + ((-spin * BULLET_REAL(self, timer)) / 3);
        berdlyBulletSet(ctx, self, BUILTIN_VAR_X, centerX + berdlyBulletLengthX(distance, angle));
        berdlyBulletSet(ctx, self, BUILTIN_VAR_Y, centerY + berdlyBulletLengthY(distance, angle));
        berdlyBulletSet(ctx, self, BUILTIN_VAR_DIRECTION,
            berdlyBulletDirection(self->x, self->y, centerX, centerY));
    } else if (BULLET_EQ(self, wall_destroy, 1)) {
        GMLCamera* camera = Runner_getCameraForView(runner, 0);
        GMLReal x = camera != nullptr ? (GMLReal)camera->viewX : -1;
        GMLReal y = camera != nullptr ? (GMLReal)camera->viewY : -1;
        if (BULLET_CMP(self->x, x - 80) < 0 || BULLET_CMP(self->x, x + 760) > 0 ||
            BULLET_CMP(self->y, y - 80) < 0 || BULLET_CMP(self->y, y + 580) > 0)
            Runner_destroyInstance(runner, self, true);
    }
    if (BULLET_EQ(self, updateimageangle, 1))
        berdlyBulletSet(ctx, self, BUILTIN_VAR_IMAGE_ANGLE, self->direction);
    *outResult = RValue_makeUndefined();
    return true;
}

static bool berdlyTornadoDraw(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    GMLReal epsilon = ctx->runner->mathEpsilon;
    if (RValue_toBool(BULLET_GET(self, init)) && BULLET_CMP(self->imageAlpha, 1) < 0 &&
        BULLET_CMP(BULLET_REAL(self, firstwave), 0) <= 0) {
        GMLReal alpha = self->imageAlpha;
        if (RValue_toBool(BULLET_GET(self, middespawn)) && BULLET_EQ(self, firstwave, 0)) {
            GMLReal timer = BULLET_REAL(self, timer);
            GMLReal amount = BULLET_CMP(timer, 65) == 0 ? 0 : -15 / (timer - 65);
            GMLReal target = berdlyBulletLerp((GMLReal)0.25, 1, amount);
            target = GMLReal_fmin(GMLReal_fmax(target, (GMLReal)0.25), 1);
            int cmp = BULLET_CMP(alpha, target);
            if (cmp > 0) alpha = GMLReal_fmax(alpha - (GMLReal)0.1, target);
            else if (cmp < 0) alpha = GMLReal_fmin(alpha + (GMLReal)0.1, target);
        } else {
            alpha += (GMLReal)0.1;
        }
        self->imageAlpha = (float)alpha;
    }
    GMLReal flip = BULLET_CMP(BULLET_REAL(self, flipTimer), 0) < 0 ? -1 : 1;
    BULLET_SET(self, xflip, flip);
    GMLReal timer = BULLET_REAL(self, flipTimer) + 1;
    BULLET_SET(self, flipTimer, timer);
    GMLReal speed = BULLET_REAL(self, flipSpeed);
    if (BULLET_CMP(timer, speed) >= 0) BULLET_SET(self, flipTimer, timer - speed * 2);
    Renderer* renderer = ctx->runner->renderer;
    if (renderer != nullptr)
        Renderer_drawSpriteExt(renderer, self->spriteIndex, 0, self->x, self->y,
            (float)flip, 1, 0, self->imageBlend, self->imageAlpha);
    *outResult = RValue_makeUndefined();
    return true;
}

static bool berdlySpearCreate(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    berdlyBulletInit(self);
    self->imageAlpha = 1;
    if (VM_findInstanceByTarget(ctx, cache.objects[BERDLY_HEART]) == nullptr)
        Runner_destroyInstance(ctx->runner, self, true);
    BULLET_SET(self, wall_destroy, 1);
    BULLET_SET(self, init, 0);
    BULLET_SET(self, bulletPath, 0);
    BULLET_SET(self, spawnrate, -1);
    BULLET_SET(self, spawntimer, 0);
    BULLET_SET(self, spawnchild, 0);
    BULLET_SET(self, timer, 4);
    BULLET_SET(self, childOffset, Random_nextUInt32(&ctx->runner->random) % 2 == 0 ? 90 : -90);
    *outResult = RValue_makeUndefined();
    return true;
}

static bool berdlySpearStep(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    Runner* runner = ctx->runner;
    GMLReal epsilon = runner->mathEpsilon;
    if (BULLET_EQ(self, init, 0)) {
        AudioSystem* audio = runner->audioSystem;
        if (audio != nullptr) {
            audio->vtable->stopSound(audio, cache.rocketSound);
            audio->vtable->playSound(audio, cache.rocketSound, 50, false);
        }
        BULLET_SET(self, init, 1);
        BULLET_SET(self, timer, 2);
        RValue args[] = { BULLET_GET(self, bulletPath), RValue_makeReal(21),
            RValue_makeInt32(0), RValue_makeBool(false) };
        RValue result = cache.pathStart(ctx, args, 4);
        RValue_free(&result);
    }
    if (BULLET_CMP(BULLET_REAL(self, spawnrate), 0) >= 0) {
        if (BULLET_CMP(BULLET_REAL(self, spawntimer), BULLET_REAL(self, spawnrate)) == 0) {
            Instance* child = berdlyChildBullet(ctx, self, cache.objects[BERDLY_TRAIL]);
            BULLET_SET(self, d, child != nullptr ? (GMLReal)child->instanceId : INSTANCE_NOONE);
            if (child != nullptr) {
                Instance_setSelfVar(child, cache.grazepoints, BULLET_GET(self, childgraze));
                berdlyBulletSet(ctx, child, BUILTIN_VAR_IMAGE_ANGLE, self->direction);
            }
            BULLET_SET(self, spawntimer, 0);
        } else {
            BULLET_SET(self, spawntimer, BULLET_REAL(self, spawntimer) + 1);
        }
    }
    if (BULLET_CMP(BULLET_REAL(self, spawnchild), 1) >= 0) {
        GMLReal timer = BULLET_REAL(self, timer) - 1;
        BULLET_SET(self, timer, timer);
        if (BULLET_CMP(timer, 0) <= 0) {
            BULLET_SET(self, i, 0);
            while (BULLET_CMP(BULLET_REAL(self, i), BULLET_REAL(self, spawnchild)) < 0) {
                Instance* child = berdlyChildBullet(ctx, self, cache.objects[BERDLY_MINI]);
                BULLET_SET(self, d, child != nullptr ? (GMLReal)child->instanceId : INSTANCE_NOONE);
                if (child != nullptr) {
                    Instance_setSelfVar(child, cache.grazepoints, BULLET_GET(self, childgraze));
                    berdlyBulletSet(ctx, child, BUILTIN_VAR_DIRECTION,
                        (GMLReal)self->direction + BULLET_REAL(self, childOffset));
                    if (BULLET_EQ(self, spawnchild, 2)) {
                        berdlyBulletSet(ctx, child, BUILTIN_VAR_X,
                            (GMLReal)child->x + berdlyBulletLengthX(3, child->direction));
                        berdlyBulletSet(ctx, child, BUILTIN_VAR_Y,
                            (GMLReal)child->y + berdlyBulletLengthY(3, child->direction));
                    }
                    berdlyBulletSet(ctx, child, BUILTIN_VAR_IMAGE_ANGLE,
                        (GMLReal)self->direction + BULLET_REAL(self, childOffset));
                    BULLET_SET(child, updateimageangle, 1);
                }
                BULLET_SET(self, timer, 2);
                if (BULLET_EQ(self, i, 0))
                    BULLET_SET(self, childOffset, BULLET_REAL(self, childOffset) * -1);
                BULLET_SET(self, i, BULLET_REAL(self, i) + 1);
            }
        }
    }
    berdlyBulletSet(ctx, self, BUILTIN_VAR_IMAGE_ANGLE, self->direction);
    *outResult = RValue_makeUndefined();
    return true;
}

static bool berdlySpearDestroy(VMContext* ctx, RValue* outResult) {
    ctx->currentCallFrame->self->pathIndex = -1;
    *outResult = RValue_makeUndefined();
    return true;
}

static bool berdlySpearKeyPress(VMContext* ctx, RValue* outResult) {
    (void)ctx;
    *outResult = RValue_makeUndefined();
    return true;
}

static bool berdlyTrailCreate(VMContext* ctx, RValue* outResult) {
    berdlyBulletInit(ctx->currentCallFrame->self);
    *outResult = RValue_makeUndefined();
    return true;
}

static bool berdlyTrailAnimationEnd(VMContext* ctx, RValue* outResult) {
    Runner_destroyInstance(ctx->runner, ctx->currentCallFrame->self, true);
    *outResult = RValue_makeUndefined();
    return true;
}

static bool berdlyMiniCreate(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    berdlyBulletInit(self);
    BULLET_SET(self, spin, 0);
    BULLET_SET(self, spinspeed, 0);
    self->imageAlpha = 1;
    if (VM_findInstanceByTarget(ctx, cache.objects[BERDLY_HEART]) == nullptr)
        Runner_destroyInstance(ctx->runner, self, true);
    BULLET_SET(self, wall_destroy, 1);
    BULLET_SET(self, bottomfade, 0);
    VMBuiltins_setVariable(ctx, self, BUILTIN_VAR_ALARM, "alarm", RValue_makeInt32(30), 0);
    self->imageSpeed = 0;
    berdlyBulletSet(ctx, self, BUILTIN_VAR_IMAGE_XSCALE, (GMLReal)0.5);
    berdlyBulletSet(ctx, self, BUILTIN_VAR_IMAGE_YSCALE, (GMLReal)0.5);
    berdlyBulletSet(ctx, self, BUILTIN_VAR_DEPTH, self->depth + 1);
    *outResult = RValue_makeUndefined();
    return true;
}

static bool berdlyMiniStep(VMContext* ctx, RValue* outResult) {
    NativeChapter2_regularBulletStep(ctx, outResult);
    Instance* self = ctx->currentCallFrame->self;
    GMLReal epsilon = ctx->runner->mathEpsilon;
    if (BULLET_CMP(self->speed, 1) > 0) {
        Instance* arena = VM_findInstanceByTarget(ctx, cache.objects[BERDLY_ARENA]);
        GMLReal minY = 0, maxY = 0;
        if (arena != nullptr) {
            GMLReal height = (uint32_t)arena->spriteIndex < ctx->dataWin->sprt.count
                ? (GMLReal)ctx->dataWin->sprt.sprites[arena->spriteIndex].height * arena->imageYscale : 0;
            minY = (GMLReal)arena->y - height / 2;
            maxY = (GMLReal)arena->y + height / 2;
        }
        if (BULLET_CMP(self->y, minY - 40) < 0 || BULLET_CMP(self->y, maxY + 40) > 0)
            self->imageAlpha = (float)((GMLReal)self->imageAlpha - (GMLReal)0.1);
    }
    if (BULLET_CMP(self->imageAlpha, 0) <= 0)
        Runner_destroyInstance(ctx->runner, self, true);
    *outResult = RValue_makeUndefined();
    return true;
}

static bool berdlyMiniAlarm(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    berdlyBulletSet(ctx, self, BUILTIN_VAR_SPEED, (GMLReal)0.5);
    self->friction = -0.4f;
    *outResult = RValue_makeUndefined();
    return true;
}

static bool berdlyChirashiCreate(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    Runner* runner = ctx->runner;
    berdlyBulletInit(self);
    BULLET_SET(self, active, 0);
    BULLET_SET(self, ___myrememberx, self->x);
    BULLET_SET(self, ___myremembery, self->y);
    BULLET_SET(self, startx, self->x);
    BULLET_SET(self, starty, self->y);
    BULLET_SET(self, phase, 0);
    BULLET_SET(self, lerpPoint, 0);
    BULLET_SET(self, rotationSpeed, Random_nextUInt32(&runner->random) % 26 + 5);
    BULLET_SET(self, rotationDir, 1);
    if (Random_nextUInt32(&runner->random) % 2 == 0) BULLET_SET(self, rotationDir, -1);
    BULLET_SET(self, fireoffset, Random_nextUInt32(&runner->random) % 6);
    BULLET_SET(self, targetAngle, 0);
    BULLET_SET(self, timer, 0);
    BULLET_SET(self, delay, 0);
    BULLET_SET(self, difficulty, 0);
    BULLET_SET(self, color_timer, 0);
    BULLET_SET(self, start_angle, -999);
    self->imageSpeed = 0;
    *outResult = RValue_makeUndefined();
    return true;
}

static bool berdlyChirashiStep(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    Runner* runner = ctx->runner;
    GMLReal epsilon = runner->mathEpsilon;
    GMLReal phase = BULLET_REAL(self, phase);
    if (BULLET_CMP(phase, 1) > 0 && self->imageBlend != 0xFFFFFF) {
        GMLReal timer = BULLET_REAL(self, color_timer) + (GMLReal)0.1;
        BULLET_SET(self, color_timer, timer);
        self->imageBlend = Color_lerp(0x808080, 0xFFFFFF, (float)timer);
    }
    int32_t state = -1;
    for (int32_t i = 0; i <= 5; ++i) {
        if (BULLET_CMP(phase, i) == 0) {
            state = i;
            break;
        }
    }
    switch (state) {
        case 0:
            if (BULLET_EQ(self, delay, 0)) self->imageAlpha = 0;
            if (BULLET_CMP(BULLET_REAL(self, delay), BULLET_REAL(self, timer)) >= 0) {
                self->imageAlpha = 1;
                BULLET_SET(self, phase, phase + 1);
            } else {
                BULLET_SET(self, delay, BULLET_REAL(self, delay) + 1);
            }
            break;
        case 1: {
            GMLReal point = BULLET_REAL(self, lerpPoint);
            GMLReal amount = point / 15;
            GMLReal ease = -1 * amount * (amount - 2);
            BULLET_SET(self, ease, ease);
            berdlyBulletSet(ctx, self, BUILTIN_VAR_X,
                berdlyBulletLerp(BULLET_REAL(self, startx), BULLET_REAL(self, ___myrememberx), ease));
            berdlyBulletSet(ctx, self, BUILTIN_VAR_Y,
                berdlyBulletLerp(BULLET_REAL(self, starty), BULLET_REAL(self, ___myremembery), ease));
            BULLET_SET(self, lerpPoint, point + 1);
            berdlyBulletSet(ctx, self, BUILTIN_VAR_IMAGE_ANGLE,
                self->imageAngle + BULLET_REAL(self, rotationSpeed) * BULLET_REAL(self, rotationDir));
            if (BULLET_CMP(BULLET_REAL(self, lerpPoint), 15) > 0) BULLET_SET(self, phase, phase + 1);
            break;
        }
        case 2: {
            GMLReal target = BULLET_REAL(self, targetAngle);
            if (BULLET_EQ(self, difficulty, 1)) {
                target = (205 - ((target - 205) * (GMLReal)0.75)) +
                    berdlyBulletRandom(runner, -10, 10);
            } else {
                bool easy = BULLET_EQ(self, difficulty, 0);
                Instance* destination = VM_findInstanceByTarget(ctx,
                    cache.objects[easy ? BERDLY_HEART : BERDLY_ARENA]);
                GMLReal x = destination != nullptr ? (GMLReal)destination->x : 0;
                GMLReal y = destination != nullptr ? (GMLReal)destination->y : 0;
                target = berdlyBulletDirection(BULLET_REAL(self, ___myrememberx),
                    BULLET_REAL(self, ___myremembery), x, y);
                if (easy) {
                    target += berdlyBulletRandom(runner, -10, 10);
                } else {
                    target = 210 - ((target - 210) * (GMLReal)1.1);
                }
            }
            BULLET_SET(self, targetAngle, target);
        }
#if defined(__GNUC__) || defined(__clang__)
        __attribute__((fallthrough));
#endif
        case 3: {
            GMLReal timer = BULLET_REAL(self, timer) + 1;
            BULLET_SET(self, timer, timer);
            GMLReal speed = BULLET_REAL(self, rotationSpeed);
            if (BULLET_CMP(speed, 2) > 0) BULLET_SET(self, rotationSpeed, speed - 1);
            berdlyBulletSet(ctx, self, BUILTIN_VAR_IMAGE_ANGLE,
                self->imageAngle + BULLET_REAL(self, rotationSpeed) * BULLET_REAL(self, rotationDir));
            if (BULLET_CMP(timer, 6 + BULLET_REAL(self, fireoffset) / 2) >= 0) {
                BULLET_SET(self, timer, 0);
                BULLET_SET(self, phase, BULLET_REAL(self, phase) + 1);
                GMLReal difference = berdlyBulletAngleDifference(self->imageAngle, BULLET_REAL(self, targetAngle));
                GMLReal direction = difference < 0 ? -1 : 1;
                BULLET_SET(self, rotationDir, direction);
            }
            break;
        }
        case 4: {
            GMLReal difference = berdlyBulletAngleDifference(self->imageAngle, BULLET_REAL(self, targetAngle));
            berdlyBulletSet(ctx, self, BUILTIN_VAR_IMAGE_ANGLE, self->imageAngle +
                GMLReal_fmin(GMLReal_fabs(difference), 40) * BULLET_REAL(self, rotationDir));
            GMLReal timer = BULLET_REAL(self, timer) + 1;
            BULLET_SET(self, timer, timer);
            if (BULLET_CMP(timer, 4 + BULLET_REAL(self, fireoffset) / 2) >= 0) {
                GMLReal target = BULLET_REAL(self, targetAngle);
                berdlyBulletSet(ctx, self, BUILTIN_VAR_DIRECTION, target);
                berdlyBulletSet(ctx, self, BUILTIN_VAR_IMAGE_ANGLE, target);
                Instance_setSelfVar(self, cache.active, RValue_makeBool(true));
                BULLET_SET(self, phase, BULLET_REAL(self, phase) + 1);
                self->gravity = (float)berdlyBulletRandom(runner, (GMLReal)0.5, (GMLReal)0.7);
                self->gravityDirection = (float)target;
                berdlyBulletSet(ctx, self, BUILTIN_VAR_SPEED, -2);
            }
            break;
        }
        case 5: {
            GMLReal frame = 0;
            GMLReal lower = (uint32_t)self->spriteIndex < ctx->dataWin->sprt.count
                ? (GMLReal)ctx->dataWin->sprt.sprites[self->spriteIndex].textureCount - 1 : -1;
            GMLReal upper = GMLReal_floor((GMLReal)self->speed / 2);
            if (lower > frame) frame = lower;
            if (frame > upper) frame = upper;
            self->imageIndex = (float)frame;
            break;
        }
        default:
            break;
    }
    *outResult = RValue_makeUndefined();
    return true;
}

void NativeChapter2BerdlyBullets_register(VMContext* ctx) {
    static const char* const objects[BERDLY_OBJECT_COUNT] = {
        "obj_berdlyb_tornado", "obj_berdlyb_spearblast_bullet",
        "obj_berdlyb_spearblast_trail", "obj_berdlyb_chirashibullet",
        "obj_berdlyb_spearblast_mini", "obj_heart", "obj_growtangle",
    };
    for (int32_t i = 0; i < BERDLY_OBJECT_COUNT; ++i) {
        cache.objects[i] = -1;
        for (uint32_t j = 0; j < ctx->dataWin->objt.count; ++j) {
            const GameObject* object = &ctx->dataWin->objt.objects[j];
            if (object->present && strcmp(object->name, objects[i]) == 0) {
                cache.objects[i] = (int32_t)j;
                break;
            }
        }
        if (cache.objects[i] < 0) return;
    }
    cache.rocketSound = -1;
    for (uint32_t i = 0; i < ctx->dataWin->sond.count; ++i) {
        if (strcmp(ctx->dataWin->sond.sounds[i].name, "snd_rocket") == 0) {
            cache.rocketSound = (int32_t)i;
            break;
        }
    }
    cache.pathStart = VM_findBuiltin(ctx, "path_start");
    if (cache.rocketSound < 0 || cache.pathStart == nullptr) return;
#define RESOLVE_SELF(name) cache.name = NativeScript_getSelfVarID(ctx, #name);
    BERDLY_BULLET_VARS(RESOLVE_SELF)
#undef RESOLVE_SELF
    cache.firstWaveSpeed = 0;
    for (int32_t i = 0; i < 50; ++i) {
        GMLReal delta = -(-(GMLReal)1.75 +
            GMLReal_sin((i + (GMLReal)15.707963267948966) / 10) * (GMLReal)1.75);
        cache.firstWaveSpeed = (float)((GMLReal)cache.firstWaveSpeed + delta);
    }
    VM_registerNativeScript(ctx, "gml_Object_obj_berdlyb_tornado_Create_0", berdlyTornadoCreate);
    VM_registerNativeScript(ctx, "gml_Object_obj_berdlyb_tornado_Step_1", berdlyTornadoBeginStep);
    VM_registerNativeScript(ctx, "gml_Object_obj_berdlyb_tornado_Step_0", berdlyTornadoStep);
    VM_registerNativeScript(ctx, "gml_Object_obj_berdlyb_tornado_Draw_0", berdlyTornadoDraw);
    VM_registerNativeScript(ctx, "gml_Object_obj_berdlyb_spearblast_bullet_Create_0", berdlySpearCreate);
    VM_registerNativeScript(ctx, "gml_Object_obj_berdlyb_spearblast_bullet_Step_0", berdlySpearStep);
    VM_registerNativeScript(ctx, "gml_Object_obj_berdlyb_spearblast_bullet_Destroy_0", berdlySpearDestroy);
    VM_registerNativeScript(ctx, "gml_Object_obj_berdlyb_spearblast_bullet_KeyPress_17", berdlySpearKeyPress);
    VM_registerNativeScript(ctx, "gml_Object_obj_berdlyb_spearblast_trail_Create_0", berdlyTrailCreate);
    VM_registerNativeScript(ctx, "gml_Object_obj_berdlyb_spearblast_trail_Other_7", berdlyTrailAnimationEnd);
    VM_registerNativeScript(ctx, "gml_Object_obj_berdlyb_chirashibullet_Create_0", berdlyChirashiCreate);
    VM_registerNativeScript(ctx, "gml_Object_obj_berdlyb_chirashibullet_Step_0", berdlyChirashiStep);
    const GameObject* mini = &ctx->dataWin->objt.objects[cache.objects[BERDLY_MINI]];
    if ((uint32_t)mini->parentId >= ctx->dataWin->objt.count ||
        strcmp(ctx->dataWin->objt.objects[mini->parentId].name, "obj_regularbullet") != 0) return;
    ptrdiff_t parentCode = shgeti(ctx->codeIndexByName, "gml_Object_obj_regularbullet_Step_0");
    if (parentCode < 0 || ctx->nativeScriptsByCodeIndex[ctx->codeIndexByName[parentCode].value] !=
        NativeChapter2_regularBulletStep) return;
    VM_registerNativeScript(ctx, "gml_Object_obj_berdlyb_spearblast_mini_Create_0", berdlyMiniCreate);
    VM_registerNativeScript(ctx, "gml_Object_obj_berdlyb_spearblast_mini_Step_0", berdlyMiniStep);
    VM_registerNativeScript(ctx, "gml_Object_obj_berdlyb_spearblast_mini_Alarm_0", berdlyMiniAlarm);
}
