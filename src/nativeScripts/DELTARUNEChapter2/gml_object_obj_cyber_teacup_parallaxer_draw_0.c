#include "nativeScripts/native_runtime.h"
#include "nativeScripts/native_scripts.h"

#include "instance.h"
#include "renderer.h"
#include "runner.h"

#include <string.h>

#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

#define TEACUP_PARALLAX_VARS(X) \
    X(bg_y_pos) X(bg_y_pos_alt) X(bg_x_pos) X(sprite_init) X(ground_height) \
    X(sky_height) X(starry_sky_height) X(stars_height) X(sky_blue) X(sky_blue_dark) \
    X(xx) X(yy) X(buildoffset) X(siner) X(room_scale)

static struct {
#define DECLARE_ID(name) int32_t name;
    TEACUP_PARALLAX_VARS(DECLARE_ID)
#undef DECLARE_ID
    int32_t clouds, sky, starrySky, stars, stars2, stars3, buildings, lights, ground, blackTile;
} cache;

#define PARALLAX_REAL(name) RValue_toReal(Instance_getSelfVar(self, cache.name))
#define PARALLAX_SET(name, value) Instance_setSelfVar(self, cache.name, RValue_makeReal((GMLReal)(value)))

static void teacupParallaxRectangle(Renderer* renderer, GMLReal x1, GMLReal y1,
    GMLReal x2, GMLReal y2, uint32_t color) {
    renderer->drawColor = color;
    renderer->vtable->drawRectangle(renderer, (float)x1, (float)y1, (float)x2, (float)y2,
        color, renderer->drawAlpha, false);
}

static bool teacupParallaxDraw(VMContext* ctx, RValue* outResult) {
    Runner* runner = ctx->runner;
    Renderer* renderer = runner->renderer;
    if (renderer == nullptr) return false;
    Instance* self = ctx->currentCallFrame->self;
    GMLCamera* camera = Runner_getCameraForView(runner, 0);
    GMLReal cameraX = camera != nullptr ? (GMLReal)camera->viewX : -1;
    GMLReal cameraY = camera != nullptr ? (GMLReal)camera->viewY : -1;
    GMLReal roomWidth = runner->currentRoom->width;
    GMLReal roomHeight = runner->currentRoom->height;
    GMLReal bgY = cameraY * (GMLReal)0.92 + 680;
    GMLReal bgYAlt = (cameraY - 200) * (GMLReal)0.92 + 680;
    GMLReal bgX = cameraX * (GMLReal)0.95;
    PARALLAX_SET(bg_y_pos, bgY);
    PARALLAX_SET(bg_y_pos_alt, bgYAlt);
    PARALLAX_SET(bg_x_pos, bgX);

    if (!RValue_toBool(Instance_getSelfVar(self, cache.sprite_init))) {
        PARALLAX_SET(sprite_init, 1);
        PARALLAX_SET(ground_height, ctx->dataWin->sprt.sprites[cache.ground].height);
        PARALLAX_SET(sky_height, ctx->dataWin->sprt.sprites[cache.sky].height);
        PARALLAX_SET(starry_sky_height, ctx->dataWin->sprt.sprites[cache.starrySky].height);
        PARALLAX_SET(stars_height, ctx->dataWin->sprt.sprites[cache.stars2].height);
    }

    GMLReal groundHeight = PARALLAX_REAL(ground_height);
    GMLReal skyHeight = PARALLAX_REAL(sky_height);
    GMLReal starrySkyHeight = PARALLAX_REAL(starry_sky_height);
    GMLReal starsHeight = PARALLAX_REAL(stars_height);
    uint32_t skyBlue = RValue_toColour(Instance_getSelfVar(self, cache.sky_blue));
    uint32_t skyBlueDark = RValue_toColour(Instance_getSelfVar(self, cache.sky_blue_dark));
    GMLReal right = (GMLReal)self->x + roomWidth;

    NativeChapter2_drawSpriteTiledArea(ctx, cache.clouds, 0, bgX, bgY,
        bgX, bgY, bgX + roomWidth, bgY + groundHeight, 1, 1, 0xFFFFFF, 1);
    NativeChapter2_drawSpriteTiledArea(ctx, cache.sky, 0, 0, bgY - 100,
        0, bgY - 100, right, ((bgY - 100) + skyHeight) - 1, 1, 1, skyBlue, 1);

    GMLReal darkY = cameraY * (GMLReal)0.6 + 1800;
    teacupParallaxRectangle(renderer, 0, 0, roomWidth, darkY,
        Color_lerp(0x800000, 0, 0.7f));
    teacupParallaxRectangle(renderer, 0, darkY, roomWidth, bgY,
        Color_lerp(0x800000, 0, 0.5f));
    NativeChapter2_drawSpriteTiledArea(ctx, cache.sky, 0, 0, darkY,
        0, darkY, right, (darkY + skyHeight) - 1, 1, 1, skyBlueDark, 1);

    GMLReal starY = cameraY * (GMLReal)0.75 + 250;
    GMLReal starX = cameraX * (GMLReal)0.75;
    NativeChapter2_drawSpriteTiledArea(ctx, cache.stars, 0, starX, starY,
        starX, starY, right, starY + starrySkyHeight * (GMLReal)3.5, 1, 1, 0xFFFFFF, 1);
    NativeChapter2_drawSpriteTiledArea(ctx, cache.stars2, 0, starX, starY,
        starX, starY, right, starY + starsHeight * 3, 1, 1, 0xFFFFFF, 1);
    GMLReal starY2 = cameraY * (GMLReal)0.77 + 350;
    GMLReal starX2 = cameraX * (GMLReal)0.77;
    NativeChapter2_drawSpriteTiledArea(ctx, cache.stars3, 0, starX2 + 20, starY2,
        starX2 + 20, starY2, right, starY2 + starsHeight * 2, 1, 1, 0xFFFFFF, 1);

    PARALLAX_SET(xx, cameraX * (GMLReal)0.94);
    PARALLAX_SET(yy, cameraY * (GMLReal)0.86 + 1080);
    renderer->drawAlpha = 0.1f;
    for (int32_t i = 0; i < 19; ++i)
        teacupParallaxRectangle(renderer, -100, bgY, roomWidth + 100, bgY + i * 15,
            Color_lerp(0x800000, 0, (float)(i * (GMLReal)0.05)));

    renderer->drawAlpha = 1;
    PARALLAX_SET(buildoffset, 0);
    NativeChapter2_drawSpriteTiledArea(ctx, cache.buildings, 0, bgX, bgYAlt,
        bgX, bgYAlt, bgX + roomWidth, bgY + groundHeight + 900, 1, 1, 0xFFFFFF, 1);
    NativeChapter2_drawSpriteTiledArea(ctx, cache.buildings, 0, bgX, bgYAlt + 8,
        bgX, bgYAlt + 8, bgX + roomWidth, bgY + 8 + groundHeight + 900, 1, 1, 0x808080, 1);
    GMLReal siner = PARALLAX_REAL(siner) + 1;
    PARALLAX_SET(siner, siner);
    renderer->drawAlpha = 1;
    renderer->vtable->gpuSetBlendMode(renderer, bm_add);
    NativeChapter2_drawSpriteTiledArea(ctx, cache.lights, 0, bgX, bgYAlt + 8,
        bgX, bgY + 8, roomWidth, bgY + 8 + groundHeight, 1, 1, 0xFFFFFF,
        (float)((GMLReal)0.5 + GMLReal_sin(siner / 12) * (GMLReal)0.1));
    renderer->vtable->gpuSetBlendMode(renderer, bm_normal);

    GMLReal groundX = bgX;
    GMLReal groundY = (cameraY * (GMLReal)0.94 + 505) - 100;
    NativeChapter2_drawSpriteTiledArea(ctx, cache.ground, 0, groundX, bgYAlt,
        groundX, groundY, groundX + roomWidth, bgYAlt + groundHeight, 1, 1, 0xFFFFFF, 1);
    NativeChapter2_drawSpriteTiledArea(ctx, cache.ground, 0, groundX, bgYAlt + 8,
        groundX, groundY + 8, groundX + roomWidth, bgYAlt + 8 + groundHeight, 1, 1, 0x808080, 1);
    teacupParallaxRectangle(renderer, groundX, groundY + 440, groundX + roomWidth + 100,
        groundY + 500 + roomHeight + 2, 0);
    teacupParallaxRectangle(renderer, cameraX - 80, groundY + 400, cameraX + 720,
        groundY + 640, Color_lerp(0x404040, 0x800000, 0.3f));
    renderer->drawAlpha = 0.3f;
    for (int32_t i = 0; i < 6; ++i)
        teacupParallaxRectangle(renderer, cameraX - 80, groundY + 380 + i * 20,
            cameraX + 760, groundY + 600, 0);
    renderer->drawAlpha = 1;

    GMLReal roomScale = PARALLAX_REAL(room_scale);
    for (int32_t band = 0; band < 5; ++band) {
        GMLReal y = band == 0 ? ((groundY + 320 + 4) - 40) : (groundY + (320 + band * 40)) - 40;
        float scaleY = band == 0 ? 0.9f : 1;
        for (int32_t i = 0; i < 2 * band + 1; ++i)
            Renderer_drawSpriteExt(renderer, cache.blackTile, 0, 0, (float)y,
                (float)roomScale, scaleY, 0, 0xFFFFFF, 1);
    }
    teacupParallaxRectangle(renderer, -100, (groundY + 400) - 40, 2000, roomHeight + 10, 0);
    *outResult = RValue_makeUndefined();
    return true;
}

void NativeChapter2TeacupParallaxDraw_register(VMContext* ctx) {
    cache.clouds = -1;
    cache.sky = -1;
    cache.starrySky = -1;
    cache.stars = -1;
    cache.stars2 = -1;
    cache.stars3 = -1;
    cache.buildings = -1;
    cache.lights = -1;
    cache.ground = -1;
    cache.blackTile = -1;
    for (uint32_t i = 0; i < ctx->dataWin->sprt.count; ++i) {
        const Sprite* sprite = &ctx->dataWin->sprt.sprites[i];
        if (!sprite->present) continue;
        if (strcmp(sprite->name, "spr_bg_cyber_parallax_clouds") == 0) cache.clouds = (int32_t)i;
        else if (strcmp(sprite->name, "spr_cyber_starry_sky_white") == 0) cache.sky = (int32_t)i;
        else if (strcmp(sprite->name, "spr_cyber_starry_sky") == 0) cache.starrySky = (int32_t)i;
        else if (strcmp(sprite->name, "spr_cyber_starry_stars") == 0) cache.stars = (int32_t)i;
        else if (strcmp(sprite->name, "spr_cyber_starry_stars_2") == 0) cache.stars2 = (int32_t)i;
        else if (strcmp(sprite->name, "spr_cyber_starry_stars_3") == 0) cache.stars3 = (int32_t)i;
        else if (strcmp(sprite->name, "spr_bg_cyber_parallax_buildings") == 0) cache.buildings = (int32_t)i;
        else if (strcmp(sprite->name, "spr_bg_cyber_parallax_buildings_lights") == 0) cache.lights = (int32_t)i;
        else if (strcmp(sprite->name, "spr_bg_cyber_parallax_ground") == 0) cache.ground = (int32_t)i;
        else if (strcmp(sprite->name, "spr_blackTile_20alpha") == 0) cache.blackTile = (int32_t)i;
    }
    if (cache.clouds < 0 || cache.sky < 0 || cache.starrySky < 0 || cache.stars < 0 || cache.stars2 < 0 ||
        cache.stars3 < 0 || cache.buildings < 0 || cache.lights < 0 ||
        cache.ground < 0 || cache.blackTile < 0) return;

#define RESOLVE_SELF(name) cache.name = NativeScript_getSelfVarID(ctx, #name);
    TEACUP_PARALLAX_VARS(RESOLVE_SELF)
#undef RESOLVE_SELF
    VM_registerNativeScript(ctx, "gml_Object_obj_cyber_teacup_parallaxer_Draw_0", teacupParallaxDraw);
}
