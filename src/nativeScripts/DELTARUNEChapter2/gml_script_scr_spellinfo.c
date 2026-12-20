#include "nativeScripts/native_runtime.h"

#include "gml_array.h"
#include "instance.h"
#include "runner.h"

#include <string.h>

#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

static struct {
    int32_t lang, charweapon, chapter, flag, maxtension, berdly;
    int32_t cost, spelltarget, spellname, spellnameb, spelldescb, spelldesc;
    int32_t spellanim, spellusable, spelltext, usable;
    int32_t i, j, spellid, spell;
    int32_t spellnameArray, spellnamebArray, spelldescbArray, spelldescArray;
    int32_t spellcostArray, spellusableArray, spelltargetArray;
    NativeCallBinding spellInfoCall;
    NativeCallBinding localize;
    int32_t menuI, menuJ, menuIndex, party, monster, monstertype, battleactcount;
    int32_t battlespell, battlespellcost, battlespellname, battlespelldesc;
    int32_t battlespelltarget, battlespellspecial;
    int32_t canact[4], actcost[4], actname[4], actdesc[4];
    int32_t actsimul, actsimulsus, actsimulral, actactor;
    int32_t myself, shieldhurt, shield;
} cache;

typedef struct {
    const char* name;
    const char* battleName;
    const char* battleDescription;
    const char* description;
    int32_t target;
    int32_t cost;
} SpellInfo;

static const SpellInfo spells[] = {
    { " ", " ", "None", " ", 0, -1 },
    { "Rude Sword", "RudeSword", "Rude#Damage#", "Deals moderate Rude-elemental damage to#one foe. Depends on Attack & Magic.", 2, 125 },
    { "Heal Prayer", "Heal Prayer", "Heal#Ally", "Heavenly light restores a little HP to#one party member. Depends on Magic.", 1, 80 },
    { "Pacify", "Pacify", "Spare#TIRED foe", "SPARE a tired enemy by putting them to sleep.", 2, 40 },
    { "Rude Buster", "Rude Buster", "Rude#Damage#", "Deals moderate Rude-elemental damage to#one foe. Depends on Attack & Magic.", 2, 125 },
    { "Red Buster", "Red Buster", "Red#Damage#", " ", 2, 0 },
    { "Dual Heal", "Dual Heal", "Heal All#30 HP", " ", 0, 0 },
    { "ACT", "ACT", "Use#action", "Do all sorts of things.#It isn't magic.", 0, 0 },
    { "SleepMist", "Sleep Mist", "Spare#TIRED foes", "A cold mist sweeps through,#sparing all TIRED enemies.", 0, 80 },
    { "IceShock", "IceShock", "Damage#w/ ICE", "Deals magical ICE damage to#one enemy.", 2, 40 },
    { "SnowGrave", "SnowGrave", "Fatal", "Deals the fatal damage to#all of the enemies.", 0, 0 },
    { "UltimatHeal", "UltimatHeal", "Best#healing", "Heals 1 party member to the#best of Susie's ability.", 1, 250 },
};

static bool runSpellInfo(VMContext* ctx, RValue arg, RValue* outResult) {
    Instance* global = ctx->globalScopeInstance;
    if (IntRValueHashMap_contains(&global->selfVars, cache.lang)) {
        RValue lang = Instance_getSelfVar(global, cache.lang);
        if (lang.type != RVALUE_STRING || lang.string == nullptr || strcmp(lang.string, "en") != 0)
            return false;
    }

    Instance* self = ctx->currentCallFrame->self;
    if (arg.type == RVALUE_STRING || arg.type == RVALUE_ARRAY ||
        arg.type == RVALUE_STRUCT || arg.type == RVALUE_METHOD)
        return false;
    GMLReal number = RValue_toReal(arg);
    GMLReal epsilon = ctx->runner->mathEpsilon;
    int32_t id = -1;
    for (int32_t i = 0; i < 12; ++i) {
        if (NativeScript_compareReals(number, i, epsilon) == 0) {
            id = i;
            break;
        }
    }
    const SpellInfo fallback = { " ", " ", " ", " ", 1, -1 };
    const SpellInfo* info = id >= 0 ? &spells[id] : &fallback;
    GMLReal cost = info->cost;
    int32_t target = info->target;
    int32_t anim = 0;
    const char* description = info->description;

    if (id == 2 || id == 3)
        Instance_setSelfVar(self, cache.usable, RValue_makeReal(0));
    if (id == 4 || id == 9 || id == 10) {
        RValue weapons = Instance_getSelfVar(global, cache.charweapon);
        int32_t index = id == 4 ? 2 : 4;
        GMLReal weapon = RValue_toReal(GMLArray_getOnArrayRef(&weapons, index));
        if (id == 4 && NativeScript_compareReals(weapon, 7, epsilon) == 0)
            cost = 100;
        if (id == 10)
            cost = RValue_toReal(Instance_getSelfVar(global, cache.maxtension)) * 2;
        if (id != 4 && NativeScript_compareReals(weapon, 13, epsilon) == 0)
            cost *= (GMLReal)0.5;
    }
    if (id == 7 && NativeScript_compareReals(
            RValue_toReal(Instance_getSelfVar(global, cache.chapter)), 2, epsilon) == 0)
        description = "You can do many things.#Don't confuse it with magic.";
    if (id == 10 && VM_findInstanceByTarget(ctx, cache.berdly) != nullptr) {
        RValue flags = Instance_getSelfVar(global, cache.flag);
        if (NativeScript_compareReals(RValue_toReal(GMLArray_getOnArrayRef(&flags, 924)), 4, epsilon) < 0)
            target = 3;
        else
            anim = 1;
    }
    Instance_setSelfVar(self, cache.cost, RValue_makeReal(cost));
    Instance_setSelfVar(self, cache.spelltarget, RValue_makeReal(target));
    Instance_setSelfVar(self, cache.spellname, RValue_makeString(info->name));
    Instance_setSelfVar(self, cache.spellnameb, RValue_makeString(info->battleName));
    Instance_setSelfVar(self, cache.spelldescb, RValue_makeString(info->battleDescription));
    Instance_setSelfVar(self, cache.spelldesc, RValue_makeString(description));
    Instance_setSelfVar(self, cache.spellanim, RValue_makeReal(anim));
    Instance_setSelfVar(self, cache.spellusable, RValue_makeReal(0));
    Instance_setSelfVar(self, cache.spelltext, RValue_makeString(" "));
    *outResult = RValue_makeUndefined();
    return true;
}

static bool spellInfo(VMContext* ctx, RValue* outResult) {
    if (ctx->currentCallFrame->scriptArgsCount < 1) return false;
    return runSpellInfo(ctx, NativeScript_getArgument(ctx, 0), outResult);
}

static void setSpellArray(VMContext* ctx, int32_t variable, int32_t row, int32_t column, RValue value) {
    RValue* outer = IntRValueHashMap_getOrInsertUndefined(&ctx->globalScopeInstance->selfVars, variable);
    RValue inner = GMLArray_getOnArrayRef(outer, row);
    RValue previous = GMLArray_getOnArrayRef(&inner, column);
    if (previous.type == value.type) {
        if (value.type == RVALUE_REAL && previous.real == value.real) return;
        if (value.type == RVALUE_STRING && previous.string != nullptr && value.string != nullptr &&
            strcmp(previous.string, value.string) == 0)
            return;
    }
    VM_setArrayElement(ctx, outer, row, inner);
    VM_setArrayElement(ctx, GMLArray_slot(outer->array, row), column, value);
}

static bool spellInfoAll(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    Instance* global = ctx->globalScopeInstance;
    const int32_t destinations[] = {
        cache.spellnameArray, cache.spellnamebArray, cache.spelldescbArray,
        cache.spelldescArray, cache.spellcostArray, cache.spellusableArray,
        cache.spelltargetArray
    };
    const int32_t sources[] = {
        cache.spellname, cache.spellnameb, cache.spelldescb, cache.spelldesc,
        cache.cost, cache.spellusable, cache.spelltarget
    };

    Instance_setSelfVar(self, cache.j, RValue_makeReal(0));
    for (int32_t j = 0; j < 6; ++j) {
        Instance_setSelfVar(self, cache.i, RValue_makeReal(0));
        for (int32_t i = 0; i < 12; ++i) {
            RValue spells = Instance_getSelfVar(global, cache.spell);
            RValue row = GMLArray_getOnArrayRef(&spells, j);
            RValue id = GMLArray_getOnArrayRef(&row, i);
            Instance_setSelfVar(self, cache.spellid, id);
            id = Instance_getSelfVar(self, cache.spellid);
            RValue result;
            if (!runSpellInfo(ctx, id, &result))
                result = NativeScript_call(ctx, &cache.spellInfoCall, "gml_Script_scr_spellinfo", &id, 1);
            RValue_free(&result);
            for (int32_t n = 0; n < 7; ++n)
                setSpellArray(ctx, destinations[n], j, i, Instance_getSelfVar(self, sources[n]));
            Instance_setSelfVar(self, cache.i, RValue_makeReal(i + 1));
        }
        Instance_setSelfVar(self, cache.j, RValue_makeReal(j + 1));
    }
    *outResult = RValue_makeUndefined();
    return true;
}

static RValue globalElement(VMContext* ctx, int32_t variable, int32_t index) {
    RValue array = Instance_getSelfVar(ctx->globalScopeInstance, variable);
    return GMLArray_getOnArrayRef(&array, index);
}

static RValue globalCell(VMContext* ctx, int32_t variable, int32_t row, int32_t column) {
    RValue inner = globalElement(ctx, variable, row);
    return GMLArray_getOnArrayRef(&inner, column);
}

static void setGlobalElement(VMContext* ctx, int32_t variable, int32_t index, RValue value) {
    RValue* array = IntRValueHashMap_getOrInsertUndefined(&ctx->globalScopeInstance->selfVars, variable);
    VM_setArrayElement(ctx, array, index, value);
}

static RValue localized(VMContext* ctx, const char* text, const char* key) {
    Instance* global = ctx->globalScopeInstance;
    RValue lang = Instance_getSelfVar(global, cache.lang);
    if (!IntRValueHashMap_contains(&global->selfVars, cache.lang) ||
        (lang.type == RVALUE_STRING && lang.string != nullptr && strcmp(lang.string, "en") == 0))
        return RValue_makeString(text);
    RValue args[] = { RValue_makeString(text), RValue_makeString(key) };
    return NativeScript_call(ctx, &cache.localize, "gml_Script_stringsetloc", args, 2);
}

static bool spellMenuSetup(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    GMLReal epsilon = ctx->runner->mathEpsilon;
    bool differentNames = false;
    RValue type = RValue_makeIndependent(globalElement(ctx, cache.monstertype, 0));
    Instance_setSelfVar(self, cache.menuI, RValue_makeReal(1));
    for (int32_t i = 1; i < 3; ++i) {
        if (NativeScript_compareReals(RValue_toReal(globalElement(ctx, cache.monster, i)), 1, epsilon) == 0) {
            RValue equal = NativeScript_binary(ctx, NATIVE_OP_EQUAL,
                globalElement(ctx, cache.monstertype, i), type);
            if (!RValue_toBool(equal)) differentNames = true;
            RValue_free(&equal);
        }
        Instance_setSelfVar(self, cache.menuI, RValue_makeReal(i + 1));
    }
    RValue_free(&type);

    static const char* const actionNames[] = { "", "S-Action", "R-Action", "N-Action" };
    static const char* const actionKeys[] = {
        "", "scr_monstersetup_slash_scr_monstersetup_gml_1053_0",
        "scr_monstersetup_slash_scr_monstersetup_gml_1057_0",
        "scr_monstersetup_slash_scr_monstersetup_gml_1061_0"
    };
    Instance_setSelfVar(self, cache.menuI, RValue_makeReal(0));
    for (int32_t i = 0; i < 3; ++i) {
        Instance_setSelfVar(self, cache.menuJ, RValue_makeReal(0));
        for (int32_t j = 0; j < 6; ++j) {
            setSpellArray(ctx, cache.battlespell, i, j, RValue_makeReal(0));
            GMLReal character = RValue_toReal(globalElement(ctx, cache.party, i));
            for (int32_t actor = 0; actor < 4; ++actor) {
                if (NativeScript_compareReals(character, actor + 1, epsilon) != 0 ||
                    NativeScript_compareReals(RValue_toReal(globalCell(ctx, cache.canact[actor], 0, j)), 1, epsilon) != 0)
                    continue;
                setSpellArray(ctx, cache.battlespell, i, j, RValue_makeReal(-1));
                if (NativeScript_compareReals(RValue_toReal(globalElement(ctx, cache.battleactcount, i)), j + 1, epsilon) < 0)
                    setGlobalElement(ctx, cache.battleactcount, i, RValue_makeReal(j + 1));
                setSpellArray(ctx, cache.battlespellcost, i, j, globalCell(ctx, cache.actcost[actor], 0, j));
                setSpellArray(ctx, cache.battlespellname, i, j, globalCell(ctx, cache.actname[actor], 0, j));
                if (actor != 0 && differentNames) {
                    RValue name = localized(ctx, actionNames[actor], actionKeys[actor]);
                    setSpellArray(ctx, cache.battlespellname, i, j, name);
                    RValue_free(&name);
                }
                setSpellArray(ctx, cache.battlespelldesc, i, j, globalCell(ctx, cache.actdesc[actor], 0, j));
                setSpellArray(ctx, cache.battlespelltarget, i, j, RValue_makeReal(actor == 0 ? 0 : 2));
                setSpellArray(ctx, cache.battlespellspecial, i, j, RValue_makeReal(actor + 1));
            }
            Instance_setSelfVar(self, cache.menuJ, RValue_makeReal(j + 1));
        }
        Instance_setSelfVar(self, cache.menuI, RValue_makeReal(i + 1));
    }
    RValue result;
    spellInfoAll(ctx, &result);
    RValue_free(&result);
    const int32_t destinations[] = {
        cache.battlespell, cache.battlespellcost, cache.battlespellname,
        cache.battlespelldesc, cache.battlespelltarget
    };
    const int32_t sources[] = {
        cache.spell, cache.spellcostArray, cache.spellnamebArray,
        cache.spelldescbArray, cache.spelltargetArray
    };
    Instance_setSelfVar(self, cache.menuI, RValue_makeReal(0));
    for (int32_t i = 0; i < 3; ++i) {
        Instance_setSelfVar(self, cache.menuJ, RValue_makeReal(0));
        for (int32_t j = 0; j < 12; ++j) {
            GMLReal index = RValue_toReal(globalElement(ctx, cache.battleactcount, i)) + j;
            Instance_setSelfVar(self, cache.menuIndex, RValue_makeReal(index));
            for (int32_t n = 0; n < 5; ++n) {
                int32_t character = RValue_toInt32(globalElement(ctx, cache.party, i));
                setSpellArray(ctx, destinations[n], i, (int32_t)index, globalCell(ctx, sources[n], character, j));
            }
            Instance_setSelfVar(self, cache.menuJ, RValue_makeReal(j + 1));
        }
        Instance_setSelfVar(self, cache.menuI, RValue_makeReal(i + 1));
    }
    *outResult = RValue_makeUndefined();
    return true;
}

static void queenActionText(VMContext* ctx, int32_t variable, int32_t row,
    int32_t column, const char* text, const char* key) {
    RValue value = localized(ctx, text, key);
    setSpellArray(ctx, variable, row, column, value);
    RValue_free(&value);
}

static bool queenOther11(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    GMLReal epsilon = ctx->runner->mathEpsilon;
    int32_t row = RValue_toInt32(Instance_getSelfVar(self, cache.myself));
    Instance* shield = VM_findInstanceByTarget(ctx, cache.shield);
    bool loosen = shield == nullptr || NativeScript_compareReals(
        RValue_toReal(Instance_getSelfVar(shield, cache.shieldhurt)), 2, epsilon) == 0;
    queenActionText(ctx, cache.actname[0], row, 0, loosen ? "Loosen" : "Toast",
        loosen ? "obj_queen_enemy_slash_Other_11_gml_10_0" : "obj_queen_enemy_slash_Other_11_gml_15_0");
    setSpellArray(ctx, cache.actsimul, row, 0, RValue_makeReal(loosen ? 0 : 1));
    queenActionText(ctx, cache.actname[0], row, 1, loosen ? "GroupLoosen" : "GroupToast",
        loosen ? "obj_queen_enemy_slash_Other_11_gml_11_0" : "obj_queen_enemy_slash_Other_11_gml_16_0");
    queenActionText(ctx, cache.actname[1], row, 0, loosen ? "Loosen" : "Toast",
        loosen ? "obj_queen_enemy_slash_Other_11_gml_22_0" : "obj_queen_enemy_slash_Other_11_gml_26_0");
    setSpellArray(ctx, cache.actsimulsus, row, 0, RValue_makeReal(loosen ? 0 : 1));
    queenActionText(ctx, cache.actname[2], row, 0, loosen ? "Loosen" : "Toast",
        loosen ? "obj_queen_enemy_slash_Other_11_gml_32_0" : "obj_queen_enemy_slash_Other_11_gml_36_0");
    setSpellArray(ctx, cache.actsimulral, row, 0, RValue_makeReal(loosen ? 0 : 1));
    int32_t slot = 2;
    if (loosen) {
        setSpellArray(ctx, cache.canact[0], row, slot, RValue_makeReal(1));
        setSpellArray(ctx, cache.actactor, row, slot, RValue_makeReal(2));
        queenActionText(ctx, cache.actname[0], row, slot, "Throw", "scr_monstersetup_slash_scr_monstersetup_gml_1540_0");
        setSpellArray(ctx, cache.actdesc[0], row, slot, RValue_makeString(" "));
        setSpellArray(ctx, cache.actcost[0], row, slot, RValue_makeReal(0));
        ++slot;
    }
    setSpellArray(ctx, cache.canact[0], row, slot, RValue_makeReal(1));
    setSpellArray(ctx, cache.actactor, row, slot, RValue_makeReal(2));
    queenActionText(ctx, cache.actname[0], row, slot, "RedBuster", "scr_monstersetup_slash_scr_monstersetup_gml_1552_0");
    queenActionText(ctx, cache.actdesc[0], row, slot, "Red#Damage", "scr_monstersetup_slash_scr_monstersetup_gml_1553_0");
    setSpellArray(ctx, cache.actcost[0], row, slot, RValue_makeReal(150));
    ++slot;
    setSpellArray(ctx, cache.canact[0], row, slot, RValue_makeReal(1));
    setSpellArray(ctx, cache.actactor, row, slot, RValue_makeReal(3));
    queenActionText(ctx, cache.actname[0], row, slot, "DualHeal", "scr_monstersetup_slash_scr_monstersetup_gml_1558_0");
    queenActionText(ctx, cache.actdesc[0], row, slot, "Heals#everyone", "scr_monstersetup_slash_scr_monstersetup_gml_1559_0");
    setSpellArray(ctx, cache.actcost[0], row, slot, RValue_makeReal(125));
    ++slot;
    for (; slot < 6; ++slot) {
        setSpellArray(ctx, cache.canact[0], row, slot, RValue_makeReal(0));
        if (!loosen) {
            setSpellArray(ctx, cache.actactor, row, slot, RValue_makeReal(0));
            setSpellArray(ctx, cache.actname[0], row, slot, RValue_makeString(""));
            setSpellArray(ctx, cache.actdesc[0], row, slot, RValue_makeString(""));
            setSpellArray(ctx, cache.actcost[0], row, slot, RValue_makeReal(0));
        }
    }
    return spellMenuSetup(ctx, outResult);
}

void NativeChapter2SpellInfo_register(VMContext* ctx) {
    cache.berdly = -1;
    for (uint32_t i = 0; i < ctx->dataWin->objt.count; ++i) {
        const GameObject* object = &ctx->dataWin->objt.objects[i];
        if (object->present && strcmp(object->name, "obj_berdlyb2_enemy") == 0) {
            cache.berdly = (int32_t)i;
            break;
        }
    }
    if (cache.berdly < 0) return;
#define SELF(name) cache.name = NativeScript_getSelfVarID(ctx, #name)
    SELF(cost);
    SELF(spelltarget);
    SELF(spellname);
    SELF(spellnameb);
    SELF(spelldescb);
    SELF(spelldesc);
    SELF(spellanim);
    SELF(spellusable);
    SELF(spelltext);
    SELF(usable);
    SELF(i);
    SELF(j);
    SELF(spellid);
#undef SELF
#define GLOBAL(name) cache.name = NativeScript_getGlobalVarID(ctx, #name)
    GLOBAL(lang);
    GLOBAL(charweapon);
    GLOBAL(chapter);
    GLOBAL(flag);
    GLOBAL(maxtension);
    GLOBAL(spell);
#undef GLOBAL
    cache.spellnameArray = NativeScript_getGlobalVarID(ctx, "spellname");
    cache.spellnamebArray = NativeScript_getGlobalVarID(ctx, "spellnameb");
    cache.spelldescbArray = NativeScript_getGlobalVarID(ctx, "spelldescb");
    cache.spelldescArray = NativeScript_getGlobalVarID(ctx, "spelldesc");
    cache.spellcostArray = NativeScript_getGlobalVarID(ctx, "spellcost");
    cache.spellusableArray = NativeScript_getGlobalVarID(ctx, "spellusable");
    cache.spelltargetArray = NativeScript_getGlobalVarID(ctx, "spelltarget");
    VM_registerNativeScript(ctx, "gml_Script_scr_spellinfo", spellInfo);
    if (NativeScript_canCall(ctx, &cache.spellInfoCall, "gml_Script_scr_spellinfo"))
        VM_registerNativeScript(ctx, "gml_Script_scr_spellinfo_all", spellInfoAll);
    cache.menuI = NativeScript_getSelfVarID(ctx, "__i");
    cache.menuJ = NativeScript_getSelfVarID(ctx, "__fj");
    cache.menuIndex = NativeScript_getSelfVarID(ctx, "__ib");
    cache.myself = NativeScript_getSelfVarID(ctx, "myself");
    cache.shieldhurt = NativeScript_getSelfVarID(ctx, "shieldhurt");
    cache.party = NativeScript_getGlobalVarID(ctx, "char");
#define GLOBAL(name) cache.name = NativeScript_getGlobalVarID(ctx, #name)
    GLOBAL(monster);
    GLOBAL(monstertype);
    GLOBAL(battleactcount);
    GLOBAL(battlespell);
    GLOBAL(battlespellcost);
    GLOBAL(battlespellname);
    GLOBAL(battlespelldesc);
    GLOBAL(battlespelltarget);
    GLOBAL(battlespellspecial);
    GLOBAL(actsimul);
    GLOBAL(actsimulsus);
    GLOBAL(actsimulral);
    GLOBAL(actactor);
#undef GLOBAL
    static const char* const suffixes[] = { "", "sus", "ral", "noe" };
    for (int32_t i = 0; i < 4; ++i) {
        char name[32];
        snprintf(name, sizeof(name), "canact%s", suffixes[i]);
        cache.canact[i] = NativeScript_getGlobalVarID(ctx, name);
        snprintf(name, sizeof(name), "actcost%s", suffixes[i]);
        cache.actcost[i] = NativeScript_getGlobalVarID(ctx, name);
        snprintf(name, sizeof(name), "actname%s", suffixes[i]);
        cache.actname[i] = NativeScript_getGlobalVarID(ctx, name);
        snprintf(name, sizeof(name), "actdesc%s", suffixes[i]);
        cache.actdesc[i] = NativeScript_getGlobalVarID(ctx, name);
    }
    if (!NativeScript_canCall(ctx, &cache.localize, "gml_Script_stringsetloc")) return;
    VM_registerNativeScript(ctx, "gml_Script_scr_spellmenu_setup", spellMenuSetup);
    cache.shield = -1;
    for (uint32_t i = 0; i < ctx->dataWin->objt.count; ++i) {
        const GameObject* object = &ctx->dataWin->objt.objects[i];
        if (object->present && strcmp(object->name, "obj_queenshield_enemy") == 0)
            cache.shield = (int32_t)i;
    }
    if (cache.shield >= 0)
        VM_registerNativeScript(ctx, "gml_Object_obj_queen_enemy_Other_11", queenOther11);
}
