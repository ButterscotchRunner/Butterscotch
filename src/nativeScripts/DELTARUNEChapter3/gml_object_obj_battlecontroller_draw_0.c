#include "nativeScripts/native_runtime.h"

#include "gml_array.h"
#include "instance.h"
#include "renderer.h"
#include "runner.h"
#include "stb_ds.h"
#include "text_utils.h"
#include "utils.h"
#include "vm_builtins.h"

#include <stdio.h>
#include <string.h>

#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

enum {
    BATTLE_WHITE = 0xFFFFFF,
    BATTLE_GRAY = 0x808080,
    BATTLE_MAROON = 0x000080,
    BATTLE_LIME = 0x00FF00,
    BATTLE_YELLOW = 0x00FFFF,
    BATTLE_ORANGE = 4235519,
    BATTLE_NAME_WIDTH_OWNER = 0x28f25,
    BATTLE_ACT_OWNER = 0x28f26,
};

#define BATTLE_SELF_VARS(X) \
    X(xx) X(yy) X(tp) X(tpy) X(tpoff) X(bp) X(bpy) X(bpoff) X(intro) X(bcolor) \
    X(i) X(flash) X(fsiner) X(becomeflash) X(mercydraw) X(tireddraw) \
    X(mnamecolor1) X(mnamecolor2) X(aqcolor) X(namewidth) X(mercyamt) \
    X(thischar) X(spellcoord) X(page) X(icx) X(icy) X(pacify_glow) X(sglowi) \
    X(thiscost) X(itemcoord) \
    X(tempitemnameb) X(tempitemdescb) X(s_siner) X(actcoord) X(cant) X(chartime) \
    X(charoffset) X(xoffset) X(yoffset) X(drawsus) X(drawral) X(susblend) X(ralblend) \
    X(havechar) X(hidemercy) X(cantspare) X(namewidthb) X(hpcolorsoft) \
    X(thisenemy) X(canact) X(acttpcost) X(actsimul) X(actname) X(actdesc) X(drawnoe) X(noeblend) \
    X(gigaqueencon) X(gigaqueentimer) X(gigaqueeny) X(hidebattleui) X(disablesusieralseiattack) X(iii) X(__acti) \
    X(t_siner) X(ypostenna) X(battletimer) X(battleseconds) X(battleminutes) \
    X(spadebuttonenabled) X(rouxlserrorcon) X(rouxlstelegraphcon) X(rouxlsbuttoncount) X(rouxlsbuttoncount2) \
    X(rouxlsbuttoncount_y) X(rouxlserrortimer) X(spadesuccesscon) X(spadebuttontimer) X(rouxlsgridenabled) \
    X(buttonorder) X(rouxlsbuttondirection) X(heartbuttoncount) X(spadebuttoncount) X(rouxlsbuttontimer) \
    X(heartbuttontimer) X(spadetelegraphcon) X(norouxlsbutton) X(spadesuccesstimer) X(spadefail) \
    X(rouxlsbuttonendcon) X(buttonspeed) X(dogcon) X(spadebuttondirection) X(heartsuccesscon) \
    X(caster) X(heartsuccesstimer) X(heartbuttondirection) X(tripticket) X(triptickettimer) X(tripticketcon) \
    X(disablesbattleui) X(end_cutscene_version) X(threepartmode) X(minigameinsanityintro) X(enabled) \
    X(con) X(screenshot) X(introcon) X(myscore) X(myself) X(ha) X(dmgwr) X(target) X(damage) \
    X(delay) X(type) X(specialmessage) X(tu) X(settinga)

#define BATTLE_GLOBAL_VARS(X) \
    X(lang) X(bmenuno) X(myfight) X(bmenucoord) X(charturn) X(monsterinstance) \
    X(monster) X(monsterstatus) X(mercymod) X(mercymax) X(monstername) \
    X(monstercomment) X(monsterhp) X(monstermaxhp) X(encounterno) \
    X(tension) X(spellcost) X(spell) X(spellnameb) X(spelldescb) X(maxtension) \
    X(item) X(actactor) X(hp) X(actcost) X(tensionselect) \
    X(charinstance) X(charname) X(maxhp) X(chapter) X(flag) \
    X(battlespellspecial) X(battlespellcost) X(battlespell) X(battlespellname) X(battlespelldesc) \
    X(canactsus) X(canactral) X(canactnoe) \
    X(actcostsus) X(actcostral) X(actcostnoe) \
    X(actsimulsus) X(actsimulral) X(actsimulnoe) \
    X(actnamesus) X(actnameral) X(actnamenoe) \
    X(actdescsus) X(actdescral) X(actdescnoe) X(monsterx) X(monstery) X(debug) \
    X(chararmor1) X(chararmor2) X(monstertype) X(fighting) X(interact) X(entrance) X(facing)

#define CH3_OBJECTS(X) \
    X(cursor, "obj_shadowman_sharpshoot_cursor") X(knight, "obj_knight_enemy") \
    X(actorTenna, "obj_actor_tenna") X(lightemup, "obj_lightemup_controller") X(zoom, "obj_tenna_zoom") \
    X(susiezilla, "obj_susiezilla_gamecontroller") X(chefs, "obj_chefs_game") X(rhythm, "obj_rhythmgame") \
    X(minigameUi, "obj_tenna_minigame_ui") X(shootout, "obj_shootout_controller") X(tenna, "obj_tenna_enemy") \
    X(conversation, "obj_tennabattleconvo_controller") X(elnina, "obj_elnina_lanino_controller") \
    X(rouxls, "obj_rouxls_ch3_enemy") X(pippins, "obj_pippins_enemy") X(tennaBg, "obj_tenna_enemy_bg") \
    X(healanim, "obj_healanim") X(border, "obj_border_controller") X(persistentFade, "obj_persistentfadein")

#define CH3_CALLS(X) \
    X(sound, "gml_Script_snd_play") X(soundX, "gml_Script_snd_play_x") X(nextHero, "gml_Script_scr_nexthero") \
    X(damageWriter, "gml_Script_scr_dmgwriter_selfchar") X(heal, "gml_Script_scr_heal") \
    X(soundFree, "gml_Script_snd_free_all") X(message, "gml_Script_msgsetloc") \
    X(battleText, "gml_Script_scr_battletext_default") X(fadeout, "gml_Script_scr_fadeout") \
    X(hideBorder, "gml_Script_hide_border") X(loseChar, "gml_Script_scr_losechar") \
    X(removeKey, "gml_Script_scr_keyitemremove") X(leftHeld, "gml_Script_left_h") \
    X(debugCheck, "gml_Script_scr_debug") X(keyCheck, "gml_Script_sunkus_kb_check") X(haveChar, "gml_Script_scr_havechar")

static struct {
#define DECLARE_ID(name) int32_t name;
    BATTLE_SELF_VARS(DECLARE_ID)
    BATTLE_GLOBAL_VARS(DECLARE_ID)
#undef DECLARE_ID
    int32_t g_canact, g_actsimul, g_actname, g_actdesc;
    int32_t partyChar, heart, tiredMark, spareStar, moreArrow, headSusie, headRalsei, headNoelle;
    int32_t gigaQueenObject, queenObject, berdlyObject, spamtonObject;
    int32_t savemeactcon, shieldhp, shieldacthp, shieldactmaxhp, bardlymercy;
    int32_t sactionboxx, sactionboxy;
    uint32_t tiredColor;
    BuiltinFunc stringWidth;
    NativeCallBinding charbox, drawFont, localization;
    BuiltinFunc keyboardCheck;
    bool chapter5;
    int32_t floweryObject, floradinnObject, netskieObject, writerObject, pinkObject, blueObject, yellowObject;
    int32_t flowerclimbRoom, kitsuneTail;
    int32_t phase, flowerArena, drawKitsuneTail, drawKitsuneIndex, reachedend;
    int32_t mercyIds[6];
    BuiltinFunc healthbar, textExtTransformed, textTransformed, toString;
    BuiltinFunc choose, spriteExists;
#define DECLARE_OBJECT(name, text) int32_t name##Object;
    CH3_OBJECTS(DECLARE_OBJECT)
#undef DECLARE_OBJECT
#define DECLARE_CALL(name, text) NativeCallBinding name;
    CH3_CALLS(DECLARE_CALL)
#undef DECLARE_CALL
    int32_t boardRooms[3], escapeRoom, heartEscape, errorSound, moveSound, escapedSound;
} cache;

typedef struct {
    VMContext* ctx;
    Instance* self;
    Instance* globals;
    Renderer* renderer;
    GMLReal x, y, epsilon;
    int32_t turn, spellOffset;
    bool japanese;
    Instance* spamton;
} BattleDraw;

#define GET_SELF(draw, name) Instance_getSelfVar((draw)->self, cache.name)
#define GET_GLOBAL(draw, name) Instance_getSelfVar((draw)->globals, cache.name)
#define SET_REAL(draw, name, value) Instance_setSelfVar((draw)->self, cache.name, RValue_makeReal((GMLReal)(value)))

static GMLArray* battleArray(RValue value) {
    return value.type == RVALUE_ARRAY ? value.array : nullptr;
}

static GMLArray* battleRow(RValue value, int32_t row) {
    return battleArray(GMLArray_get(battleArray(value), row));
}

static bool battleEqual(const BattleDraw* draw, RValue value, GMLReal number) {
    return value.type != RVALUE_UNDEFINED &&
        NativeScript_compareReals(RValue_toReal(value), number, draw->epsilon) == 0;
}

static bool battleLess(const BattleDraw* draw, RValue a, RValue b) {
    return a.type != RVALUE_UNDEFINED && b.type != RVALUE_UNDEFINED &&
        NativeScript_compareReals(RValue_toReal(a), RValue_toReal(b), draw->epsilon) < 0;
}

static RValue battleChoice(const BattleDraw* draw, int32_t menu) {
    return GMLArray_get(battleRow(GET_GLOBAL(draw, bmenucoord), menu), draw->turn);
}

static void battleRectangle(const BattleDraw* draw, GMLReal x1, GMLReal y1, GMLReal x2, GMLReal y2) {
    Renderer* renderer = draw->renderer;
    renderer->vtable->drawRectangle(renderer, (float)x1, (float)y1, (float)x2, (float)y2,
        renderer->drawColor, renderer->drawAlpha, false);
}

static PreprocessedText battleText(const BattleDraw* draw, RValue value) {
    if (value.type == RVALUE_STRING) {
        return TextUtils_preprocessGmlText(value.string != nullptr ? value.string : "");
    }
    return (PreprocessedText){ .text = RValue_toString(value, draw->ctx->dataWin), .owning = true };
}

static void battleDrawText(const BattleDraw* draw, const char* text, GMLReal x, GMLReal y, GMLReal scale) {
    Renderer* renderer = draw->renderer;
    renderer->vtable->drawText(renderer, text, (float)x, (float)y, (float)scale, 1.0f, 0.0f, -1.0f);
}

static void battleDrawLabel(const BattleDraw* draw, RValue value, GMLReal x, GMLReal y) {
    PreprocessedText label = battleText(draw, value);
    battleDrawText(draw, label.text, x, y, 1.0);
    PreprocessedText_free(label);
}

static GMLReal battleTextWidth(const BattleDraw* draw, const char* text) {
    RValue arg = RValue_makeString(text);
    return RValue_toReal(cache.stringWidth(draw->ctx, &arg, 1));
}

static void battleMenuFont(const BattleDraw* draw) {
    RValue arg = RValue_makeString("mainbig");
    RValue result = NativeScript_call(draw->ctx, &cache.drawFont, "gml_Script_scr_84_set_draw_font", &arg, 1);
    RValue_free(&result);
}

static void battleDrawCost(const BattleDraw* draw, RValue cost, GMLReal x, bool showZero, bool floorCost, bool hidden) {
    GMLReal max = RValue_toReal(GET_GLOBAL(draw, maxtension));
    GMLReal amount = (RValue_toReal(cost) / max) * (GMLReal)100;
    GMLReal percent = floorCost ? GMLReal_floor(amount) : GMLReal_bankersRound(amount);
    SET_REAL(draw, thiscost, percent);
    if (hidden || (!showZero && percent <= 0)) return;

    char label[40];
    snprintf(label, sizeof(label), "%g%% TP", (double)percent);
    draw->renderer->drawColor = BATTLE_ORANGE;
    battleDrawText(draw, label, x, draw->y + 440, 1.0);
}

static void battleDrawPercent(const BattleDraw* draw, GMLReal value, GMLReal x, GMLReal y) {
    char label[40];
    snprintf(label, sizeof(label), "%g%%", (double)GMLReal_ceil(value));
    draw->renderer->vtable->drawText(draw->renderer, label, (float)x, (float)y, 1.0f, 0.5f, 0.0f, -1.0f);
}

static RValue battleLocalize(const BattleDraw* draw, const char* fallback, const char* key) {
    RValue args[] = {RValue_makeString(fallback), RValue_makeString(key)};
    return NativeScript_call(draw->ctx, &cache.localization, "gml_Script_stringsetloc", args, 2);
}

static void battleDrawLocalized(const BattleDraw* draw, const char* fallback, const char* key,
    GMLReal x, GMLReal y, GMLReal scaleX, GMLReal scaleY) {
    RValue value = battleLocalize(draw, fallback, key);
    PreprocessedText label = battleText(draw, value);
    draw->renderer->vtable->drawText(draw->renderer, label.text, (float)x, (float)y,
        (float)scaleX, (float)scaleY, 0.0f, -1.0f);
    PreprocessedText_free(label);
    RValue_free(&value);
}

static void battleDrawWrapped(const BattleDraw* draw, RValue value, GMLReal x, GMLReal y, GMLReal maxWidth) {
    PreprocessedText label = battleText(draw, value);
    GMLReal width = battleTextWidth(draw, label.text);
    GMLReal scale = width >= maxWidth ? maxWidth / width : 1.0;
    battleDrawText(draw, label.text, x, y, scale);
    PreprocessedText_free(label);
}

static Instance* battleObject(const BattleDraw* draw, int32_t id) {
    if (id < 0) return nullptr;
    Instance** instances = draw->ctx->runner->instancesByObject[id];
    for (size_t i = 0; i < arrlenu(instances); ++i) {
        if (instances[i]->active && !instances[i]->destroyed) return instances[i];
    }
    return nullptr;
}

#define SELF_REAL(draw, name) RValue_toReal(GET_SELF(draw, name))
#define GLOBAL_REAL(draw, name) RValue_toReal(GET_GLOBAL(draw, name))
#define OBJECT_REAL(instance, name) RValue_toReal(Instance_getSelfVar((instance), cache.name))

static RValue battleCall(const BattleDraw* draw, NativeCallBinding* binding, const char* name,
    RValue* args, int32_t count) {
    return NativeScript_call(draw->ctx, binding, name, args, count);
}

static void battleSound(const BattleDraw* draw, int32_t sound, bool pitched) {
    RValue args[] = {RValue_makeReal(sound), RValue_makeReal(0.6), RValue_makeReal(1.4)};
    RValue result = pitched ? battleCall(draw, &cache.soundX, "gml_Script_snd_play_x", args, 3)
        : battleCall(draw, &cache.sound, "gml_Script_snd_play", args, 1);
    RValue_free(&result);
}

static GMLReal battleChoose(const BattleDraw* draw, bool negative) {
    RValue args[5];
    static const int32_t negativeChoices[] = {0, -1, -3, -4};
    int32_t count = negative ? 4 : 5;
    for (int32_t i = 0; i < count; ++i)
        args[i] = RValue_makeReal(negative ? negativeChoices[i] : i + 1);
    RValue result = cache.choose(draw->ctx, args, count);
    GMLReal value = RValue_toReal(result);
    RValue_free(&result);
    return value;
}

static void battleResetMenu(const BattleDraw* draw) {
    RValue* slot = IntRValueHashMap_getOrInsertUndefined(&draw->globals->selfVars, cache.bmenucoord);
    RValue row = GMLArray_get(battleArray(*slot), 0);
    row = RValue_makeIndependent(row);
    for (int32_t i = 0; i < 3; ++i) VM_setArrayElement(draw->ctx, &row, i, RValue_makeReal(2));
    VM_setArrayElement(draw->ctx, slot, 0, row);
    RValue_free(&row);
}

static void battleNextHero(const BattleDraw* draw) {
    RValue result = battleCall(draw, &cache.nextHero, "gml_Script_scr_nexthero", nullptr, 0);
    RValue_free(&result);
}


static GMLReal battleAvoidColumns(GMLReal button, GMLReal other) {
    for (int32_t column = 1; column <= 5; ++column) {
        bool collision = false;
        for (int32_t row = 0; row < 6; ++row)
            if (other == column + row * 5) collision = true;
        if (button == column && collision) button = column == 5 ? 1 : button + 1;
    }
    return button;
}

static bool battleButtonOutside(GMLReal button, GMLReal direction) {
    if (direction == 0) {
        for (int32_t i = 6; i <= 26; i += 5) if (button == i) return true;
    } else if (direction == 90) {
        return button >= -4 && button <= 0 && GMLReal_floor(button) == button;
    } else if (direction == 180) {
        for (int32_t i = 0; i <= 20; i += 5) if (button == i) return true;
    } else if (direction == 270) {
        return button >= 26 && button <= 30 && GMLReal_floor(button) == button;
    }
    return false;
}

static GMLReal battleMoveButton(GMLReal button, GMLReal direction, bool keepHidden) {
    if (direction == 0) button++;
    if (direction == 90) button -= 5;
    if (direction == 180) button--;
    if (direction == 270 && (!keepHidden || button != -6)) button += 5;
    return button;
}

static void battleAvoidRouxls(const BattleDraw* draw) {
    GMLReal button = battleAvoidColumns(SELF_REAL(draw, rouxlsbuttoncount), SELF_REAL(draw, heartbuttoncount));
    button = battleAvoidColumns(button, SELF_REAL(draw, spadebuttoncount));
    SET_REAL(draw, rouxlsbuttoncount, button);
}

static void battleHealParty(const BattleDraw* draw) {
    Runner* runner = draw->ctx->runner;
    SET_REAL(draw, caster, 1);
    for (int32_t i = 0; i < 3; ++i) {
        SET_REAL(draw, i, i);
        RValue target = GMLArray_get(battleArray(GET_GLOBAL(draw, charinstance)), i);
        int32_t base = Runner_pushInstancesForTarget(runner, RValue_toInt32(target));
        int32_t end = (int32_t)arrlen(runner->instanceSnapshots);
        for (int32_t j = base; j < end; ++j) {
            Instance* actor = runner->instanceSnapshots[j];
            if (!actor->active) continue;
            int32_t who = RValue_toInt32(GMLArray_get(battleArray(GET_GLOBAL(draw, partyChar)),
                RValue_toInt32(Instance_getSelfVar(actor, cache.myself))));
            GMLReal amount = GMLReal_bankersRound(RValue_toReal(GMLArray_get(
                battleArray(GET_GLOBAL(draw, maxhp)), who)) / 2);
            Instance* animation = Runner_createInstance(runner, actor->x, actor->y, cache.healanimObject);
            if (animation != nullptr) {
                Instance_setSelfVar(actor, cache.ha, RValue_makeReal(animation->instanceId));
                Instance_setSelfVar(animation, cache.target, RValue_makeReal(actor->instanceId));
            }
            CallFrame* caller = draw->ctx->currentCallFrame;
            Instance* oldSelf = caller->self;
            Instance* oldOther = caller->other;
            caller->self = actor;
            caller->other = draw->self;
            RValue damage = battleCall(draw, &cache.damageWriter, "gml_Script_scr_dmgwriter_selfchar", nullptr, 0);
            Instance_setSelfVar(actor, cache.dmgwr, damage);
            Instance* writer = VM_findInstanceByTarget(draw->ctx, RValue_toInt32(damage));
            if (writer != nullptr) Instance_setSelfVar(writer, cache.damage, RValue_makeReal(amount));
            RValue args[] = {RValue_makeReal(i), RValue_makeReal(amount)};
            RValue result = battleCall(draw, &cache.heal, "gml_Script_scr_heal", args, 2);
            RValue_free(&result);
            if (writer != nullptr) {
                Instance_setSelfVar(writer, cache.delay, RValue_makeReal(8));
                Instance_setSelfVar(writer, cache.type, RValue_makeReal(3));
                if (RValue_toReal(GMLArray_get(battleArray(GET_GLOBAL(draw, hp)), who)) >=
                    RValue_toReal(GMLArray_get(battleArray(GET_GLOBAL(draw, maxhp)), who)))
                    Instance_setSelfVar(writer, cache.specialmessage, RValue_makeReal(3));
            }
            RValue_free(&damage);
            caller->self = oldSelf;
            caller->other = oldOther;
            Instance_setSelfVar(actor, cache.tu, RValue_makeReal(OBJECT_REAL(actor, tu) + 1));
        }
        Runner_popInstanceSnapshot(runner, base);
    }
    SET_REAL(draw, i, 3);
}

static void battleRouxlsButtons(const BattleDraw* draw) {
    Instance* rouxls = battleObject(draw, cache.rouxlsObject);
    bool enabled = battleEqual(draw, GET_GLOBAL(draw, chapter), 3) && rouxls != nullptr &&
        OBJECT_REAL(rouxls, intro) >= 2 && RValue_toBool(GET_SELF(draw, spadebuttonenabled)) &&
        battleEqual(draw, GET_GLOBAL(draw, bmenuno), 0) && battleEqual(draw, GET_GLOBAL(draw, myfight), 0);
    if (!enabled) {
        SET_REAL(draw, rouxlserrortimer, 0);
        SET_REAL(draw, rouxlstelegraphcon, 0);
        return;
    }
    GMLReal hpTotal = 0, maxTotal = 0;
    bool lowHealth = false;
    for (int32_t i = 1; i <= 3; ++i) {
        GMLReal hp = RValue_toReal(GMLArray_get(battleArray(GET_GLOBAL(draw, hp)), i));
        GMLReal max = RValue_toReal(GMLArray_get(battleArray(GET_GLOBAL(draw, maxhp)), i));
        if (hp < max / 3) lowHealth = true;
        hpTotal += hp;
        maxTotal += max;
    }
    if (hpTotal < maxTotal / 2) lowHealth = true;
    for (int32_t i = 0; i < 2; ++i) {
        GMLReal button = i == 0 ? SELF_REAL(draw, rouxlsbuttoncount) : SELF_REAL(draw, rouxlsbuttoncount2);
        GMLReal selection = RValue_toReal(GMLArray_get(battleRow(GET_GLOBAL(draw, bmenucoord), 0),
            RValue_toInt32(GET_GLOBAL(draw, charturn)))) + SELF_REAL(draw, rouxlsbuttoncount_y) * 5;
        if (SELF_REAL(draw, rouxlserrorcon) == 0 && SELF_REAL(draw, rouxlstelegraphcon) == 0 &&
            button > 0 && button - 1 == selection) {
            SET_REAL(draw, rouxlserrorcon, 1);
            battleSound(draw, cache.errorSound, false);
        }
    }
    if (SELF_REAL(draw, rouxlserrorcon) == 1) {
        SET_REAL(draw, rouxlserrortimer, SELF_REAL(draw, rouxlserrortimer) + 1);
        if (SELF_REAL(draw, rouxlserrortimer) >= 10) {
            SET_REAL(draw, spadesuccesscon, 0);
            SET_REAL(draw, spadebuttontimer, 0);
            SET_REAL(draw, rouxlserrortimer, 0);
            SET_REAL(draw, rouxlserrorcon, 0);
            Instance_setSelfVar(draw->globals, cache.bmenuno, RValue_makeReal(0));
            battleNextHero(draw);
            battleResetMenu(draw);
            if (RValue_toBool(GET_SELF(draw, rouxlsgridenabled))) {
                SET_REAL(draw, rouxlsbuttoncount_y, 4);
                SET_REAL(draw, buttonorder, 0);
                SET_REAL(draw, rouxlsbuttoncount, battleChoose(draw, true));
            }
            if (OBJECT_REAL(rouxls, phase) > 1) {
                RValue directions[] = {RValue_makeReal(0), RValue_makeReal(90), RValue_makeReal(180), RValue_makeReal(270)};
                RValue choice = cache.choose(draw->ctx, directions, 4);
                SET_REAL(draw, rouxlsbuttondirection, RValue_toReal(choice));
                RValue_free(&choice);
                SET_REAL(draw, rouxlsbuttondirection, 270);
                GMLReal previous = SELF_REAL(draw, rouxlsbuttoncount);
                SET_REAL(draw, rouxlsbuttoncount, previous == battleChoose(draw, true));
            }
        }
        battleAvoidRouxls(draw);
    }
    if (SELF_REAL(draw, rouxlserrorcon) == 0) {
        SET_REAL(draw, spadebuttontimer, SELF_REAL(draw, spadebuttontimer) + 1);
        if (OBJECT_REAL(rouxls, phase) > 1)
            SET_REAL(draw, rouxlsbuttontimer, SELF_REAL(draw, rouxlsbuttontimer) + 1);
    }
    if (!lowHealth) SET_REAL(draw, heartbuttoncount, -6);
    else if (OBJECT_REAL(rouxls, phase) > 1)
        SET_REAL(draw, heartbuttontimer, SELF_REAL(draw, heartbuttontimer) + 1);

    GMLReal speed = SELF_REAL(draw, buttonspeed);
    GMLReal interval = speed == 0 ? 7 : speed == 1 ? 5 : speed == 2 ? 3 : -1;
    if (SELF_REAL(draw, spadebuttontimer) >= 10 && SELF_REAL(draw, spadetelegraphcon) == 1) {
        SET_REAL(draw, spadetelegraphcon, 0);
        SET_REAL(draw, spadebuttontimer, 0);
    } else if (SELF_REAL(draw, spadebuttontimer) >= 10 && SELF_REAL(draw, spadesuccesscon) == 1) {
        Instance_setSelfVar(draw->self, cache.norouxlsbutton, RValue_makeBool(false));
        SET_REAL(draw, rouxlserrortimer, 0);
        SET_REAL(draw, rouxlserrorcon, 0);
        SET_REAL(draw, spadesuccesscon, 0);
        SET_REAL(draw, spadesuccesstimer, 0);
        battleResetMenu(draw);
        if (RValue_toBool(GET_SELF(draw, rouxlsgridenabled))) {
            SET_REAL(draw, rouxlsbuttoncount_y, 4);
            SET_REAL(draw, buttonorder, 0);
            SET_REAL(draw, rouxlsbuttoncount, battleChoose(draw, true));
            SET_REAL(draw, spadebuttoncount, -6);
        }
        Instance_setSelfVar(draw->self, cache.spadefail, RValue_makeBool(false));
        if (SELF_REAL(draw, rouxlsbuttonendcon) == 0) battleNextHero(draw);
        else {
            Instance_setSelfVar(draw->globals, cache.charturn, RValue_makeReal(0));
            Instance_setSelfVar(draw->globals, cache.bmenuno, RValue_makeReal(0));
        }
    } else if (interval >= 0 && SELF_REAL(draw, spadebuttontimer) >= interval &&
        SELF_REAL(draw, spadetelegraphcon) == 0 && SELF_REAL(draw, spadesuccesscon) == 0) {
        SET_REAL(draw, spadebuttontimer, 0);
        if (SELF_REAL(draw, dogcon) != 2 && SELF_REAL(draw, spadebuttoncount) != -6)
            battleSound(draw, cache.moveSound, true);
        GMLReal direction = SELF_REAL(draw, spadebuttondirection);
        GMLReal button = battleMoveButton(SELF_REAL(draw, spadebuttoncount), direction, true);
        SET_REAL(draw, spadebuttoncount, button);
        if (!RValue_toBool(GET_SELF(draw, rouxlsgridenabled)) && button > 5) {
            SET_REAL(draw, spadebuttoncount, 1);
        } else if (battleButtonOutside(button, direction)) {
            SET_REAL(draw, buttonorder, 0);
            SET_REAL(draw, spadebuttoncount, -6);
            SET_REAL(draw, rouxlsbuttondirection, 270);
            SET_REAL(draw, rouxlsbuttoncount, battleChoose(draw, false));
            SET_REAL(draw, rouxlsbuttontimer, 0);
        }
        battleAvoidRouxls(draw);
    }
    if (SELF_REAL(draw, heartbuttontimer) >= 10 && SELF_REAL(draw, heartsuccesscon) == 1) {
        battleHealParty(draw);
        SET_REAL(draw, heartsuccesscon, 0);
        SET_REAL(draw, buttonorder, 0);
        SET_REAL(draw, spadebuttoncount, -6);
        SET_REAL(draw, rouxlsbuttondirection, 270);
        SET_REAL(draw, rouxlsbuttoncount, battleChoose(draw, false));
        battleAvoidRouxls(draw);
        SET_REAL(draw, heartsuccesscon, 0);
        SET_REAL(draw, heartsuccesstimer, 0);
        battleResetMenu(draw);
        if (RValue_toBool(GET_SELF(draw, rouxlsgridenabled))) {
            SET_REAL(draw, rouxlsbuttoncount_y, 4);
            SET_REAL(draw, buttonorder, 0);
            SET_REAL(draw, rouxlsbuttoncount, battleChoose(draw, true));
            SET_REAL(draw, spadebuttoncount, -6);
        }
    } else if (SELF_REAL(draw, heartbuttontimer) >= 7 && SELF_REAL(draw, spadetelegraphcon) == 0 &&
        SELF_REAL(draw, spadesuccesscon) == 0) {
        SET_REAL(draw, heartbuttontimer, 0);
        if (SELF_REAL(draw, dogcon) != 2 && SELF_REAL(draw, heartbuttoncount) != -6)
            battleSound(draw, cache.moveSound, true);
        GMLReal direction = SELF_REAL(draw, heartbuttondirection);
        GMLReal button = battleMoveButton(SELF_REAL(draw, heartbuttoncount), direction, false);
        SET_REAL(draw, heartbuttoncount, button);
        if (!RValue_toBool(GET_SELF(draw, rouxlsgridenabled)) && button > 5) {
            button = 1;
        } else if (battleButtonOutside(button, direction)) {
            SET_REAL(draw, heartbuttoncount, -6);
            SET_REAL(draw, heartbuttondirection, 270);
            button = battleChoose(draw, false);
        }
        button = battleAvoidColumns(button, SELF_REAL(draw, rouxlsbuttoncount));
        button = battleAvoidColumns(button, SELF_REAL(draw, spadebuttoncount));
        if (button == SELF_REAL(draw, rouxlsbuttoncount) || button == SELF_REAL(draw, spadebuttoncount)) button++;
        if (button > 30) button = 26;
        SET_REAL(draw, heartbuttoncount, button);
    }
    if (SELF_REAL(draw, rouxlsbuttontimer) >= 20 && SELF_REAL(draw, rouxlstelegraphcon) == 1) {
        SET_REAL(draw, rouxlstelegraphcon, 0);
        SET_REAL(draw, rouxlsbuttontimer, 0);
    } else if (interval >= 0 && SELF_REAL(draw, rouxlsbuttontimer) >= interval &&
        SELF_REAL(draw, rouxlstelegraphcon) == 0 && SELF_REAL(draw, spadesuccesscon) == 0) {
        SET_REAL(draw, rouxlsbuttontimer, 0);
        if (SELF_REAL(draw, rouxlsbuttoncount) != -6) battleSound(draw, cache.moveSound, true);
        GMLReal direction = SELF_REAL(draw, rouxlsbuttondirection);
        GMLReal button = battleMoveButton(SELF_REAL(draw, rouxlsbuttoncount), direction, true);
        SET_REAL(draw, rouxlsbuttoncount, button);
        if (direction == 270 && battleButtonOutside(button, direction)) {
            GMLReal order = SELF_REAL(draw, buttonorder) + 1;
            SET_REAL(draw, buttonorder, order);
            if ((order < 2 && OBJECT_REAL(rouxls, phase) == 2) ||
                (order < 4 && OBJECT_REAL(rouxls, phase) == 3)) {
                SET_REAL(draw, rouxlsbuttondirection, 270);
                SET_REAL(draw, rouxlsbuttoncount, battleChoose(draw, false));
            } else {
                SET_REAL(draw, rouxlsbuttoncount, -6);
                SET_REAL(draw, spadebuttontimer, 0);
                SET_REAL(draw, spadebuttondirection, 270);
                SET_REAL(draw, spadebuttoncount, battleChoose(draw, false));
            }
        }
        battleAvoidRouxls(draw);
        button = battleAvoidColumns(SELF_REAL(draw, spadebuttoncount), SELF_REAL(draw, heartbuttoncount));
        SET_REAL(draw, spadebuttoncount, battleAvoidColumns(button, SELF_REAL(draw, rouxlsbuttoncount)));
    }
}

static void battleFlashTarget(const BattleDraw* draw, RValue target) {
    if (target.type == RVALUE_UNDEFINED) return;
    int32_t id = RValue_toInt32(target);
    if (id < INSTANCE_ID_BASE) return;
    Instance* instance = hmget(draw->ctx->runner->instancesById, id);
    if (instance == nullptr || !instance->active) return;

    if (battleEqual(draw, Instance_getSelfVar(instance, cache.flash), 0)) {
        Instance_setSelfVar(instance, cache.fsiner, RValue_makeReal(0.0));
    }
    Instance_setSelfVar(instance, cache.flash, RValue_makeReal(1.0));
    Instance_setSelfVar(instance, cache.becomeflash, RValue_makeReal(1.0));
}

static bool battleHasJeviltail(const BattleDraw* draw) {
    GMLArray* first = battleArray(GET_GLOBAL(draw, chararmor1));
    GMLArray* second = battleArray(GET_GLOBAL(draw, chararmor2));
    for (int32_t i = 1; i <= 3; ++i) {
        if (battleEqual(draw, GMLArray_get(first, i), 7) ||
            battleEqual(draw, GMLArray_get(second, i), 7)) return true;
    }
    return false;
}

static uint32_t battlePacifyColor(const BattleDraw* draw) {
    return (uint32_t)Color_lerp(cache.tiredColor, BATTLE_WHITE,
        (float)(0.5 + GMLReal_sin(SELF_REAL(draw, t_siner) / 4) * 0.5));
}

static bool battleSpellLocked(const BattleDraw* draw, RValue name) {
    Instance* enemies[] = {battleObject(draw, cache.pippinsObject), battleObject(draw, cache.tennaObject)};
    Instance* background = battleObject(draw, cache.tennaBgObject);
    for (int32_t i = 0; i < 2; ++i) {
        if (enemies[i] == nullptr) continue;
        RValue action = GMLArray_get(battleRow(GET_GLOBAL(draw, actnamesus),
            RValue_toInt32(Instance_getSelfVar(enemies[i], cache.myself))), 1);
        bool same = name.type == RVALUE_STRING && action.type == RVALUE_STRING &&
            strcmp(name.string, action.string) == 0;
        if (!same) continue;
        if (i == 0 && RValue_toReal(GMLArray_get(battleArray(GET_GLOBAL(draw, flag)), 1044)) < 150) return true;
        if (i == 1 && background != nullptr &&
            OBJECT_REAL(background, myscore) < (battleHasJeviltail(draw) ? 30 : 20)) return true;
    }
    return false;
}

static void battleGridCursor(const BattleDraw* draw, int32_t choice, int32_t rightX) {
    int32_t x = choice == 1 || choice == 3 || choice == 5 ? rightX : 10;
    int32_t y = choice > 3 ? 445 : choice > 1 ? 415 : 385;
    SET_REAL(draw, icx, x);
    SET_REAL(draw, icy, y);
    Renderer_drawSprite(draw->renderer, cache.heart, 0, (float)(draw->x + x), (float)(draw->y + y));
    battleMenuFont(draw);
}

static void battleTargetCursor(const BattleDraw* draw, RValue choice) {
    Renderer_drawSprite(draw->renderer, cache.heart, 0,
        (float)(draw->x + 55), (float)((draw->y + 385) + RValue_toReal(choice) * (GMLReal)30));
    battleMenuFont(draw);
}

static void battleDrawEnemies(const BattleDraw* draw, int32_t menu) {
    RValue choice = battleChoice(draw, menu);
    battleTargetCursor(draw, choice);

    Renderer* renderer = draw->renderer;
    GMLArray* monsters = battleArray(GET_GLOBAL(draw, monster));
    GMLArray* status = battleArray(GET_GLOBAL(draw, monsterstatus));
    GMLArray* mercy = battleArray(GET_GLOBAL(draw, mercymod));
    GMLArray* maxMercy = battleArray(GET_GLOBAL(draw, mercymax));
    GMLArray* names = battleArray(GET_GLOBAL(draw, monstername));
    GMLArray* descriptions = battleArray(GET_GLOBAL(draw, monstercomment));
    GMLArray* hp = battleArray(GET_GLOBAL(draw, monsterhp));
    GMLArray* maxHp = battleArray(GET_GLOBAL(draw, monstermaxhp));
    GMLArray* targets = battleArray(GET_GLOBAL(draw, monsterinstance));
    GMLArray* cannotSpare = battleArray(GET_SELF(draw, cantspare));
    bool hideMercy = battleEqual(draw, GET_SELF(draw, hidemercy), 1);
    RValue target = GMLArray_get(targets, RValue_toInt32(choice));
    bool allowTiredColor = !battleEqual(draw, GET_GLOBAL(draw, encounterno), 31);
    GMLReal nameMax = 0;
    GMLReal nameWidths[3];

    RValue* widths = IntRValueHashMap_getOrInsertUndefined(&draw->self->selfVars, cache.namewidthb);
    draw->ctx->currentArrayOwner = (void*)(intptr_t)BATTLE_NAME_WIDTH_OWNER;
    for (int32_t i = 0; i < 3; ++i) {
        PreprocessedText label = battleText(draw, GMLArray_get(names, i));
        GMLReal width = battleTextWidth(draw, label.text);
        VM_setArrayElement(draw->ctx, widths, i, RValue_makeReal(width));
        nameWidths[i] = width;
        if (width > nameMax) nameMax = width;
        PreprocessedText_free(label);
    }

    for (int32_t i = 0; i < 3; ++i) {
        SET_REAL(draw, i, i);
        battleFlashTarget(draw, target);
        if (!battleEqual(draw, GMLArray_get(monsters, i), 1)) continue;

        renderer->drawColor = BATTLE_WHITE;
        bool tired = battleEqual(draw, GMLArray_get(status, i), 1);
        RValue amount = GMLArray_get(mercy, i);
        RValue max = GMLArray_get(maxMercy, i);
        bool spare = !battleLess(draw, amount, max);
        SET_REAL(draw, mercydraw, spare);
        SET_REAL(draw, tireddraw, tired);
        uint32_t tiredColor = draw->turn == 2 ? battlePacifyColor(draw) : cache.tiredColor;
        SET_REAL(draw, aqcolor, tiredColor);

        PreprocessedText name = battleText(draw, GMLArray_get(names, i));
        GMLReal width = nameWidths[i];
        SET_REAL(draw, namewidth, width);
        GMLReal nameX = draw->x + 80;
        GMLReal textY = (draw->y + 375) + i * 30;
        GMLReal barY = (draw->y + 380) + i * 30;
        GMLReal iconY = (draw->y + 385) + i * 30;
        uint32_t color1 = BATTLE_WHITE, color2 = BATTLE_WHITE;
        if (tired) {
            if (allowTiredColor) {
                renderer->drawColor = tiredColor;
                color1 = color2 = tiredColor;
            }
            Renderer_drawSprite(renderer, cache.tiredMark, 0, (float)(nameX + width + 40), (float)iconY);
        }
        if (spare) {
            renderer->drawColor = BATTLE_YELLOW;
            color1 = BATTLE_YELLOW;
            if (!tired) color2 = BATTLE_YELLOW;
            if (!hideMercy) Renderer_drawSprite(renderer, cache.spareStar, 0,
                (float)(nameX + width + 20), (float)iconY);
        }
        SET_REAL(draw, mnamecolor1, color1);
        SET_REAL(draw, mnamecolor2, color2);
        renderer->vtable->drawTextColor(renderer, name.text, (float)nameX, (float)textY,
            1, 1, 0, color1, color2, color2, color1, 1, -1);
        PreprocessedText_free(name);

        if (menu != 13) {
            renderer->drawColor = BATTLE_GRAY;
            RValue comment = GMLArray_get(descriptions, i);
            if (!draw->japanese) {
                battleDrawLabel(draw, comment, nameX + width + 60, textY);
            } else {
                PreprocessedText label = battleText(draw, comment);
                if (80 + width + 60 + battleTextWidth(draw, label.text) / 2 < 415)
                    battleDrawText(draw, label.text, nameX + width + 60, textY, 0.5);
                PreprocessedText_free(label);
            }
            renderer->drawColor = BATTLE_MAROON;
            battleRectangle(draw, draw->x + 420, barY, draw->x + 500, barY + 15);
            renderer->drawColor = BATTLE_LIME;
            GMLReal fraction = RValue_toReal(GMLArray_get(hp, i)) / RValue_toReal(GMLArray_get(maxHp, i));
            battleRectangle(draw, draw->x + 420, barY, (draw->x + 420) + fraction * (GMLReal)80, barY + 15);
            renderer->drawColor = BATTLE_WHITE;
            battleDrawLocalized(draw, "HP", "obj_battlecontroller_slash_Draw_0_gml_173_0",
                draw->x + 424, draw->y + 364, 1, 0.5);
            if (battleEqual(draw, GET_GLOBAL(draw, chapter), 3) && battleObject(draw, cache.knightObject) != nullptr)
                renderer->vtable->drawText(renderer, "???", (float)(draw->x + 424), (float)barY, 1, 0.5f, 0, -1);
            else battleDrawPercent(draw, fraction * 100, draw->x + 424, barY);
        } else {
            int32_t character = RValue_toInt32(GMLArray_get(battleArray(GET_GLOBAL(draw, partyChar)), draw->turn));
            RValue plain = battleLocalize(draw, "Standard", "obj_battlecontroller_slash_Draw_0_gml_172_0");
            RValue action = plain;
            switch (character) {
                case 2: action = GMLArray_get(battleRow(GET_GLOBAL(draw, actnamesus), i),
                    RValue_toInt32(battleChoice(draw, 2))); break;
                case 3: action = GMLArray_get(battleRow(GET_GLOBAL(draw, actnameral), i),
                    RValue_toInt32(battleChoice(draw, 2))); break;
                case 4: action = GMLArray_get(battleRow(GET_GLOBAL(draw, actnamenoe), i),
                    RValue_toInt32(battleChoice(draw, 2))); break;
                default: break;
            }
            if (action.type == RVALUE_STRING && action.string != nullptr &&
                (strcmp(action.string, "S-Action") == 0 || strcmp(action.string, "R-Action") == 0 ||
                 strcmp(action.string, "N-Action") == 0)) action = plain;
            renderer->drawColor = RValue_toColour(GMLArray_get(battleArray(GET_SELF(draw, hpcolorsoft)), character - 1));
            battleDrawWrapped(draw, action, nameX + nameMax + 60, textY, 514 - (80 + nameMax + 60));
            RValue_free(&plain);
        }

        GMLReal mercyAmount = RValue_toReal(amount);
        if (mercyAmount >= 100) mercyAmount = 100;
        if (cache.chapter5 && mercyAmount < 100) Instance_setSelfVar(draw->self, cache.mercyamt, amount);
        else SET_REAL(draw, mercyamt, mercyAmount);
        if (hideMercy) continue;

        GMLReal mercyPercent = cache.chapter5 ? GMLReal_bankersRound(RValue_toReal(amount))
            : GMLReal_ceil((RValue_toReal(amount) / RValue_toReal(max)) * 100);
        if (mercyPercent > 100) mercyPercent = 100;
        bool cannot = battleEqual(draw, GMLArray_get(cannotSpare, i), 1);
        renderer->drawColor = (uint32_t)Color_lerp(BATTLE_ORANGE, 0x0000FF, 0.5f);
        battleRectangle(draw, draw->x + 520, barY, draw->x + 600, barY + 15);
        renderer->drawColor = BATTLE_YELLOW;
        if (mercyAmount > 0 && !cannot) {
            battleRectangle(draw, draw->x + 520, barY, draw->x + 520 + mercyPercent * (GMLReal)0.8, barY + 15);
        }
        renderer->drawColor = BATTLE_WHITE;
        battleDrawLocalized(draw, "MERCY", "obj_battlecontroller_slash_Draw_0_gml_208_0",
            draw->x + 524, draw->y + 364, draw->japanese ? 0.5 : 1.0, 0.5);
        renderer->drawColor = BATTLE_MAROON;
        if (!cannot) battleDrawPercent(draw, mercyPercent, draw->x + 524, barY);
        else {
            renderer->vtable->drawLine(renderer, (float)(draw->x + 519), (float)barY,
                (float)(draw->x + 600), (float)(barY + 15), 2, BATTLE_MAROON, renderer->drawAlpha);
            renderer->vtable->drawLine(renderer, (float)(draw->x + 519), (float)(barY + 15),
                (float)(draw->x + 600), (float)barY, 2, BATTLE_MAROON, renderer->drawAlpha);
        }
    }
    SET_REAL(draw, i, 3);
}

static void battleSetCoord(const BattleDraw* draw, int32_t id, RValue value, int32_t page, int32_t choice) {
    if (!cache.chapter5) {
        Instance_setSelfVar(draw->self, id, RValue_makeReal(choice));
        return;
    }
    if (page) value = value.type == RVALUE_INT32 ? RValue_makeInt32(value.int32 - 6) : RValue_makeReal(RValue_toReal(value) - 6);
    Instance_setSelfVar(draw->self, id, value);
}

static bool battlePacifyGlow(const BattleDraw* draw) {
    GMLArray* monsters = battleArray(GET_GLOBAL(draw, monster));
    GMLArray* status = battleArray(GET_GLOBAL(draw, monsterstatus));
    bool glow = false;
    if (!battleEqual(draw, GET_GLOBAL(draw, encounterno), 31)) {
        for (int32_t i = 0; i < 3; ++i) {
            if (battleEqual(draw, GMLArray_get(monsters, i), 1) &&
                battleEqual(draw, GMLArray_get(status, i), 1)) {
                glow = true;
                break;
            }
        }
    }
    SET_REAL(draw, sglowi, 3);
    SET_REAL(draw, pacify_glow, glow);
    return glow;
}

static void battleActCursor(const BattleDraw* draw, int32_t choice) {
    GMLReal tripTimer = SELF_REAL(draw, triptickettimer);
    if (RValue_toBool(GET_SELF(draw, tripticket))) {
        if (choice == 2) {
            RValue held = battleCall(draw, &cache.leftHeld, "gml_Script_left_h", nullptr, 0);
            tripTimer = RValue_toBool(held) ? tripTimer + 1 : GMLReal_fmax(0, tripTimer - 1);
            RValue_free(&held);
        } else tripTimer = 0;
        SET_REAL(draw, triptickettimer, tripTimer);
    }
    if (tripTimer > 0) {
        int32_t x = choice == 1 || choice == 3 || choice == 5 ? 230 : 10;
        int32_t y = choice > 3 ? 445 : choice > 1 ? 415 : 385;
        SET_REAL(draw, icx, x);
        SET_REAL(draw, icy, y);
        Renderer_drawSprite(draw->renderer, cache.heartEscape, (int32_t)(tripTimer / 4),
            (float)(draw->x + x - tripTimer), (float)(draw->y + y));
        if (tripTimer > 28) {
            Instance_setSelfVar(draw->globals, cache.bmenuno, RValue_makeReal(-999));
            SET_REAL(draw, tripticketcon, 1);
        }
        battleMenuFont(draw);
    } else battleGridCursor(draw, choice, 230);
}

static void battleDrawSpells(const BattleDraw* draw) {
    bool legacy = battleEqual(draw, GMLArray_get(battleArray(GET_GLOBAL(draw, flag)), 34), 1);
    int32_t who = legacy
        ? RValue_toInt32(GMLArray_get(battleArray(GET_GLOBAL(draw, partyChar)), draw->turn)) : draw->turn;
    SET_REAL(draw, thischar, who);
    int32_t choice = RValue_toInt32(battleChoice(draw, 2));
    int32_t page = choice > 5;
    choice -= page * 6;
    battleSetCoord(draw, cache.spellcoord, battleChoice(draw, 2), page, choice);
    SET_REAL(draw, page, page);
    battleGridCursor(draw, choice, 230);
    RValue costs = legacy ? GET_GLOBAL(draw, spellcost) : GET_GLOBAL(draw, battlespellcost);
    RValue spells = legacy ? GET_GLOBAL(draw, spell) : GET_GLOBAL(draw, battlespell);
    RValue names = legacy ? GET_GLOBAL(draw, spellnameb) : GET_GLOBAL(draw, battlespellname);
    RValue descriptions = legacy ? GET_GLOBAL(draw, spelldescb) : GET_GLOBAL(draw, battlespelldesc);
    GMLArray* costRow = battleRow(costs, who);
    GMLArray* spellRow = battleRow(spells, who);
    GMLArray* nameRow = battleRow(names, who);
    GMLArray* specialRow = legacy ? nullptr : battleRow(GET_GLOBAL(draw, battlespellspecial), who);
    RValue tension = GET_GLOBAL(draw, tension);
    uint32_t specialColor = BATTLE_WHITE;
    if (!legacy) {
        int32_t character = RValue_toInt32(GMLArray_get(battleArray(GET_GLOBAL(draw, partyChar)), who));
        specialColor = RValue_toColour(GMLArray_get(battleArray(GET_SELF(draw, hpcolorsoft)), character - 1));
    }
    Renderer* renderer = draw->renderer;
    bool floweryLocked = cache.chapter5 && !legacy && battleObject(draw, cache.floweryObject) != nullptr &&
        RValue_toBool(GET_SELF(draw, disablesusieralseiattack));

    for (int32_t i = 0; i < 3; ++i) {
        SET_REAL(draw, i, i);
        GMLReal y = (draw->y + 375) + i * 30;
        for (int32_t col = 0; col < 2; ++col) {
            int32_t slot = page * 6 + i * 2 + col;
            renderer->drawColor = BATTLE_WHITE;
            if (!legacy && !battleLess(draw, GMLArray_get(specialRow, slot), RValue_makeReal(1))) {
                renderer->drawColor = specialColor;
            }
            bool cant = !legacy && battleSpellLocked(draw, GMLArray_get(nameRow, slot));
            bool pacifySpell = battleEqual(draw, GMLArray_get(spellRow, slot), 3) ||
                battleEqual(draw, GMLArray_get(spellRow, slot), 8) ||
                (cache.chapter5 && !legacy && battleEqual(draw, GMLArray_get(spellRow, slot), 13));
            if (battleLess(draw, tension, GMLArray_get(costRow, slot)) || cant) {
                renderer->drawColor = BATTLE_GRAY;
            } else if ((!legacy || col == 0) && pacifySpell && battlePacifyGlow(draw)) {
                renderer->drawColor = legacy ? cache.tiredColor : battlePacifyColor(draw);
            }
            battleDrawLabel(draw, GMLArray_get(nameRow, slot), draw->x + (col == 0 ? 30 : 260), y);
        }
    }
    SET_REAL(draw, i, 3);
    if (cache.chapter5 && !legacy) SET_REAL(draw, iii, 12);

    int32_t slot = page * 6 + choice;
    RValue cost = GMLArray_get(costRow, slot);
    bool hidden = floweryLocked && NativeScript_compareReals(GMLReal_floor((RValue_toReal(cost) /
        RValue_toReal(GET_GLOBAL(draw, maxtension))) * (GMLReal)100), 50, draw->epsilon) == 0;
    if (!hidden) {
        renderer->drawColor = BATTLE_GRAY;
        battleDrawLabel(draw, GMLArray_get(battleRow(descriptions, who), slot),
            draw->x + draw->spellOffset, draw->y + 375);
    }
    battleDrawCost(draw, cost, draw->x + draw->spellOffset, legacy, true, hidden);
}

static void battleDrawItems(const BattleDraw* draw) {
    int32_t choice = RValue_toInt32(battleChoice(draw, 4));
    int32_t page = choice > 5;
    choice -= page * 6;
    battleSetCoord(draw, cache.itemcoord, battleChoice(draw, 4), page, choice);
    SET_REAL(draw, page, page);
    battleGridCursor(draw, choice, draw->japanese ? 240 : 230);

    Renderer* renderer = draw->renderer;
    RValue names = GET_SELF(draw, tempitemnameb);
    for (int32_t i = 0; i < 3; ++i) {
        SET_REAL(draw, i, i);
        int32_t slot = page * 6 + i * 2;
        GMLReal y = (draw->y + 375) + i * 30;
        renderer->drawColor = BATTLE_WHITE;
        for (int32_t col = 0; col < 2; ++col) {
            RValue value = GMLArray_get(battleRow(names, slot + col), draw->turn);
            PreprocessedText label = battleText(draw, value);
            GMLReal width = battleTextWidth(draw, label.text);
            GMLReal scale = width > 200 ? (GMLReal)200 / width : 1.0;
            battleDrawText(draw, label.text, draw->x + (col == 0 ? 30 : 260), y, scale);
            PreprocessedText_free(label);
        }
    }
    SET_REAL(draw, i, 3);

    if (page == 1 || !battleEqual(draw, GMLArray_get(battleArray(GET_GLOBAL(draw, item)), 6), 0)) {
        GMLReal wave = GMLReal_sin(RValue_toReal(GET_SELF(draw, s_siner)) / (GMLReal)10) * (GMLReal)2;
        if (page == 0) Renderer_drawSprite(renderer, cache.moreArrow, 0,
            (float)(draw->x + 470), (float)((draw->y + 445) + wave));
        else Renderer_drawSpriteExt(renderer, cache.moreArrow, 0,
            (float)(draw->x + 470), (float)((draw->y + 395) - wave), 1, -1, 0, BATTLE_WHITE, 1);
    }
    renderer->drawColor = BATTLE_GRAY;
    GMLArray* descriptions = battleRow(GET_SELF(draw, tempitemdescb), page * 6 + choice);
    battleDrawLabel(draw, GMLArray_get(descriptions, draw->turn), draw->x + draw->spellOffset, draw->y + 375);
}

static void battleDrawActs(const BattleDraw* draw) {
    int32_t choice = RValue_toInt32(battleChoice(draw, 9));
    battleSetCoord(draw, cache.actcoord, battleChoice(draw, 9), 0, choice);
    SET_REAL(draw, page, 0);

    int32_t character = RValue_toInt32(GMLArray_get(battleArray(GET_GLOBAL(draw, partyChar)), draw->turn));
    int32_t enemy = RValue_toInt32(GET_SELF(draw, thisenemy));
    if (cache.chapter5) SET_REAL(draw, __acti, 6);
    int32_t ids[4][5] = {
        {cache.g_canact, cache.actcost, cache.g_actsimul, cache.g_actname, cache.g_actdesc},
        {cache.canactsus, cache.actcostsus, cache.actsimulsus, cache.actnamesus, cache.actdescsus},
        {cache.canactral, cache.actcostral, cache.actsimulral, cache.actnameral, cache.actdescral},
        {cache.canactnoe, cache.actcostnoe, cache.actsimulnoe, cache.actnamenoe, cache.actdescnoe},
    };
    const int32_t destination[5] = {cache.canact, cache.acttpcost, cache.actsimul, cache.actname, cache.actdesc};
    GMLArray* source[5] = {nullptr};
    if (character >= 1 && character <= 4) {
        for (int32_t j = 0; j < 5; ++j)
            source[j] = battleRow(Instance_getSelfVar(draw->globals, ids[character - 1][j]), enemy);
    }
    for (int32_t j = 0; j < 5; ++j) {
        if (cache.chapter5 && j > 0 && (character < 1 || character > 4)) continue;
        RValue* destinationArray = IntRValueHashMap_getOrInsertUndefined(&draw->self->selfVars, destination[j]);
        draw->ctx->currentArrayOwner = (void*)(intptr_t)(BATTLE_ACT_OWNER + j);
        for (int32_t i = 0; i < 6; ++i) {
            RValue value = (j == 0 && source[j] == nullptr) ? (cache.chapter5 ? RValue_makeInt32(0) : RValue_makeReal(0))
                : GMLArray_get(source[j], i);
            VM_setArrayElement(draw->ctx, destinationArray, i, value);
        }
    }

    battleActCursor(draw, choice);
    Renderer* renderer = draw->renderer;
    GMLArray* actors = battleRow(GET_GLOBAL(draw, actactor), RValue_toInt32(battleChoice(draw, 11)));
    GMLArray* costs = battleArray(GET_SELF(draw, acttpcost));
    GMLArray* names = battleArray(GET_SELF(draw, actname));
    GMLArray* descriptions = battleArray(GET_SELF(draw, actdesc));
    GMLArray* haveChar = battleArray(GET_SELF(draw, havechar));
    GMLArray* hp = battleArray(GET_GLOBAL(draw, hp));
    RValue tension = GET_GLOBAL(draw, tension);

    for (int32_t i = 0; i < 6; ++i) {
        SET_REAL(draw, i, i);
        RValue actor = character == 1 ? GMLArray_get(actors, i) : RValue_makeReal(0);
        bool both = battleEqual(draw, actor, 4);
        bool susie = both || battleEqual(draw, actor, 2);
        bool ralsei = both || battleEqual(draw, actor, 3);
        bool noelle = battleEqual(draw, actor, 5);
        bool noSusie = susie && (battleEqual(draw, GMLArray_get(haveChar, 1), 0) ||
            !battleLess(draw, RValue_makeReal(0), GMLArray_get(hp, 2)));
        bool noRalsei = ralsei && (battleEqual(draw, GMLArray_get(haveChar, 2), 0) ||
            !battleLess(draw, RValue_makeReal(0), GMLArray_get(hp, 3)));
        bool noNoelle = noelle && (battleEqual(draw, GMLArray_get(haveChar, 3), 0) ||
            !battleLess(draw, RValue_makeReal(0), GMLArray_get(hp, 4)));
        bool cant = noSusie || noRalsei || noNoelle || battleLess(draw, tension, GMLArray_get(costs, i));
        GMLReal monsterType = RValue_toReal(GMLArray_get(battleArray(GET_GLOBAL(draw, monstertype)), enemy));
        if (i == 3 && monsterType == 59 &&
            RValue_toReal(GMLArray_get(battleArray(GET_GLOBAL(draw, flag)), 1044)) < 150) cant = true;
        Instance* background = battleObject(draw, cache.tennaBgObject);
        if (monsterType == 103 && character == 2 && i == 1 && background != nullptr &&
            OBJECT_REAL(background, myscore) < (battleHasJeviltail(draw) ? 30 : 20)) cant = true;
        GMLReal charOffset = both ? 60 : susie || ralsei || noelle ? 30 : 0;
        int32_t xOffset = (i & 1) ? 230 : 0;
        int32_t yOffset = (i / 2) * 30;
        uint32_t susBlend = noSusie ? BATTLE_GRAY : BATTLE_WHITE;
        uint32_t ralBlend = noRalsei ? BATTLE_GRAY : BATTLE_WHITE;
        uint32_t noeBlend = noNoelle ? BATTLE_GRAY : BATTLE_WHITE;
        SET_REAL(draw, cant, cant);
        Instance_setSelfVar(draw->self, cache.chartime, actor);
        SET_REAL(draw, charoffset, charOffset);
        SET_REAL(draw, xoffset, xOffset);
        SET_REAL(draw, yoffset, yOffset);
        SET_REAL(draw, drawsus, susie);
        SET_REAL(draw, drawral, ralsei);
        SET_REAL(draw, drawnoe, noelle);
        SET_REAL(draw, susblend, susBlend);
        SET_REAL(draw, ralblend, ralBlend);
        SET_REAL(draw, noeblend, noeBlend);

        renderer->drawColor = cant ? BATTLE_GRAY : BATTLE_WHITE;
        GMLReal y = (draw->y + 375) + yOffset;
        GMLReal headShift = cache.chapter5 && both ? 6 : 0;
        if (susie) Renderer_drawSpriteExt(renderer, cache.headSusie, 0,
            (float)(((draw->x + 30) - headShift) + xOffset), (float)y, 1, 1, 0, susBlend, 1);
        if (ralsei) Renderer_drawSpriteExt(renderer, cache.headRalsei, 0,
            (float)(((draw->x + (both ? 60 : 30)) - headShift) + xOffset), (float)y, 1, 1, 0, susBlend, 1);
        if (noelle) Renderer_drawSpriteExt(renderer, cache.headNoelle, 0,
            (float)((draw->x + 30) + xOffset), (float)y, 1, 1, 0, noeBlend, 1);

        if (draw->spamton != nullptr) {
            GMLReal progress = RValue_toReal(Instance_getSelfVar(draw->spamton, cache.savemeactcon));
            int32_t sprite = progress > 4 ? cache.headNoelle : progress > 2 ? cache.headSusie : cache.headRalsei;
            if (progress > 0) Renderer_drawSpriteExt(renderer, sprite, 0, (float)(draw->x + 30),
                (float)(draw->y + 380), 1, 1, 0, noeBlend, 1);
        }

        PreprocessedText name = battleText(draw, GMLArray_get(names, i));
        GMLReal width = battleTextWidth(draw, name.text);
        if (width < 1) width = 1;
        GMLReal scale = (206 - charOffset) / width;
        if (scale > 1) scale = 1;
        if (scale < (GMLReal)0.5) scale = (GMLReal)0.5;
        if (cache.chapter5 && i == 0 && !cant) {
            Instance* floradinn = battleObject(draw, cache.floradinnObject);
            if (floradinn != nullptr && battleEqual(draw, Instance_getSelfVar(floradinn, cache.flowerArena), 1))
                renderer->drawColor = BATTLE_LIME;
        }
        battleDrawText(draw, name.text, draw->x + 30 + charOffset + xOffset, y, scale);
        PreprocessedText_free(name);
    }
    SET_REAL(draw, i, 6);

    renderer->drawColor = BATTLE_GRAY;
    battleDrawLabel(draw, GMLArray_get(descriptions, choice), draw->x + 500, draw->y + 375);
    if (battleLess(draw, RValue_makeReal(0), GET_GLOBAL(draw, tensionselect))) {
        battleDrawCost(draw, GMLArray_get(costs, choice), draw->x + 500, true, false, false);
    }
    battleFlashTarget(draw, GMLArray_get(battleArray(GET_GLOBAL(draw, monsterinstance)),
        RValue_toInt32(battleChoice(draw, 11))));
    if (RValue_toBool(GET_SELF(draw, tripticket))) {
        renderer->drawColor = 255;
        battleDrawLocalized(draw, "X", "obj_battlecontroller_slash_Draw_0_gml_819_0",
            draw->x + 158 + (draw->japanese ? 14 : 0), draw->y + 405, 1, 1);
        renderer->drawColor = (uint32_t)-1;
    }
}

static void battleDrawParty(const BattleDraw* draw, int32_t menu) {
    RValue choice = battleChoice(draw, menu);
    battleTargetCursor(draw, choice);

    Renderer* renderer = draw->renderer;
    GMLArray* party = battleArray(GET_GLOBAL(draw, partyChar));
    GMLArray* names = battleArray(GET_GLOBAL(draw, charname));
    GMLArray* hp = battleArray(GET_GLOBAL(draw, hp));
    GMLArray* maxHp = battleArray(GET_GLOBAL(draw, maxhp));
    RValue target = GMLArray_get(battleArray(GET_GLOBAL(draw, charinstance)), RValue_toInt32(choice));
    for (int32_t i = 0; i < 3; ++i) {
        SET_REAL(draw, i, i);
        RValue character = GMLArray_get(party, i);
        if (battleEqual(draw, character, 0)) continue;

        battleFlashTarget(draw, target);
        int32_t who = RValue_toInt32(character);
        renderer->drawColor = BATTLE_WHITE;
        battleDrawLabel(draw, GMLArray_get(names, who), draw->x + 80, (draw->y + 375) + i * 30);
        GMLReal y = (draw->y + 380) + i * 30;
        renderer->drawColor = BATTLE_MAROON;
        battleRectangle(draw, draw->x + 400, y, draw->x + 500, y + 15);
        renderer->drawColor = BATTLE_LIME;
        GMLReal fraction = RValue_toReal(GMLArray_get(hp, who)) / RValue_toReal(GMLArray_get(maxHp, who));
        GMLReal width = GMLReal_fmax(-100, fraction * 100);
        battleRectangle(draw, draw->x + 400, y, (draw->x + 400) + width, y + 15);
    }
    SET_REAL(draw, i, 3);
}

static void battleDrawActionHints(const BattleDraw* draw) {
    RValue debug = battleCall(draw, &cache.debugCheck, "gml_Script_scr_debug", nullptr, 0);
    bool debugEnabled = RValue_toBool(debug);
    RValue_free(&debug);
    if (!debugEnabled) return;
    if (!battleEqual(draw, GMLArray_get(battleArray(GET_GLOBAL(draw, flag)), 34), 0) ||
        !battleEqual(draw, GET_GLOBAL(draw, myfight), 0)) return;
    int32_t menu = RValue_toInt32(GET_GLOBAL(draw, bmenuno));
    if (menu != 11 && menu != 13 && menu != 2) return;

    RValue key = RValue_makeReal(65);
    RValue keyDown = battleCall(draw, &cache.keyCheck, "gml_Script_sunkus_kb_check", &key, 1);
    bool down = RValue_toBool(keyDown);
    RValue_free(&keyDown);
    if (!down) return;

    bool present[3] = {false};
    for (int32_t i = 0; i < 3; ++i) {
        RValue character = RValue_makeReal(i + 2);
        RValue result = battleCall(draw, &cache.haveChar, "gml_Script_scr_havechar", &character, 1);
        present[i] = RValue_toBool(result);
        RValue_free(&result);
    }
    const int32_t enabledIds[3] = {cache.canactsus, cache.canactral, cache.canactnoe};
    const int32_t namesIds[3] = {cache.actnamesus, cache.actnameral, cache.actnamenoe};
    const char* const prefixes[3] = {"S-Action", "R-Action", "N-Action"};
    GMLArray* monsters = battleArray(GET_GLOBAL(draw, monster));
    GMLArray* instances = battleArray(GET_GLOBAL(draw, monsterinstance));
    GMLArray* monsterXs = battleArray(GET_GLOBAL(draw, monsterx));
    GMLArray* monsterYs = battleArray(GET_GLOBAL(draw, monstery));
    GMLArray* colors = battleArray(GET_SELF(draw, hpcolorsoft));
    Renderer* renderer = draw->renderer;
    int32_t oldFont = renderer->drawFont;

    for (int32_t i = 0; i < 3; ++i) {
        SET_REAL(draw, i, i);
        if (!RValue_toBool(GMLArray_get(monsters, i))) continue;
        GMLReal offsetX = 0, offsetY = 0, y = 0, maxWidth = 0;
        RValue target = GMLArray_get(instances, i);
        if (target.type != RVALUE_UNDEFINED && RValue_toInt32(target) >= INSTANCE_ID_BASE) {
            int32_t id = RValue_toInt32(target);
            Instance* enemy = hmget(draw->ctx->runner->instancesById, id);
            if (enemy != nullptr && enemy->active && !enemy->destroyed) {
                offsetX = RValue_toReal(Instance_getSelfVar(enemy, cache.sactionboxx));
                offsetY = RValue_toReal(Instance_getSelfVar(enemy, cache.sactionboxy));
            }
        }
        RValue font = RValue_makeString("main");
        RValue result = NativeScript_call(draw->ctx, &cache.drawFont, "gml_Script_scr_84_set_draw_font", &font, 1);
        RValue_free(&result);

        GMLReal x = RValue_toReal(GMLArray_get(monsterXs, i));
        GMLReal top = RValue_toReal(GMLArray_get(monsterYs, i));
        for (int32_t character = 0; character < 3; ++character) {
            if (!present[character]) continue;
            renderer->drawColor = RValue_toColour(GMLArray_get(colors, character + 1));
            GMLArray* enabled = battleRow(Instance_getSelfVar(draw->globals, enabledIds[character]), i);
            GMLArray* names = battleRow(Instance_getSelfVar(draw->globals, namesIds[character]), i);
            for (int32_t j = 0; j < 3; ++j) {
                if (!battleEqual(draw, GMLArray_get(enabled, j), 1)) continue;
                RValue value = GMLArray_get(names, j);
                PreprocessedText name = battleText(draw, value);
                GMLReal width = battleTextWidth(draw, name.text) - 45;
                if (width > maxWidth) maxWidth = width;
                bool defaultName = value.type == RVALUE_STRING && value.string != nullptr &&
                    strcmp(value.string, prefixes[character]) == 0;
                if (defaultName && character == 0) {
                    battleDrawText(draw, name.text, x - 200 + offsetX, top + y + offsetY, 1);
                } else {
                    char label[256];
                    snprintf(label, sizeof(label), "%s - %s", prefixes[character],
                        defaultName ? "Standard" : name.text);
                    battleDrawText(draw, label, x - 200 + offsetX, top + y + offsetY, 1);
                }
                PreprocessedText_free(name);
                y += 18;
            }
        }
        if (y > 0) {
            renderer->drawColor = 0xFF00FF;
            renderer->vtable->drawRectangle(renderer, (float)(x - 210 + offsetX), (float)(top + offsetY),
                (float)(x - 80 + maxWidth + offsetX), (float)(top + y + offsetY),
                renderer->drawColor, renderer->drawAlpha, true);
        }
    }
    renderer->drawFont = oldFont;
}

static void battleDrawQueen(const BattleDraw* draw) {
    if (!battleEqual(draw, GET_GLOBAL(draw, chapter), 2) ||
        !battleEqual(draw, GET_GLOBAL(draw, myfight), 0)) return;
    int32_t menu = RValue_toInt32(GET_GLOBAL(draw, bmenuno));
    if (menu != 1 && menu != 3 && menu != 11 && menu != 12 && menu != 13) return;

    Instance* queen = battleObject(draw, cache.queenObject);
    if (queen == nullptr) return;
    Renderer* renderer = draw->renderer;
    GMLReal value;
    if (battleObject(draw, cache.berdlyObject) != nullptr) {
        value = RValue_toReal(Instance_getSelfVar(queen, cache.bardlymercy));
        renderer->drawColor = BATTLE_GRAY;
        battleDrawLocalized(draw, "Berdly", "obj_battlecontroller_slash_Draw_0_gml_653_0",
            draw->x + 80, draw->y + 407, 1, 1);
    } else {
        GMLReal current = RValue_toReal(Instance_getSelfVar(queen, cache.shieldacthp));
        GMLReal maximum = RValue_toReal(Instance_getSelfVar(queen, cache.shieldactmaxhp));
        value = (current / maximum) * 10;
        renderer->drawColor = BATTLE_GRAY;
        battleDrawLocalized(draw, "Shield", "obj_queen_enemy_slash_Draw_0_gml_67_0",
            draw->x + 80, draw->y + 407, 1, 1);
    }
    if (value < 0) value = 0;
    if (value > 100) value = 100;
    renderer->drawColor = BATTLE_WHITE;
    renderer->vtable->drawRectangle(renderer, (float)(draw->x + 520), (float)(draw->y + 418),
        (float)(draw->x + 600), (float)(draw->y + 433), BATTLE_GRAY, renderer->drawAlpha, false);
    renderer->vtable->drawRectangle(renderer, (float)(draw->x + 520), (float)(draw->y + 418),
        (float)(draw->x + 520 + value * (GMLReal)0.8), (float)(draw->y + 433), BATTLE_YELLOW,
        renderer->drawAlpha, false);

    if (!draw->japanese) {
        bool protected = RValue_toReal(Instance_getSelfVar(queen, cache.shieldhp)) > 1;
        GMLReal x = draw->x + 210 + (draw->turn > 0 && menu == 13 ? 100 : 0);
        battleDrawLocalized(draw, protected ? "(Protected)" : "(Defenseless)",
            protected ? "obj_queen_enemy_slash_Draw_0_gml_78_0" : "obj_queen_enemy_slash_Draw_0_gml_82_0",
            x, draw->y + 376, 1, 1);
    }
}

static GMLReal battleLerp(GMLReal a, GMLReal b, GMLReal t) {
    GMLReal result = a + (b - a) * t;
#ifdef USE_FLOAT_REALS
    if (result == a && a != b) result = GMLReal_nextafter(a, b);
#endif
    return result;
}

static void battleDrawKitsuneTail(const BattleDraw* draw) {
    Instance* netskie = battleObject(draw, cache.netskieObject);
    Instance* writer = battleObject(draw, cache.writerObject);
    if (netskie == nullptr || writer == nullptr ||
        !battleEqual(draw, Instance_getSelfVar(netskie, cache.drawKitsuneTail), 1) ||
        !battleEqual(draw, Instance_getSelfVar(writer, cache.reachedend), 1)) return;
    Renderer_drawSpriteExt(draw->renderer, cache.kitsuneTail,
        RValue_toInt32(Instance_getSelfVar(netskie, cache.drawKitsuneIndex)),
        (float)(draw->x + 552), (float)(draw->y + 368), 2, 2, 0, BATTLE_WHITE, 1);
    Instance** instances = draw->ctx->runner->instancesByObject[cache.netskieObject];
    for (size_t i = 0; i < arrlenu(instances); ++i) {
        if (!instances[i]->active) continue;
        GMLReal index = RValue_toReal(Instance_getSelfVar(instances[i], cache.drawKitsuneIndex));
        Instance_setSelfVar(instances[i], cache.drawKitsuneIndex, RValue_makeReal(index + (GMLReal)1 / (GMLReal)3));
    }
}

static void battleCallText(const BattleDraw* draw, BuiltinFunc func, GMLReal x, GMLReal y, RValue text,
    bool ext, GMLReal scaleX, GMLReal scaleY) {
    RValue args[] = {RValue_makeReal(x), RValue_makeReal(y), text, RValue_makeReal(9999), RValue_makeReal(9999),
        RValue_makeReal(scaleX), RValue_makeReal(scaleY), RValue_makeReal(0)};
    if (!ext) {
        args[3] = RValue_makeReal(scaleX);
        args[4] = RValue_makeReal(scaleY);
        args[5] = RValue_makeReal(0);
    }
    RValue result = func(draw->ctx, args, ext ? 8 : 6);
    RValue_free(&result);
}

static void battleDrawFloweryMercy(const BattleDraw* draw) {
    if (!battleEqual(draw, GET_GLOBAL(draw, myfight), 0)) return;
    int32_t menu = RValue_toInt32(GET_GLOBAL(draw, bmenuno));
    if (menu != 1 && menu != 3 && menu != 11 && menu != 12 && menu != 13) return;
    Instance* flowery = battleObject(draw, cache.floweryObject);
    if (flowery == nullptr) return;

    static const char* const names[6] = {"Aqua", "Seth", "Orange", "Green", "Blue", "Yellow"};
    static const char* const keys[6] = {
        "obj_battlecontroller_slash_Draw_0_gml_787_0", "obj_battlecontroller_slash_Draw_0_gml_795_0",
        "obj_battlecontroller_slash_Draw_0_gml_805_0", "obj_battlecontroller_slash_Draw_0_gml_813_0",
        "obj_battlecontroller_slash_Draw_0_gml_823_0", "obj_battlecontroller_slash_Draw_0_gml_831_0",
    };
    Renderer* renderer = draw->renderer;
    GMLCamera* camera = Runner_getCameraForView(draw->ctx->runner, 0);
    GMLReal viewX = camera != nullptr ? (GMLReal)camera->viewX : -1;
    GMLReal viewY = camera != nullptr ? (GMLReal)camera->viewY : -1;
    uint32_t barColor = (uint32_t)Color_lerp(BATTLE_ORANGE, 0x0000FF, 0.5f);
    GMLReal mercyWidth = draw->japanese ? 0.5 : 1.0;
    GMLReal phase = RValue_toReal(Instance_getSelfVar(flowery, cache.phase));
    for (int32_t p = 3; p <= 5; ++p) {
        if (NativeScript_compareReals(phase, p, draw->epsilon) != 0) continue;
        for (int32_t row = 0; row < 2; ++row) {
            int32_t index = (p - 3) * 2 + row;
            GMLReal offset = row * 32;
            RValue mercy = Instance_getSelfVar(flowery, cache.mercyIds[index]);
            renderer->drawColor = BATTLE_GRAY;
            RValue name = battleLocalize(draw, names[index], keys[index]);
            battleCallText(draw, cache.textExtTransformed, viewX + 80, viewY + 407 + offset, name, true, 1, 1);
            RValue_free(&name);
            RValue bar[] = {RValue_makeReal(viewX + 520), RValue_makeReal(viewY + 418 + offset - 5),
                RValue_makeReal(viewX + 600), RValue_makeReal(viewY + 433 + offset - 5), mercy,
                RValue_makeReal(barColor), RValue_makeReal(BATTLE_YELLOW), RValue_makeReal(BATTLE_YELLOW),
                RValue_makeReal(0), RValue_makeReal(1), RValue_makeReal(0)};
            RValue result = cache.healthbar(draw->ctx, bar, 11);
            RValue_free(&result);
            renderer->drawColor = BATTLE_WHITE;
            RValue label = battleLocalize(draw, "MERCY", "obj_battlecontroller_slash_Draw_0_gml_208_0");
            battleCallText(draw, cache.textTransformed, viewX + 524, viewY + 397 + offset, label, false, mercyWidth, 0.5);
            RValue_free(&label);
            renderer->drawColor = BATTLE_MAROON;
            RValue number = cache.toString(draw->ctx, &mercy, 1);
            char text[64];
            snprintf(text, sizeof(text), "%s%%", number.type == RVALUE_STRING && number.string != nullptr ? number.string : "");
            RValue_free(&number);
            battleCallText(draw, cache.textTransformed, viewX + 524, viewY + 413 + offset, RValue_makeString(text), false, 1, 0.5);
        }
    }
}

static void battleDrawPanel(const BattleDraw* draw) {
    GMLReal bp = RValue_toReal(GET_SELF(draw, bp));
    GMLReal bpy = RValue_toReal(GET_SELF(draw, bpy));
    GMLReal tp = RValue_toReal(GET_SELF(draw, tp));
    GMLReal tpy = RValue_toReal(GET_SELF(draw, tpy));
    SET_REAL(draw, xx, draw->x);
    SET_REAL(draw, yy, draw->y);
    SET_REAL(draw, tpoff, (tp - tpy) + draw->y);
    SET_REAL(draw, bpoff, (-bp + bpy) + draw->y);

    RValue intro = GET_SELF(draw, intro);
    if (battleEqual(draw, intro, 1)) {
        GMLReal gap = bpy - bp;
        if (NativeScript_compareReals(bp, bpy - 1, draw->epsilon) < 0) {
            bp += NativeScript_compareReals(gap, 40, draw->epsilon) < 0
                ? GMLReal_bankersRound(gap / (GMLReal)2.5) : 30;
        } else {
            bp = bpy;
        }
        SET_REAL(draw, bp, bp);
        if (NativeScript_compareReals(bp, bpy, draw->epsilon) == 0) SET_REAL(draw, intro, 0);
    } else if (battleEqual(draw, intro, 2)) {
        GMLReal gap = bpy - bp;
        if (NativeScript_compareReals(bp, 0, draw->epsilon) > 0) {
            bp -= GMLReal_bankersRound(gap / (GMLReal)5) > 15
                ? GMLReal_bankersRound(gap / (GMLReal)2.5) : 30;
        } else {
            bp = 0;
        }
        SET_REAL(draw, bp, bp);
    }
    if (cache.chapter5 && battleEqual(draw, GET_GLOBAL(draw, chapter), 5)) {
        if (battleEqual(draw, GET_SELF(draw, hidebattleui), 1)) {
            bp = battleLerp(bp, 0, (GMLReal)0.3);
            SET_REAL(draw, bp, bp);
        }
        if (draw->ctx->runner->currentRoomIndex == cache.flowerclimbRoom) {
            bp = battleLerp(bp, 0, (GMLReal)0.3);
            SET_REAL(draw, bp, bp);
        }
    }

    battleRouxlsButtons(draw);
    Renderer* renderer = draw->renderer;
    GMLReal left = draw->x - 10, right = draw->x + 700;
    GMLReal top = 480 - bp;
    renderer->drawColor = 0;
    battleRectangle(draw, left, 481 + draw->y, right, (top - 4) + draw->y);
    renderer->drawColor = RValue_toColour(GET_SELF(draw, bcolor));
    battleRectangle(draw, left, (top - 3) + draw->y, right, (top - 2) + draw->y);
    battleRectangle(draw, left, (top + 34) + draw->y, right, (top + 36) + draw->y);
    RValue result = NativeScript_call(draw->ctx, &cache.charbox, "gml_Script_scr_charbox", nullptr, 0);
    RValue_free(&result);
}

static bool battleChapter3Prelude(BattleDraw* draw) {
    Instance* cursor = battleObject(draw, cache.cursorObject);
    Instance* knight = battleObject(draw, cache.knightObject);
    if (cursor != nullptr && battleEqual(draw, Instance_getSelfVar(cursor, cache.disablesbattleui), 1)) return false;
    if (knight != nullptr && OBJECT_REAL(knight, end_cutscene_version) > 0) return false;
    Instance* actor = battleObject(draw, cache.actorTennaObject);
    Instance* zoom = battleObject(draw, cache.zoomObject);
    bool zoomIntro = zoom != nullptr && RValue_toBool(Instance_getSelfVar(zoom, cache.minigameinsanityintro));
    bool threePart = actor != nullptr && OBJECT_REAL(actor, threepartmode) == 1 &&
        battleObject(draw, cache.lightemupObject) != nullptr;
    if (!threePart && !zoomIntro) {
        if (battleObject(draw, cache.susiezillaObject) != nullptr ||
            battleObject(draw, cache.chefsObject) != nullptr ||
            battleObject(draw, cache.rhythmObject) != nullptr) return false;
        Instance* ui = battleObject(draw, cache.minigameUiObject);
        if (ui != nullptr && battleEqual(draw, Instance_getSelfVar(ui, cache.enabled), 1)) return false;
        if (battleObject(draw, cache.shootoutObject) != nullptr &&
            battleObject(draw, cache.tennaObject) != nullptr) return false;
        if (zoom != nullptr && OBJECT_REAL(zoom, con) == 0) {
            RValue sprite = Instance_getSelfVar(zoom, cache.screenshot);
            RValue exists = cache.spriteExists(draw->ctx, &sprite, 1);
            bool present = RValue_toBool(exists);
            RValue_free(&exists);
            if (present) return false;
        }
    }
    for (int32_t i = 0; i < 3; ++i) {
        if (cache.boardRooms[i] < 0 || draw->ctx->runner->currentRoomIndex != cache.boardRooms[i]) continue;
        Instance* conversation = battleObject(draw, cache.conversationObject);
        Instance* elnina = battleObject(draw, cache.elninaObject);
        if (!((conversation != nullptr && OBJECT_REAL(conversation, introcon) < 2) ||
            (elnina != nullptr && OBJECT_REAL(elnina, intro) < 4)))
            SET_REAL(draw, battletimer, SELF_REAL(draw, battletimer) + 1);
        if (SELF_REAL(draw, battletimer) == 30) {
            SET_REAL(draw, battletimer, 0);
            SET_REAL(draw, battleseconds, SELF_REAL(draw, battleseconds) + 1);
            if (SELF_REAL(draw, battleseconds) == 60) {
                SET_REAL(draw, battleseconds, 0);
                SET_REAL(draw, battleminutes, SELF_REAL(draw, battleminutes) + 1);
            }
        }
        break;
    }
    return true;
}

static void battleTripTicket(const BattleDraw* draw) {
    VMContext* ctx = draw->ctx;
    Runner* runner = ctx->runner;
    if (SELF_REAL(draw, tripticketcon) == 1) {
        RValue result = battleCall(draw, &cache.soundFree, "gml_Script_snd_free_all", nullptr, 0);
        RValue_free(&result);
        battleSound(draw, cache.escapedSound, false);
        RValue message[] = {RValue_makeReal(0), RValue_makeString("* Escaped..."),
            RValue_makeString("obj_battlecontroller_slash_Draw_0_gml_1003_0")};
        result = battleCall(draw, &cache.message, "gml_Script_msgsetloc", message, 3);
        RValue_free(&result);
        result = battleCall(draw, &cache.battleText, "gml_Script_scr_battletext_default", nullptr, 0);
        RValue_free(&result);
        RValue duration = RValue_makeReal(90);
        result = battleCall(draw, &cache.fadeout, "gml_Script_scr_fadeout", &duration, 1);
        Instance* fade = VM_findInstanceByTarget(ctx, RValue_toInt32(result));
        if (fade != nullptr) VMBuiltins_setVariable(ctx, fade, BUILTIN_VAR_DEPTH, "depth", RValue_makeReal(-1000), -1);
        RValue_free(&result);
        SET_REAL(draw, triptickettimer, 0);
        SET_REAL(draw, tripticketcon, 2);
        int32_t base = Runner_pushInstancesOfObject(runner, cache.borderObject);
        int32_t end = (int32_t)arrlen(runner->instanceSnapshots);
        for (int32_t i = base; i < end; ++i) {
            Instance* border = runner->instanceSnapshots[i];
            if (!border->active) continue;
            CallFrame* caller = ctx->currentCallFrame;
            Instance* oldSelf = caller->self;
            Instance* oldOther = caller->other;
            caller->self = border;
            caller->other = draw->self;
            RValue speed = RValue_makeReal(0.01);
            result = battleCall(draw, &cache.hideBorder, "gml_Script_hide_border", &speed, 1);
            RValue_free(&result);
            caller->self = oldSelf;
            caller->other = oldOther;
        }
        Runner_popInstanceSnapshot(runner, base);
    }
    if (SELF_REAL(draw, tripticketcon) == 2) {
        SET_REAL(draw, triptickettimer, SELF_REAL(draw, triptickettimer) + 1);
        if (SELF_REAL(draw, triptickettimer) >= 120) {
            Instance_setSelfVar(draw->globals, cache.fighting, RValue_makeReal(0));
            Instance_setSelfVar(draw->globals, cache.interact, RValue_makeReal(3));
            Runner_createInstance(runner, 0, 0, cache.persistentFadeObject);
            Instance_setSelfVar(draw->globals, cache.entrance, RValue_makeReal(0));
            RValue result = battleCall(draw, &cache.loseChar, "gml_Script_scr_losechar", nullptr, 0);
            RValue_free(&result);
            Instance_setSelfVar(draw->globals, cache.facing, RValue_makeReal(3));
            RValue key = RValue_makeReal(18);
            result = battleCall(draw, &cache.removeKey, "gml_Script_scr_keyitemremove", &key, 1);
            RValue_free(&result);
            RValue room = RValue_makeReal(cache.escapeRoom);
            BuiltinFunc go = VM_findBuiltin(ctx, "room_goto");
            result = go(ctx, &room, 1);
            RValue_free(&result);
        }
    }
}

static bool battlecontrollerDraw(VMContext* ctx, RValue* outResult) {
    Runner* runner = ctx->runner;
    Instance* self = ctx->currentCallFrame->self;
    if (self == nullptr || runner->renderer == nullptr) return false;
    if (cache.chapter5) {
        const int32_t special[3] = {cache.pinkObject, cache.blueObject, cache.yellowObject};
        for (int32_t i = 0; i < 3; ++i) {
            if (special[i] < 0) continue;
            Instance** instances = runner->instancesByObject[special[i]];
            for (size_t j = 0; j < arrlenu(instances); ++j) {
                if (instances[j]->active) return false;
            }
        }
    }

    GMLCamera* camera = Runner_getCameraForView(runner, 0);
    BattleDraw draw = {
        .ctx = ctx, .self = self, .globals = ctx->globalScopeInstance, .renderer = runner->renderer,
        .x = camera != nullptr ? (GMLReal)camera->viewX : -1,
        .y = camera != nullptr ? (GMLReal)camera->viewY : -1,
        .epsilon = runner->mathEpsilon,
    };
    RValue lang = GET_GLOBAL(&draw, lang);
    draw.japanese = lang.type == RVALUE_STRING && lang.string != nullptr && strcmp(lang.string, "ja") == 0;
    draw.spellOffset = draw.japanese ? 496 : 500;
    if (battleEqual(&draw, GET_GLOBAL(&draw, chapter), 3) && !battleChapter3Prelude(&draw)) {
        *outResult = RValue_makeUndefined();
        return true;
    }
    Instance* zoom = battleObject(&draw, cache.zoomObject);
    if (zoom != nullptr && RValue_toBool(Instance_getSelfVar(zoom, cache.minigameinsanityintro))) {
        GMLReal y = battleLerp(SELF_REAL(&draw, ypostenna), 58, (GMLReal)0.4);
        SET_REAL(&draw, ypostenna, y);
        draw.y += y;
        VMBuiltins_setVariable(ctx, self, BUILTIN_VAR_DEPTH, "depth", RValue_makeReal(-999999999), -1);
    }
    if (battleEqual(&draw, GET_GLOBAL(&draw, chapter), 2) &&
        battleObject(&draw, cache.gigaQueenObject) != nullptr) {
        int32_t state = RValue_toInt32(GET_SELF(&draw, gigaqueencon));
        GMLReal timer = RValue_toReal(GET_SELF(&draw, gigaqueentimer));
        GMLReal movement = RValue_toReal(GET_SELF(&draw, gigaqueeny));
        if (state == 1 || state == 2 || state == 4 || state == 5) {
            timer += 1;
            SET_REAL(&draw, gigaqueentimer, timer);
            GMLReal start = state == 1 || state == 5 ? 0 : state == 2 ? 100 : 200;
            GMLReal end = state == 1 ? 100 : state == 5 ? 200 : 0;
            movement = start + (end - start) * (timer / 10);
            SET_REAL(&draw, gigaqueeny, movement);
            if (timer == 10) SET_REAL(&draw, gigaqueencon, 0);
        } else if (state == 3) {
            movement = 200;
            SET_REAL(&draw, gigaqueeny, movement);
        }
        draw.y += movement;
    }
    draw.spamton = battleEqual(&draw, GET_GLOBAL(&draw, chapter), 2)
        ? battleObject(&draw, cache.spamtonObject) : nullptr;
    battleDrawPanel(&draw);

    if (battleEqual(&draw, GET_GLOBAL(&draw, myfight), 0)) {
        draw.turn = RValue_toInt32(GET_GLOBAL(&draw, charturn));
        RValue menu = GET_GLOBAL(&draw, bmenuno);
        if (battleEqual(&draw, menu, 1) || battleEqual(&draw, menu, 3) ||
            battleEqual(&draw, menu, 11) || battleEqual(&draw, menu, 12) || battleEqual(&draw, menu, 13)) {
            battleDrawEnemies(&draw, RValue_toInt32(menu));
        } else if (battleEqual(&draw, menu, 2)) {
            battleDrawSpells(&draw);
        } else if (battleEqual(&draw, menu, 4)) {
            battleDrawItems(&draw);
        } else if (battleEqual(&draw, menu, 9)) {
            battleDrawActs(&draw);
        } else if (battleEqual(&draw, menu, 7) || battleEqual(&draw, menu, 8)) {
            battleDrawParty(&draw, RValue_toInt32(menu));
        }
    }
    battleDrawActionHints(&draw);
    if (cache.chapter5 && battleEqual(&draw, GET_GLOBAL(&draw, chapter), 5)) {
        battleDrawKitsuneTail(&draw);
        battleDrawFloweryMercy(&draw);
    }
    battleDrawQueen(&draw);
    if (battleEqual(&draw, GET_GLOBAL(&draw, chapter), 3)) battleTripTicket(&draw);
    *outResult = RValue_makeUndefined();
    return true;
}

static int32_t battleSpriteID(const DataWin* dataWin, const char* name) {
    for (uint32_t i = 0; i < dataWin->sprt.count; ++i) {
        const Sprite* sprite = &dataWin->sprt.sprites[i];
        if (sprite->present && strcmp(sprite->name, name) == 0) return (int32_t)i;
    }
    return -1;
}

void NativeChapter3BattlecontrollerDraw_register(VMContext* ctx) {
    const char* title = ctx->dataWin->gen8.displayName;
    if (title == nullptr) return;
    cache.chapter5 = strcmp(title, "DELTARUNE Chapter 5") == 0;
    if (strcmp(title, "DELTARUNE Chapter 3") != 0 ||
        !DataWin_isVersionAtLeast(ctx->dataWin, 2, 3, 1, 0)) return;

    cache.charbox = (NativeCallBinding)NATIVE_CALL_BINDING_INIT;
    cache.drawFont = (NativeCallBinding)NATIVE_CALL_BINDING_INIT;
    cache.localization = (NativeCallBinding)NATIVE_CALL_BINDING_INIT;
    cache.stringWidth = VM_findBuiltin(ctx, "string_width");
    cache.keyboardCheck = VM_findBuiltin(ctx, "keyboard_check");
    cache.choose = VM_findBuiltin(ctx, "choose");
    cache.spriteExists = VM_findBuiltin(ctx, "sprite_exists");
    if (cache.choose == nullptr || cache.spriteExists == nullptr) return;
    if (cache.stringWidth == nullptr || cache.keyboardCheck == nullptr ||
        !NativeScript_canCall(ctx, &cache.charbox, "gml_Script_scr_charbox") ||
        !NativeScript_canCall(ctx, &cache.drawFont, "gml_Script_scr_84_set_draw_font") ||
        !NativeScript_canCall(ctx, &cache.localization, "gml_Script_stringsetloc")) return;
    if (cache.chapter5) {
        cache.healthbar = VM_findBuiltin(ctx, "draw_healthbar");
        cache.textExtTransformed = VM_findBuiltin(ctx, "draw_text_ext_transformed");
        cache.textTransformed = VM_findBuiltin(ctx, "draw_text_transformed");
        cache.toString = VM_findBuiltin(ctx, "string");
        if (cache.healthbar == nullptr || cache.textExtTransformed == nullptr ||
            cache.textTransformed == nullptr || cache.toString == nullptr) return;
    }
    if (!VM_registerNativeScript(ctx, "gml_Object_obj_battlecontroller_Draw_0", battlecontrollerDraw)) return;

#define RESOLVE_SELF(name) cache.name = NativeScript_getSelfVarID(ctx, #name);
#define RESOLVE_GLOBAL(name) cache.name = NativeScript_getGlobalVarID(ctx, #name);
    BATTLE_SELF_VARS(RESOLVE_SELF)
    BATTLE_GLOBAL_VARS(RESOLVE_GLOBAL)
#undef RESOLVE_GLOBAL
#undef RESOLVE_SELF
    cache.healthbar = VM_findBuiltin(ctx, "draw_healthbar");
    cache.textExtTransformed = VM_findBuiltin(ctx, "draw_text_ext_transformed");
    cache.textTransformed = VM_findBuiltin(ctx, "draw_text_transformed");
    cache.toString = VM_findBuiltin(ctx, "string");
#define RESOLVE_OBJECT(field, text) \
    cache.field##Object = -1; \
    for (uint32_t i = 0; i < ctx->dataWin->objt.count; ++i) { \
        const GameObject* object = &ctx->dataWin->objt.objects[i]; \
        if (object->present && strcmp(object->name, text) == 0) { cache.field##Object = (int32_t)i; break; } \
    }
    CH3_OBJECTS(RESOLVE_OBJECT)
#undef RESOLVE_OBJECT
#define RESOLVE_CALL(field, text) cache.field = (NativeCallBinding)NATIVE_CALL_BINDING_INIT;
    CH3_CALLS(RESOLVE_CALL)
#undef RESOLVE_CALL
    for (int32_t i = 0; i < 3; ++i) cache.boardRooms[i] = -1;
    cache.escapeRoom = -1;
    for (uint32_t i = 0; i < ctx->dataWin->room.count; ++i) {
        const char* name = ctx->dataWin->room.rooms[i].name;
        if (strcmp(name, "room_board_1") == 0) cache.boardRooms[0] = (int32_t)i;
        if (strcmp(name, "room_board_2") == 0) cache.boardRooms[1] = (int32_t)i;
        if (strcmp(name, "room_board_3") == 0) cache.boardRooms[2] = (int32_t)i;
        if (strcmp(name, "room_dw_ch3_man") == 0) cache.escapeRoom = (int32_t)i;
    }
    cache.heartEscape = battleSpriteID(ctx->dataWin, "spr_heartgtfo");
    cache.errorSound = cache.moveSound = cache.escapedSound = -1;
    for (uint32_t i = 0; i < ctx->dataWin->sond.count; ++i) {
        const char* name = ctx->dataWin->sond.sounds[i].name;
        if (name == nullptr) continue;
        if (strcmp(name, "snd_error") == 0) cache.errorSound = (int32_t)i;
        if (strcmp(name, "snd_menumove") == 0) cache.moveSound = (int32_t)i;
        if (strcmp(name, "snd_escaped") == 0) cache.escapedSound = (int32_t)i;
    }

    cache.g_canact = NativeScript_getGlobalVarID(ctx, "canact");
    cache.g_actsimul = NativeScript_getGlobalVarID(ctx, "actsimul");
    cache.g_actname = NativeScript_getGlobalVarID(ctx, "actname");
    cache.g_actdesc = NativeScript_getGlobalVarID(ctx, "actdesc");
    cache.partyChar = NativeScript_getGlobalVarID(ctx, "char");
    cache.heart = battleSpriteID(ctx->dataWin, "spr_heart");
    cache.tiredMark = battleSpriteID(ctx->dataWin, "spr_tiredmark");
    cache.spareStar = battleSpriteID(ctx->dataWin, "spr_sparestar");
    cache.moreArrow = battleSpriteID(ctx->dataWin, "spr_morearrow");
    cache.headSusie = battleSpriteID(ctx->dataWin, "spr_headsusie");
    cache.headRalsei = battleSpriteID(ctx->dataWin, "spr_headralsei");
    cache.headNoelle = battleSpriteID(ctx->dataWin, "spr_headnoelle");
    cache.gigaQueenObject = -1;
    cache.queenObject = -1;
    cache.berdlyObject = -1;
    cache.spamtonObject = -1;
    cache.floweryObject = -1;
    cache.floradinnObject = -1;
    cache.netskieObject = -1;
    cache.writerObject = -1;
    cache.pinkObject = -1;
    cache.blueObject = -1;
    cache.yellowObject = -1;
    for (uint32_t i = 0; i < ctx->dataWin->objt.count; ++i) {
        const GameObject* object = &ctx->dataWin->objt.objects[i];
        if (!object->present) continue;
        const char* name = object->name;
        if (strcmp(name, "obj_gigaqueen_enemy") == 0) cache.gigaQueenObject = (int32_t)i;
        else if (strcmp(name, "obj_queen_enemy") == 0) cache.queenObject = (int32_t)i;
        else if (strcmp(name, "obj_berdlyplug_enemy") == 0) cache.berdlyObject = (int32_t)i;
        else if (strcmp(name, "obj_spamton_neo_enemy") == 0) cache.spamtonObject = (int32_t)i;
        else if (strcmp(name, "obj_flowery_enemy") == 0) cache.floweryObject = (int32_t)i;
        else if (strcmp(name, "obj_floradinn_enemy") == 0) cache.floradinnObject = (int32_t)i;
        else if (strcmp(name, "obj_netskie_enemy") == 0) cache.netskieObject = (int32_t)i;
        else if (strcmp(name, "obj_writer") == 0) cache.writerObject = (int32_t)i;
        else if (strcmp(name, "obj_pink_enemy") == 0) cache.pinkObject = (int32_t)i;
        else if (strcmp(name, "obj_blue_enemy") == 0) cache.blueObject = (int32_t)i;
        else if (strcmp(name, "obj_yellow_enemy") == 0) cache.yellowObject = (int32_t)i;
    }
    cache.flowerclimbRoom = -1;
    for (uint32_t i = 0; i < ctx->dataWin->room.count; ++i) {
        if (strcmp(ctx->dataWin->room.rooms[i].name, "room_dw_fcastle_flowerclimb") == 0) {
            cache.flowerclimbRoom = (int32_t)i;
            break;
        }
    }
    cache.kitsuneTail = battleSpriteID(ctx->dataWin, "spr_kitsune_tail_check2");
    cache.phase = NativeScript_getSelfVarID(ctx, "phase");
    cache.flowerArena = NativeScript_getSelfVarID(ctx, "flowery_arena");
    cache.drawKitsuneTail = NativeScript_getSelfVarID(ctx, "draw_kitsune_tail");
    cache.drawKitsuneIndex = NativeScript_getSelfVarID(ctx, "draw_kitsune_index");
    cache.reachedend = NativeScript_getSelfVarID(ctx, "reachedend");
    static const char* const mercyNames[6] = {"aqua_mercy", "purple_mercy", "orange_mercy", "green_mercy", "blue_mercy", "yellow_mercy"};
    for (int32_t i = 0; i < 6; ++i) cache.mercyIds[i] = NativeScript_getSelfVarID(ctx, mercyNames[i]);
    cache.savemeactcon = NativeScript_getSelfVarID(ctx, "savemeactcon");
    cache.shieldhp = NativeScript_getSelfVarID(ctx, "shieldhp");
    cache.shieldacthp = NativeScript_getSelfVarID(ctx, "shieldacthp");
    cache.shieldactmaxhp = NativeScript_getSelfVarID(ctx, "shieldactmaxhp");
    cache.bardlymercy = NativeScript_getSelfVarID(ctx, "bardlymercy");
    cache.sactionboxx = NativeScript_getSelfVarID(ctx, "sactionboxx");
    cache.sactionboxy = NativeScript_getSelfVarID(ctx, "sactionboxy");
    cache.tiredColor = (uint32_t)Color_lerp(0xFFFF00, 0xFF0000, 0.3f);
}
