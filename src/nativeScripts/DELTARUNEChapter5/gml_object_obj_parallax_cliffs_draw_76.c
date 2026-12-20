#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

#include "chapter5_native_common.h"

#include "gml_array.h"
#include "renderer.h"

static struct {
    int32_t platCamera, platswap, maincharaDash, platPlayer, battleback;
    int32_t structBgs, structLayerCount, autoscrollAmt, autoscrollSpeed, cliffLayer, speedX, speedY;
    int32_t hasFountain, fountain, lastCamerax, flowerx, lastFlowerx, flowerspeed, dashSpeedMultiplier;
    int32_t layercount, layers, horizonOffsetDefault, horizonOffsetPlatswap, sunGlowMarkers, sunGlowMarkersArraysize;
    int32_t timer, suny, transitionYscale, dashing, dashspeed, runspeedMax, startXscale, startYscale, startAlpha;
    int32_t hiddenByBattle, musicMode, sunVisible, musicCache, musname, trackpos, trackSegment1, trackSegment2;
    int32_t trackSegment3, musicSunYMin, musicSunLerpspeed, palIndex, nonMusicShadeMode, hasMovingSky;
    int32_t sky, sky2, sky3, iIdx, iWidth, iHeight, iBlend, iUvs, sunColour, palette;
    int32_t pausePlat, currentsong;
    int32_t memberX, memberY, memberXoffset, memberYoffset, memberXpara, memberYpara, memberYorig, memberSwidth;
    int32_t memberBgid;
    Chapter3Builtin layerX, layerY, audioTrackPosition, layerBackgroundAlpha, drawSpriteExt;
    Chapter3Builtin shaderSetUniformF, spriteGetWidth, spriteGetHeight, spriteGetUvs, shaderGetSamplerIndex;
    Chapter3Builtin textureSetStage, spriteGetTexture;
    NativeCallBinding musGetName, setHook, resetHook;
    int32_t paletteMapper;
} cache;

#define SELF(name) Chapter3_getReal(self, cache.name)
#define SET_SELF(name, value) Chapter3_setReal(self, cache.name, (value))

static void resolveMembers(VMContext* ctx) {
    if (cache.memberX >= 0) return;
    cache.memberX = VM_getOrAllocateVarID(ctx, "x");
    cache.memberY = VM_getOrAllocateVarID(ctx, "y");
}

static GMLReal member(Instance* inst, int32_t var) {
    return RValue_toReal(Instance_getSelfVar(inst, var));
}

static void setMember(Instance* inst, int32_t var, GMLReal value) {
    Instance_setSelfVar(inst, var, RValue_makeReal(value));
}

static Instance* structAt(RValue array, int32_t index) {
    if (array.type != RVALUE_ARRAY) return nullptr;
    RValue value = GMLArray_get(array.array, index);
    if (value.type != RVALUE_STRUCT || value.structInst == nullptr) return nullptr;
    return value.structInst;
}

static Instance* structVar(Instance* self, int32_t var) {
    RValue value = Instance_getSelfVar(self, var);
    if (value.type != RVALUE_STRUCT || value.structInst == nullptr) return nullptr;
    return value.structInst;
}

typedef struct {
    Instance* cliffs;
    GMLReal flowerx;
} FlowerAccumulator;

static FlowerAccumulator flowerAccumulator;

static void addPlayerFlower(VMContext* ctx, Instance* self, Instance* inst) {
    (void)self;
    if (!RValue_toBool(Instance_getSelfVar(inst, cache.dashing))) return;
    Instance* cliffs = flowerAccumulator.cliffs;
    GMLReal hspeed = Chapter3_getBuiltin(ctx, inst, BUILTIN_VAR_HSPEED, "hspeed");
    flowerAccumulator.flowerx += (member(cliffs, cache.flowerspeed) * (hspeed / member(inst, cache.dashspeed)) *
        -member(cliffs, cache.dashSpeedMultiplier));
    setMember(cliffs, cache.flowerx, flowerAccumulator.flowerx);
}

static void addDashFlower(VMContext* ctx, Instance* self, Instance* inst) {
    (void)self;
    Instance* cliffs = flowerAccumulator.cliffs;
    GMLReal hspeed = Chapter3_getBuiltin(ctx, inst, BUILTIN_VAR_HSPEED, "hspeed");
    flowerAccumulator.flowerx += (member(cliffs, cache.flowerspeed) * (hspeed / member(inst, cache.runspeedMax)) *
        -member(cliffs, cache.dashSpeedMultiplier));
    setMember(cliffs, cache.flowerx, flowerAccumulator.flowerx);
}

static bool cliffsPreDraw(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    Runner* runner = ctx->runner;
    if (self == nullptr) return false;
    resolveMembers(ctx);
    *outResult = RValue_makeUndefined();
    if (!self->visible) return true;

    RValue structBgs = Instance_getSelfVar(self, cache.structBgs);
    if (structBgs.type != RVALUE_ARRAY) return false;
    int32_t layerCount = GMLArray_length1D(structBgs.array);
    SET_SELF(structLayerCount, layerCount);

    GMLReal cx, cy;
    Instance* camera = Chapter3_resolveInstance(runner, RValue_makeReal(cache.platCamera));
    if (camera != nullptr) {
        cx = Chapter3_getBuiltin(ctx, camera, BUILTIN_VAR_X, "x") - 320;
        cy = Chapter3_getBuiltin(ctx, camera, BUILTIN_VAR_Y, "y") - 240;
    } else {
        cx = Chapter3_cameraX(runner);
        cy = Chapter3_cameraY(runner);
    }

    GMLReal ys = Chapter5_platswapScale(ctx, cache.platswap, cache.transitionYscale);

    Instance* global = ctx->globalScopeInstance;
    if (!RValue_toBool(Instance_getSelfVar(global, cache.pausePlat))) {
        SET_SELF(autoscrollAmt, SELF(autoscrollAmt) + SELF(autoscrollSpeed));
    }

    if (Chapter3_compare(ctx, SELF(cliffLayer), -1) != 0) {
        Chapter3_setBuiltin(ctx, self, BUILTIN_VAR_X, "x", (cx * SELF(speedX)) + Chapter3_getBuiltin(ctx, self, BUILTIN_VAR_XSTART, "xstart"));
        Chapter3_setBuiltin(ctx, self, BUILTIN_VAR_Y, "y", (cy * SELF(speedY)) + Chapter3_getBuiltin(ctx, self, BUILTIN_VAR_YSTART, "ystart"));
        GMLReal newX = GMLReal_bankersRound(Chapter3_getBuiltin(ctx, self, BUILTIN_VAR_X, "x"));
        GMLReal newY = GMLReal_bankersRound(Chapter3_getBuiltin(ctx, self, BUILTIN_VAR_Y, "y"));
        RValue xArgs[] = { Instance_getSelfVar(self, cache.cliffLayer), RValue_makeReal(newX) };
        Chapter3_callVoid(ctx, &cache.layerX, xArgs, 2);
        RValue yArgs[] = { Instance_getSelfVar(self, cache.cliffLayer), RValue_makeReal(newY) };
        Chapter3_callVoid(ctx, &cache.layerY, yArgs, 2);
    }

    if (RValue_toBool(Instance_getSelfVar(self, cache.hasFountain))) {
        Instance* fountain = Chapter3_resolveInstance(runner, Instance_getSelfVar(self, cache.fountain));
        if (fountain == nullptr) return false;
        Chapter3_setBuiltin(ctx, fountain, BUILTIN_VAR_X, "x", cx + 454);
        Chapter3_setBuiltin(ctx, fountain, BUILTIN_VAR_Y, "y", cy);
    }

    if (Chapter3_compare(ctx, cx, SELF(lastCamerax)) != 0) {
        flowerAccumulator.cliffs = self;
        flowerAccumulator.flowerx = SELF(flowerx);
        if (Chapter3_resolveInstance(runner, RValue_makeReal(cache.maincharaDash)) == nullptr) {
            Chapter3_with(ctx, self, cache.platPlayer, addPlayerFlower);
        } else {
            Chapter3_with(ctx, self, cache.maincharaDash, addDashFlower);
        }

        GMLReal flowerDelta = SELF(flowerx) - SELF(lastFlowerx);
        RValue layers = Instance_getSelfVar(self, cache.layers);
        int32_t parallaxCount = RValue_toInt32(Instance_getSelfVar(self, cache.layercount));
        for (int32_t i = 0; i < parallaxCount; i++) {
            Instance* layer = structAt(layers, i);
            if (layer == nullptr) return false;
            setMember(layer, cache.memberXoffset, member(layer, cache.memberXoffset) +
                (flowerDelta * -(1 - member(layer, cache.memberXpara))));
        }
        for (int32_t i = 0; i < layerCount; i++) {
            Instance* layer = structAt(structBgs, i);
            if (layer == nullptr) return false;
            setMember(layer, cache.memberXoffset, member(layer, cache.memberXoffset) +
                (flowerDelta * -(1 - member(layer, cache.memberXpara))));
        }
    }

    cx = GMLReal_floor(cx);
    cy += ((835 - SELF(horizonOffsetDefault)) * ys);
    GMLReal lastCamerax = SELF(lastCamerax);
    GMLReal autoscrollSpeed = SELF(autoscrollSpeed);
    GMLReal yoff = (ys * -560) + (-235 + SELF(horizonOffsetDefault));
    GMLReal yOrigOffset = (160 + SELF(horizonOffsetPlatswap)) * ys;
    for (int32_t i = 0; i < layerCount; i++) {
        Instance* layer = structAt(structBgs, i);
        if (layer == nullptr) continue;
        GMLReal xpara = member(layer, cache.memberXpara);
        GMLReal ypara = member(layer, cache.memberYpara);
        GMLReal swidth = member(layer, cache.memberSwidth);
        GMLReal diff = ((cx - lastCamerax) * xpara) - (autoscrollSpeed * (1 - xpara));
        GMLReal layerX = member(layer, cache.memberX) + diff;
        layerX += member(layer, cache.memberXoffset);
        setMember(layer, cache.memberXoffset, 0);
        setMember(layer, cache.memberY, GMLReal_floor(cy * ypara) + member(layer, cache.memberYorig) +
            (yOrigOffset * (1 - ypara)) + member(layer, cache.memberYoffset) + yoff);
        if (Chapter3_compare(ctx, layerX, cx - swidth) < 0) layerX += swidth;
        if (Chapter3_compare(ctx, layerX, cx - swidth) < 0) layerX += swidth;
        if (Chapter3_compare(ctx, layerX, cx) > 0) layerX -= swidth;
        if (Chapter3_compare(ctx, layerX, cx) > 0) layerX -= swidth;
        setMember(layer, cache.memberX, layerX);
    }

    Instance* other = ctx->currentCallFrame->other != nullptr ? ctx->currentCallFrame->other : self;
    RValue markers = Instance_getSelfVar(self, cache.sunGlowMarkers);
    int32_t markerCount = RValue_toInt32(Instance_getSelfVar(self, cache.sunGlowMarkersArraysize));
    for (int32_t i = 0; i < markerCount; i++) {
        GMLReal timer = member(other, cache.timer);
        GMLReal siner = GMLReal_sin((timer / 32) + (R(0.7853981633974483) * i)) * R(0.05) * member(other, cache.suny);
        GMLReal siner2 = GMLReal_sin((timer / 32) + (R(1.5707963267948966) * i)) * R(0.05);
        if (markers.type != RVALUE_ARRAY) return false;
        Instance* marker = Chapter3_resolveInstance(runner, GMLArray_get(markers.array, i));
        if (marker == nullptr) continue;
        Chapter3_setBuiltin(ctx, marker, BUILTIN_VAR_IMAGE_XSCALE, "image_xscale", member(marker, cache.startXscale) + siner);
        Chapter3_setBuiltin(ctx, marker, BUILTIN_VAR_IMAGE_YSCALE, "image_yscale", member(marker, cache.startYscale) + siner);
        Chapter3_setBuiltin(ctx, marker, BUILTIN_VAR_IMAGE_ALPHA, "image_alpha", (member(marker, cache.startAlpha) + siner2) * SELF(suny));
    }

    SET_SELF(lastCamerax, cx);
    Instance_setSelfVar(self, cache.lastFlowerx, Instance_getSelfVar(self, cache.flowerx));
    return true;
}

static bool cliffsDraw(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    if (self == nullptr) return false;
    resolveMembers(ctx);
    RValue structBgs = Instance_getSelfVar(self, cache.structBgs);
    if (structBgs.type != RVALUE_ARRAY) return false;

#ifndef PLATFORM_3DS
    RValue shaderArgs[] = { RValue_makeReal(cache.paletteMapper) };
    RValue result = NativeScript_call(ctx, &cache.setHook, "gml_Script_shader_replace_simple_set_hook", shaderArgs, 1);
    RValue_free(&result);
    RValue palette = Instance_getSelfVar(self, cache.palette);
    RValue paletteArgs[] = { palette };
    RValue uniforms[][2] = {
        { Instance_getSelfVar(self, cache.iIdx), Instance_getSelfVar(self, cache.sunColour) },
        { Instance_getSelfVar(self, cache.iWidth), RValue_makeReal(Chapter3_callReal(ctx, &cache.spriteGetWidth, paletteArgs, 1)) },
        { Instance_getSelfVar(self, cache.iHeight), RValue_makeReal(Chapter3_callReal(ctx, &cache.spriteGetHeight, paletteArgs, 1)) },
        { Instance_getSelfVar(self, cache.iBlend), Instance_getSelfVar(self, cache.suny) },
    };
    for (int32_t i = 0; i < 4; i++) Chapter3_callVoid(ctx, &cache.shaderSetUniformF, uniforms[i], 2);
    RValue uvArgs[] = { palette, RValue_makeReal(0) };
    RValue uvs = Chapter3_call(ctx, &cache.spriteGetUvs, uvArgs, 2);
    RValue uvUniform[] = {
        Instance_getSelfVar(self, cache.iUvs),
        uvs.type == RVALUE_ARRAY ? GMLArray_get(uvs.array, 0) : RValue_makeUndefined(),
        uvs.type == RVALUE_ARRAY ? GMLArray_get(uvs.array, 1) : RValue_makeUndefined(),
        uvs.type == RVALUE_ARRAY ? GMLArray_get(uvs.array, 2) : RValue_makeUndefined(),
        uvs.type == RVALUE_ARRAY ? GMLArray_get(uvs.array, 3) : RValue_makeUndefined(),
    };
    Chapter3_callVoid(ctx, &cache.shaderSetUniformF, uvUniform, 5);
    RValue_free(&uvs);
    RValue samplerArgs[] = { RValue_makeReal(cache.paletteMapper), RValue_makeString("iPalette") };
    RValue sampler = Chapter3_call(ctx, &cache.shaderGetSamplerIndex, samplerArgs, 2);
    RValue textureArgs[] = { palette, RValue_makeReal(0) };
    RValue texture = Chapter3_call(ctx, &cache.spriteGetTexture, textureArgs, 2);
    RValue stageArgs[] = { sampler, texture };
    Chapter3_callVoid(ctx, &cache.textureSetStage, stageArgs, 2);
    RValue_free(&texture);
    RValue_free(&sampler);
#endif

    Renderer* renderer = ctx->runner->renderer;
    int32_t count = RValue_toInt32(Instance_getSelfVar(self, cache.structLayerCount));
    for (int32_t i = 0; renderer != nullptr && i < count; i++) {
        Instance* layer = structAt(structBgs, i);
        if (layer == nullptr) continue;
        int32_t bgid = RValue_toInt32(Instance_getSelfVar(layer, cache.memberBgid));
        GMLReal layerX = member(layer, cache.memberX);
        GMLReal swidth = member(layer, cache.memberSwidth);
        float layerY = (float)member(layer, cache.memberY);
        Renderer_drawSpriteExt(renderer, bgid, 0, (float)layerX, layerY, 2, 2, 0, 0xFFFFFF, 1);
        Renderer_drawSpriteExt(renderer, bgid, 0, (float)(layerX + swidth), layerY, 2, 2, 0, 0xFFFFFF, 1);
    }

#ifndef PLATFORM_3DS
    result = NativeScript_call(ctx, &cache.resetHook, "gml_Script_shader_replace_simple_reset_hook", nullptr, 0);
    RValue_free(&result);
#endif
    *outResult = RValue_makeUndefined();
    return true;
}

static bool cliffsEndStep(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    Runner* runner = ctx->runner;
    if (self == nullptr) return false;

    bool fullAlpha = false;
    Instance* battleback = Chapter5_withFirst(ctx, cache.battleback);
    if (battleback != nullptr) {
        fullAlpha = Chapter3_compare(ctx, Chapter3_getBuiltin(ctx, battleback, BUILTIN_VAR_IMAGE_ALPHA, "image_alpha"), 1) >= 0;
    }
    bool hidden = RValue_toBool(Instance_getSelfVar(self, cache.hiddenByBattle));
    if ((!hidden && fullAlpha) || (hidden && !fullAlpha)) return false;

    if (!self->visible) {
        *outResult = RValue_makeUndefined();
        return true;
    }

    Instance* global = ctx->globalScopeInstance;
    bool music = RValue_toBool(Instance_getSelfVar(self, cache.musicMode)) && RValue_toBool(Instance_getSelfVar(self, cache.sunVisible));
    if (music) {
        RValue songs = Instance_getSelfVar(global, cache.currentsong);
        if (songs.type != RVALUE_ARRAY) return false;
        RValue song = GMLArray_get(songs.array, 1);
        RValue cached = Instance_getSelfVar(self, cache.musicCache);
        if ((song.type != RVALUE_REAL && song.type != RVALUE_INT32) || (cached.type != RVALUE_REAL && cached.type != RVALUE_INT32)) return false;
    }
    *outResult = RValue_makeUndefined();
    if (!RValue_toBool(Instance_getSelfVar(global, cache.pausePlat))) {
        Instance_setSelfVar(self, cache.timer, Chapter3_increment(Instance_getSelfVar(self, cache.timer)));
    }

    if (music) {
        RValue songs = Instance_getSelfVar(global, cache.currentsong);
        RValue song = songs.type == RVALUE_ARRAY ? GMLArray_get(songs.array, 1) : RValue_makeUndefined();
        RValue cached = Instance_getSelfVar(self, cache.musicCache);
        if (Chapter3_compare(ctx, RValue_toReal(cached), RValue_toReal(song)) != 0) {
            RValue name = NativeScript_call(ctx, &cache.musGetName, "gml_Script_mus_get_name", nullptr, 0);
            Instance_setSelfVar(self, cache.musname, name);
            RValue_free(&name);
            songs = Instance_getSelfVar(global, cache.currentsong);
            song = songs.type == RVALUE_ARRAY ? GMLArray_get(songs.array, 1) : RValue_makeUndefined();
            Instance_setSelfVar(self, cache.musicCache, song);
        }

        RValue musname = Instance_getSelfVar(self, cache.musname);
        GMLReal suny = SELF(suny);
        GMLReal minimum = SELF(musicSunYMin);
        GMLReal speed = SELF(musicSunLerpspeed);
        if (Chapter3_isString(musname, "cliff.ogg")) {
            songs = Instance_getSelfVar(global, cache.currentsong);
            RValue trackArgs[] = { songs.type == RVALUE_ARRAY ? GMLArray_get(songs.array, 1) : RValue_makeUndefined() };
            RValue trackValue = Chapter3_call(ctx, &cache.audioTrackPosition, trackArgs, 1);
            Instance_setSelfVar(self, cache.trackpos, trackValue);
            RValue_free(&trackValue);
            GMLReal track = SELF(trackpos);
            GMLReal segment1 = SELF(trackSegment1);
            GMLReal segment2 = SELF(trackSegment2);
            GMLReal segment3 = SELF(trackSegment3);
            if (Chapter3_compare(ctx, track, 0) >= 0 && Chapter3_compare(ctx, track, segment1) < 0 && Chapter3_compare(ctx, suny, minimum) > 0) {
                SET_SELF(suny, Chapter5_lerp(suny, minimum, speed));
            } else if (Chapter3_compare(ctx, track, segment1) >= 0 && Chapter3_compare(ctx, track, segment2) < 0 && Chapter3_compare(ctx, suny, 1) < 0) {
                SET_SELF(suny, Chapter5_lerp(suny, 1, speed));
            } else if (Chapter3_compare(ctx, track, segment2) >= 0 && Chapter3_compare(ctx, track, segment3) < 0 && Chapter3_compare(ctx, suny, minimum) > 0) {
                SET_SELF(suny, Chapter5_lerp(suny, minimum, speed));
            } else if (Chapter3_compare(ctx, track, segment3) >= 0 && Chapter3_compare(ctx, suny, 1) < 0) {
                SET_SELF(suny, Chapter5_lerp(suny, 1, speed));
            }
        } else if (Chapter3_isString(musname, "rudebuster_boss.ogg") || Chapter3_isString(musname, "meeting_flower.ogg") ||
            Chapter3_isString(musname, "Flowerman_Arrangement.ogg")) {
            SET_SELF(suny, Chapter5_lerp(suny, 1, speed));
        } else {
            SET_SELF(suny, Chapter5_lerp(suny, minimum, speed));
        }
        SET_SELF(palIndex, 1 - SELF(suny));
    }

    if (!RValue_toBool(Instance_getSelfVar(self, cache.sunVisible))) {
        GMLReal suny = SELF(suny);
        if (Chapter3_compare(ctx, suny, 0) < 0) {
            suny += R(0.1);
            if (Chapter3_compare(ctx, suny, 0) > 0) suny = 0;
        } else {
            suny -= R(0.1);
            if (Chapter3_compare(ctx, suny, 0) < 0) suny = 0;
        }
        SET_SELF(suny, suny);
    }

    if (RValue_toBool(Instance_getSelfVar(self, cache.nonMusicShadeMode))) SET_SELF(palIndex, 1 - SELF(suny));

    if (RValue_toBool(Instance_getSelfVar(self, cache.hasMovingSky))) {
        Instance* sky = structVar(self, cache.sky);
        Instance* sky3 = structVar(self, cache.sky3);
        Instance* sky2 = structVar(self, cache.sky2);
        if (sky == nullptr || sky2 == nullptr || sky3 == nullptr) return false;
        setMember(sky, cache.memberXoffset, member(sky, cache.memberXoffset) - R(0.6));
        setMember(sky3, cache.memberXoffset, member(sky3, cache.memberXoffset) - R(0.6));
        setMember(sky2, cache.memberXoffset, member(sky2, cache.memberXoffset) - 1);
        RValue alphaArgs[] = { Instance_getSelfVar(sky3, cache.memberBgid), RValue_makeReal(4 * SELF(suny)) };
        Chapter3_callVoid(ctx, &cache.layerBackgroundAlpha, alphaArgs, 2);
    }
    (void)runner;
    return true;
}

void NativeChapter5ParallaxCliffs_register(VMContext* ctx) {
    if (!Chapter5_isGame(ctx)) return;
    cache.platCamera = Chapter3_findObject(ctx, "obj_plat_camera");
    cache.platswap = Chapter3_findObject(ctx, "obj_platswap");
    cache.maincharaDash = Chapter3_findObject(ctx, "obj_mainchara_dash");
    cache.platPlayer = Chapter3_findObject(ctx, "obj_plat_player");
    cache.battleback = Chapter3_findObject(ctx, "obj_battleback");
    cache.paletteMapper = -1;
    for (uint32_t i = 0; i < ctx->dataWin->shdr.count; i++) {
        const char* name = ctx->dataWin->shdr.shaders[i].name;
        if (name != nullptr && strcmp(name, "shd_palettemapper") == 0) cache.paletteMapper = (int32_t)i;
    }
    if (cache.platCamera < 0 || cache.platswap < 0 || cache.maincharaDash < 0 || cache.platPlayer < 0 ||
        cache.battleback < 0 || cache.paletteMapper < 0) return;
    if (!Chapter3_bindBuiltin(ctx, &cache.layerX, "layer_x") ||
        !Chapter3_bindBuiltin(ctx, &cache.layerY, "layer_y") ||
        !Chapter3_bindBuiltin(ctx, &cache.audioTrackPosition, "audio_sound_get_track_position") ||
        !Chapter3_bindBuiltin(ctx, &cache.layerBackgroundAlpha, "layer_background_alpha") ||
        !Chapter3_bindBuiltin(ctx, &cache.drawSpriteExt, "draw_sprite_ext") ||
        !Chapter3_bindBuiltin(ctx, &cache.shaderSetUniformF, "shader_set_uniform_f") ||
        !Chapter3_bindBuiltin(ctx, &cache.spriteGetWidth, "sprite_get_width") ||
        !Chapter3_bindBuiltin(ctx, &cache.spriteGetHeight, "sprite_get_height") ||
        !Chapter3_bindBuiltin(ctx, &cache.spriteGetUvs, "sprite_get_uvs") ||
        !Chapter3_bindBuiltin(ctx, &cache.shaderGetSamplerIndex, "shader_get_sampler_index") ||
        !Chapter3_bindBuiltin(ctx, &cache.textureSetStage, "texture_set_stage") ||
        !Chapter3_bindBuiltin(ctx, &cache.spriteGetTexture, "sprite_get_texture")) return;
    cache.musGetName = (NativeCallBinding)NATIVE_CALL_BINDING_INIT;
    cache.setHook = (NativeCallBinding)NATIVE_CALL_BINDING_INIT;
    cache.resetHook = (NativeCallBinding)NATIVE_CALL_BINDING_INIT;
    if (!NativeScript_canCall(ctx, &cache.musGetName, "gml_Script_mus_get_name") ||
        !NativeScript_canCall(ctx, &cache.setHook, "gml_Script_shader_replace_simple_set_hook") ||
        !NativeScript_canCall(ctx, &cache.resetHook, "gml_Script_shader_replace_simple_reset_hook")) return;

#define SELF_VAR(field, name) cache.field = NativeScript_getSelfVarID(ctx, name);
    SELF_VAR(structBgs, "struct_bgs") SELF_VAR(structLayerCount, "struct_layer_count")
    SELF_VAR(autoscrollAmt, "autoscroll_amt") SELF_VAR(autoscrollSpeed, "autoscroll_speed")
    SELF_VAR(cliffLayer, "cliff_layer") SELF_VAR(speedX, "speedX") SELF_VAR(speedY, "speedY")
    SELF_VAR(hasFountain, "has_fountain") SELF_VAR(fountain, "fountain") SELF_VAR(lastCamerax, "last_camerax")
    SELF_VAR(flowerx, "flowerx") SELF_VAR(lastFlowerx, "last_flowerx") SELF_VAR(flowerspeed, "flowerspeed")
    SELF_VAR(dashSpeedMultiplier, "dash_speed_multiplier") SELF_VAR(layercount, "layercount") SELF_VAR(layers, "layers")
    SELF_VAR(horizonOffsetDefault, "horizon_offset_default") SELF_VAR(horizonOffsetPlatswap, "horizon_offset_platswap")
    SELF_VAR(sunGlowMarkers, "sun_glow_markers") SELF_VAR(sunGlowMarkersArraysize, "sun_glow_markers_arraysize")
    SELF_VAR(timer, "timer") SELF_VAR(suny, "suny") SELF_VAR(transitionYscale, "__transition_yscale")
    SELF_VAR(dashing, "dashing") SELF_VAR(dashspeed, "dashspeed") SELF_VAR(runspeedMax, "runspeed_max")
    SELF_VAR(startXscale, "start_xscale") SELF_VAR(startYscale, "start_yscale") SELF_VAR(startAlpha, "start_alpha")
    SELF_VAR(hiddenByBattle, "hidden_by_battle") SELF_VAR(musicMode, "music_mode") SELF_VAR(sunVisible, "sun_visible")
    SELF_VAR(musicCache, "music_cache") SELF_VAR(musname, "musname") SELF_VAR(trackpos, "trackpos")
    SELF_VAR(trackSegment1, "track_segment_1") SELF_VAR(trackSegment2, "track_segment_2")
    SELF_VAR(trackSegment3, "track_segment_3") SELF_VAR(musicSunYMin, "music_sun_y_min")
    SELF_VAR(musicSunLerpspeed, "music_sun_lerpspeed") SELF_VAR(palIndex, "pal_index")
    SELF_VAR(nonMusicShadeMode, "non_music_shade_mode") SELF_VAR(hasMovingSky, "has_moving_sky")
    SELF_VAR(sky, "sky") SELF_VAR(sky2, "sky2") SELF_VAR(sky3, "sky3") SELF_VAR(iIdx, "i_idx")
    SELF_VAR(iWidth, "i_width") SELF_VAR(iHeight, "i_height") SELF_VAR(iBlend, "i_blend") SELF_VAR(iUvs, "i_uvs")
    SELF_VAR(sunColour, "sun_colour") SELF_VAR(palette, "palette")
#undef SELF_VAR
    cache.pausePlat = VM_getOrAllocateVarID(ctx, "pause_plat");
    cache.currentsong = VM_getOrAllocateVarID(ctx, "currentsong");
    cache.memberX = -1;
    cache.memberY = -1;
    cache.memberXoffset = VM_getOrAllocateVarID(ctx, "xoffset");
    cache.memberYoffset = VM_getOrAllocateVarID(ctx, "yoffset");
    cache.memberXpara = VM_getOrAllocateVarID(ctx, "xpara");
    cache.memberYpara = VM_getOrAllocateVarID(ctx, "ypara");
    cache.memberYorig = VM_getOrAllocateVarID(ctx, "yorig");
    cache.memberSwidth = VM_getOrAllocateVarID(ctx, "swidth");
    cache.memberBgid = VM_getOrAllocateVarID(ctx, "bgid");

    VM_registerNativeScript(ctx, "gml_Object_obj_parallax_cliffs_Draw_76", cliffsPreDraw);
    VM_registerNativeScript(ctx, "gml_Object_obj_parallax_cliffs_Draw_0", cliffsDraw);
    VM_registerNativeScript(ctx, "gml_Object_obj_parallax_cliffs_Step_2", cliffsEndStep);
}
