#include "nativeScripts/native_runtime.h"

#include "gml_array.h"
#include "instance.h"
#include "random.h"
#include "renderer.h"
#include "runner.h"
#include "text_utils.h"
#include "vm_builtins.h"

#ifdef PLATFORM_3DS
#include "3ds/3ds_renderer.h"
#endif

#include <string.h>

#if defined(__clang__) || defined(_MSC_VER)
#pragma float_control(precise, on)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math", "fp-contract=off")
#endif

// theyre calling it the most ugly thing in the world but its actually just a writer object that draws text with effects and stuff
#define WRITER_SELF_VARS(X) \
    X(formatted) X(special) X(mystring) X(button1) X(button2) X(button3) X(automash_timer) \
    X(skipme) X(skippable) X(pos) X(length) X(halt) X(siner) X(writingx) X(writingy) \
    X(wx) X(wy) X(wxskip) X(hspace) X(vspace) X(mycolor) X(myfont) X(shake) X(textscale) \
    X(colorchange) X(xcolor) X(accept) X(n) X(mychar) X(nextchar) X(nextchar2) \
    X(dialoguer) X(f) X(charline) X(originalcharline) X(specfade) X(prevent_mash_buffer) \
    X(forcebutton1) X(miniface_drawn) X(reachedend) X(drawaster) X(jpspecial) X(jpused) X(__nextface) \
    X(preventcskip) X(rainbowtimer) X(disablebutton1) X(disablebutton2) X(pinkballoonid) X(fadeonend) \
    X(textalpha) X(textalphagain) X(runcheck) X(charline_bonus) X(rainbow) X(reachedend_sound_play) \
    X(faced) X(sound_played) X(susieflower) X(ralseiflower) X(sintimer) X(float_siner) X(auto_length) \
    X(side) X(flowery_float) X(flowery_aqua_float)

#define WRITER_GLOBAL_VARS(X) X(flag) X(input_held) X(lang) X(fe) X(fc) X(chapter) X(typer) X(voiceclipmode)

static struct {
#define DECLARE_ID(name) int32_t name;
    WRITER_SELF_VARS(DECLARE_ID)
    WRITER_GLOBAL_VARS(DECLARE_ID)
#undef DECLARE_ID
    int32_t battlecontrollerObject, faceObject, pinkEnemyObject, floweryEnemyObject, blconObject, blconLongSprite;
    NativeCallBinding button1Pressed, button2Held, button2Pressed, button3Pressed, button3Held, debug;
} cache;

enum {
    WRITER_GLYPH_CAPACITY = 256,
    WRITER_GLOW_PASSES = 9,
    WRITER_WHITE = 0xFFFFFF,
    WRITER_DARK_GRAY = 0x404040,
    WRITER_NAVY = 0x800000,
    WRITER_FONT_MAIN = 7,
};

typedef struct {
    uint32_t ink;
    bool tinted;
} WriterOutline;

static RendererGlyph writerGlyphs[WRITER_GLOW_PASSES * WRITER_GLYPH_CAPACITY];
static WriterOutline writerOutlines[WRITER_GLYPH_CAPACITY];

typedef struct {
    const char* bytes;
    uint16_t codepoint;
    uint8_t length;
} WriterChar;

typedef struct {
    GMLReal x, y, offsetX, offsetY;
    RValue halt, charline, xcolor;
    WriterChar current, command, argument;
    int32_t n, glyphCount, emotion, nextFace, portrait, skippable, musicFlag;
    uint32_t drawColor;
    bool accept, drewCharacter, colorChange, haltChanged, charlineChanged, xcolorChanged, reachedEnd, voiceChanged;
    char voiceclip[5];
} WriterFrame;

#define WRITER_GET(instance, name) Instance_getSelfVar((instance), cache.name)
#define WRITER_NUMBER(instance, name) RValue_toReal(WRITER_GET(instance, name))
#define WRITER_SET(instance, name, value) Instance_setSelfVar((instance), cache.name, RValue_makeReal((GMLReal)(value)))

static bool writerEqual(RValue value, GMLReal number, GMLReal epsilon) {
    return value.type != RVALUE_UNDEFINED &&
        NativeScript_compareReals(RValue_toReal(value), number, epsilon) == 0;
}

static bool writerCall(VMContext* ctx, NativeCallBinding* binding, const char* name, GMLReal epsilon) {
    RValue result = NativeScript_call(ctx, binding, name, nullptr, 0);
    bool value = writerEqual(result, 1, epsilon);
    RValue_free(&result);
    return value;
}

static bool writerTruthy(VMContext* ctx, NativeCallBinding* binding, const char* name) {
    RValue result = NativeScript_call(ctx, binding, name, nullptr, 0);
    bool value = RValue_toBool(result);
    RValue_free(&result);
    return value;
}

static WriterChar writerReadChar(const char* text, int32_t length, int32_t* offset) {
    int32_t start = *offset;
    WriterChar result = { .bytes = text + start };
    if (start < length) {
        result.codepoint = TextUtils_decodeUtf8(text, length, offset);
        result.length = (uint8_t)(*offset - start);
    }
    return result;
}

static void writerSaveChar(Instance* self, int32_t var, WriterChar character) {
    RValue previous = Instance_getSelfVar(self, var);
    if (previous.type == RVALUE_STRING && previous.string != nullptr &&
        strncmp(previous.string, character.bytes, character.length) == 0 &&
        previous.string[character.length] == '\0') return;

    char text[5];
    memcpy(text, character.bytes, character.length);
    text[character.length] = '\0';
    Instance_setSelfVar(self, var, RValue_makeString(text));
}

static int32_t writerPortrait(uint16_t ch) {
    switch (ch) {
        case '0': return 0;
        case 'S': return 1;
        case 'R': return 2;
        case 'N': return 3;
        case 'T': return 4;
        case 'L': return 5;
        case 's': return 6;
        case 'U': return 9;
        case 'A': return 10;
        case 'a': return 11;
        case 'B': return 12;
        case 'i': return 13;
        case 'J': return 14;
        case 'r': return 15;
        case 'k': return 16;
        case 'y': return 17;
        case 'u': return 18;
        case 'b': return 19;
        case 'K': return 20;
        case 'Q': return 21;
        case 'C': return 22;
        case 'F': return 23;
        case 'f': return 24;
        default: return -1;
    }
}

static bool writerSetColor(uint16_t ch, RValue defaultColor, RValue* color) {
    switch (ch) {
        case 'R': *color = RValue_makeReal(0x0000FF); return true;
        case 'B': *color = RValue_makeReal(0xFF0000); return true;
        case 'Y': *color = RValue_makeReal(0x00FFFF); return true;
        case 'G': *color = RValue_makeReal(0x00FF00); return true;
        case 'W': *color = RValue_makeReal(0xFFFFFF); return true;
        case 'X': *color = RValue_makeReal(0); return true;
        case 'P': *color = RValue_makeReal(0x800080); return true;
        case 'M': *color = RValue_makeReal(0x000080); return true;
        case 'S': *color = RValue_makeReal(0xFF80FF); return true;
        case 'V': *color = RValue_makeReal(0x80FF80); return true;
        case 'a': *color = RValue_makeReal(0xFFF984); return true;
        case 'y': *color = RValue_makeReal(0xA1F8FF); return true;
        case 'g': *color = RValue_makeReal(0xBCFFAE); return true;
        case 'o': *color = RValue_makeReal(0x87ACFF); return true;
        case 's': *color = RValue_makeReal(0xFCA8E2); return true;
        case 'p': *color = RValue_makeReal(0x908AFF); return true;
        case 'b': *color = RValue_makeReal(0xFFA786); return true;
        case '0': *color = defaultColor; return true;
        default: return false;
    }
}

static int32_t writerEnglishSpacing(uint16_t ch) {
    switch (ch) {
        case 'w': return 2;
        case 'm': return 3;
        case 'i': case 'l': return -2;
        case 's': case 'j': return -1;
        default: return 0;
    }
}

static GMLReal writerShake(Random* random, GMLReal shake) {
    return ((GMLReal)Random_nextUInt32(random) / (GMLReal)BS_RAND_MAX) * shake;
}

static void writerAppendGlow(WriterFrame* frame, uint16_t ch, uint32_t color) {
    static const int8_t offsets[WRITER_GLOW_PASSES][2] = {
        {0, 0}, {1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, -1}, {-1, 1}, {1, -1},
    };
    RendererGlyph* glyphs = &writerGlyphs[WRITER_GLOW_PASSES * frame->glyphCount++];
    for (int32_t i = 0; i < WRITER_GLOW_PASSES; ++i) {
        glyphs[i] = (RendererGlyph){ ch, (float)(frame->x + offsets[i][0]),
            (float)(frame->y + offsets[i][1]), color };
    }
}

static Instance* writerFirst(VMContext* ctx, int32_t object) {
    if (object < 0) return nullptr;
    Runner* runner = ctx->runner;
    int32_t base = Runner_pushInstancesOfObject(runner, object);
    int32_t end = (int32_t)arrlen(runner->instanceSnapshots);
    Instance* found = nullptr;
    for (int32_t i = base; i < end; i++) {
        if (runner->instanceSnapshots[i]->active) {
            found = runner->instanceSnapshots[i];
            break;
        }
    }
    Runner_popInstanceSnapshot(runner, base);
    return found;
}

static Instance* writerInstance(VMContext* ctx, RValue value) {
    if (value.type != RVALUE_REAL && value.type != RVALUE_INT32 && value.type != RVALUE_INT64) return nullptr;
    int32_t id = RValue_toInt32(value);
    if (id >= 0 && ctx->runner->dataWin->objt.count > (uint32_t)id) return writerFirst(ctx, id);
    Instance* inst = hmget(ctx->runner->instancesById, id);
    return inst != nullptr && inst->active ? inst : nullptr;
}

static bool writerFloweryOffset(VMContext* ctx, GMLReal epsilon, GMLReal* offsetY) {
    Instance* global = ctx->globalScopeInstance;
    *offsetY = 0;
    if (!writerEqual(WRITER_GET(global, chapter), 5, epsilon)) return true;
    Instance* flowery = writerFirst(ctx, cache.floweryEnemyObject);
    Instance* blcon = writerFirst(ctx, cache.blconObject);
    if (flowery == nullptr || blcon == nullptr) return true;
    RValue sprite = VMBuiltins_getVariable(ctx, blcon, BUILTIN_VAR_SPRITE_INDEX, "sprite_index", -1);
    bool longBubble = writerEqual(sprite, cache.blconLongSprite, epsilon);
    RValue_free(&sprite);
    if (longBubble && writerEqual(WRITER_GET(blcon, auto_length), 1, epsilon) && writerEqual(WRITER_GET(blcon, side), -1, epsilon)) {
        Instance* flower = writerInstance(ctx, WRITER_GET(flowery, susieflower));
        if (flower == nullptr) return false;
        *offsetY = GMLReal_sin(WRITER_NUMBER(flower, sintimer) * (GMLReal)0.1) * 6;
        if (writerEqual(WRITER_GET(global, typer), 74, epsilon)) {
            flower = writerInstance(ctx, WRITER_GET(flowery, ralseiflower));
            if (flower == nullptr) return false;
            *offsetY = GMLReal_sin(WRITER_NUMBER(flower, sintimer) * (GMLReal)0.1) * 6;
        }
    }
    if (writerEqual(WRITER_GET(blcon, flowery_float), 1, epsilon)) {
        *offsetY = GMLReal_sin(WRITER_NUMBER(flowery, float_siner) * (GMLReal)0.33) * 5;
    }
    if (writerEqual(WRITER_GET(blcon, flowery_aqua_float), 1, epsilon)) {
        *offsetY = GMLReal_sin(WRITER_NUMBER(flowery, float_siner) * (GMLReal)0.5) * 8;
    }
    return true;
}

static bool writerLayout(VMContext* ctx, const char* text, int32_t length, int32_t stop,
    int32_t font, RValue defaultColor, int32_t style, WriterFrame* frame, Random* random) {
    Instance* self = ctx->currentCallFrame->self;
    Instance* global = ctx->globalScopeInstance;
    GMLReal epsilon = ctx->runner->mathEpsilon;
    GMLReal writingX = frame->x;
    GMLReal hspace = WRITER_NUMBER(self, hspace);
    GMLReal vspace = WRITER_NUMBER(self, vspace);
    GMLReal shake = WRITER_NUMBER(self, shake);
    bool wxskip = writerEqual(WRITER_GET(self, wxskip), 1, epsilon);
    bool dialoguer = writerEqual(WRITER_GET(self, dialoguer), 1, epsilon);
    bool drawAsterisk = !writerEqual(WRITER_GET(self, drawaster), 0, epsilon);
    bool jpused = writerEqual(WRITER_GET(self, jpused), 1, epsilon);
    bool faced = writerEqual(WRITER_GET(self, faced), 0, epsilon);
    bool soundPlayed = writerEqual(WRITER_GET(self, sound_played), 0, epsilon);
    RValue lang = WRITER_GET(global, lang);
    bool japanese = lang.type == RVALUE_STRING && lang.string != nullptr && strcmp(lang.string, "ja") == 0;
    bool english = lang.type == RVALUE_STRING && lang.string != nullptr && strcmp(lang.string, "en") == 0;
    bool englishSpacing = font == WRITER_FONT_MAIN && english;

    int32_t offset = 0;
    uint16_t previous = 0;
    int32_t n = 1;
    for (; n < stop; ++n) {
        uint16_t before = previous;
        frame->current = writerReadChar(text, length, &offset);
        uint16_t ch = frame->current.codepoint;
        if (ch == 0xFFFD) return false;
        previous = ch;
        frame->accept = false;

        bool escaped = ch == '`';
        switch (ch) {
            case '`':
                frame->current = writerReadChar(text, length, &offset);
                ch = frame->current.codepoint;
                if (ch == 0xFFFD) return false;
                previous = ch;
                ++n;
                break;
            case '&': case '\n':
                frame->x = wxskip ? writingX + 58 : writingX;
                frame->y += vspace;
                continue;
            case '|':
                frame->x += hspace;
                continue;
            case '^':
                previous = writerReadChar(text, length, &offset).codepoint;
                if (previous == 0xFFFD) return false;
                ++n;
                continue;
            case '/':
                frame->halt = RValue_makeReal(text[offset] == '%' ? 2.0 : 1.0);
                frame->haltChanged = true;
                frame->reachedEnd = true;
                continue;
            case '%':
                if (before == '/') {
                    frame->halt = RValue_makeReal(2.0);
                    frame->haltChanged = true;
                }
                if (text[offset] == '%' || !writerEqual(frame->halt, 2, epsilon)) return false;
                continue;
            case '\\': {
                frame->command = writerReadChar(text, length, &offset);
                frame->argument = writerReadChar(text, length, &offset);
                uint16_t arg = frame->argument.codepoint;
                if (frame->command.codepoint == 0xFFFD || arg == 0xFFFD) return false;
                previous = arg;
                n += 2;
                switch (frame->command.codepoint) {
                    case 'E':
                        frame->nextFace = arg;
                        if (arg >= '0' && arg <= '9') frame->emotion = arg - '0';
                        else if (arg >= 'A' && arg <= 'Z') frame->emotion = arg - 'A' + 10;
                        else if (arg >= 'a' && arg <= 'z') frame->emotion = arg - 'a' + 36;
                        break;
                    case 'F': {
                        int32_t portrait = writerPortrait(arg);
                        if (portrait >= 0) frame->portrait = portrait;
                        RValue charline = frame->charlineChanged ? frame->charline : WRITER_GET(self, charline);
                        if (dialoguer) {
                            bool noPortrait = frame->portrait >= 0 ? frame->portrait == 0
                                : writerEqual(WRITER_GET(global, fc), 0, epsilon);
                            charline = noPortrait ? WRITER_GET(self, originalcharline) : RValue_makeReal(26.0);
                            frame->x = noPortrait ? self->x : self->x + (GMLReal)58 * WRITER_NUMBER(self, f);
                        }
                        frame->charline = RValue_makeReal(RValue_toReal(charline) + WRITER_NUMBER(self, charline_bonus));
                        frame->charlineChanged = true;
                        break;
                    }
                    case 'c':
                        if (arg == 'Z') return false;
                        frame->colorChange = true;
                        if (writerSetColor(arg, defaultColor, &frame->xcolor)) frame->xcolorChanged = true;
                        break;
                    case 's':
                        if (arg == '0' || arg == '1') frame->skippable = arg - '0';
                        break;
                    case 'M':
                        if (arg >= '0' && arg <= '9') frame->musicFlag = arg - '0';
                        break;
                    case 'v':
                        memcpy(frame->voiceclip, frame->argument.bytes, frame->argument.length);
                        frame->voiceclip[frame->argument.length] = '\0';
                        frame->voiceChanged = true;
                        break;
                    case 'f':
                        if (faced) return false;
                        break;
                    case 'S':
                        if (soundPlayed) return false;
                        break;
                    case '*': case 'T': case 'C': case 'V': case 'I': case 'm': case 'O':
                        return false;
                }
                continue;
            }
        }

        frame->accept = true;
        frame->drewCharacter = true;
        if (!drawAsterisk && ch == '*') {
            frame->current = (WriterChar){ .bytes = " ", .codepoint = ' ', .length = 1 };
            ch = ' ';
        } else if (ch == '#' && !escaped && before != '`') {
            frame->current = (WriterChar){ .bytes = "\n", .codepoint = '\n', .length = 1 };
            ch = '\n';
        }
        if (frame->colorChange) frame->drawColor = RValue_toColour(frame->xcolor);
        bool drawable = ch != 0 && ch != '\r' && ch != '\n';
        int32_t index = frame->glyphCount;
        uint32_t color = frame->drawColor;
        if (style == 1) {
            GMLReal shadowY = (frame->y + writerShake(random, shake)) + 1;
            GMLReal shadowX = (frame->x + writerShake(random, shake)) + 1;
            if (drawable) {
                bool tinted = color != WRITER_WHITE && color != 0;
                uint32_t ink = tinted ? RValue_toColour(frame->xcolor) : WRITER_NAVY;
                writerOutlines[index] = (WriterOutline){ink, tinted};
                writerGlyphs[2 * index] = (RendererGlyph){
                    ch, (float)shadowX, (float)shadowY, tinted ? ink : WRITER_DARK_GRAY,
                };
                index = 2 * index + 1;
                if (tinted) color = WRITER_WHITE;
            }
        }
        if (style == 2) {
            if (drawable) writerAppendGlow(frame, ch, color);
        } else {
            GMLReal y = frame->y + writerShake(random, shake);
            GMLReal x = frame->x + writerShake(random, shake);
            if (style == 0) {
                y += frame->offsetY;
                x += frame->offsetX;
            }
            if (drawable) {
                writerGlyphs[index] = (RendererGlyph){ch, (float)x, (float)y, color};
                ++frame->glyphCount;
            }
        }
        frame->x += hspace;
        if (japanese && (ch < 256 || (ch >= 65377 && ch <= 65439))) {
            frame->x -= hspace / (GMLReal)2;
        }
        if (english) {
            if (englishSpacing) frame->x += writerEnglishSpacing(ch);
            if (jpused) frame->x += 16;
        }
    }
    frame->n = n;
    return true;
}

static void writerDrawGlow(Renderer* renderer, int32_t count, GMLReal siner, GMLReal fade) {
    GMLReal wave = GMLReal_sin(siner / 14);
    float alpha[] = {
        (float)fade,
        (float)(((GMLReal)0.3 + wave * (GMLReal)0.1) * fade),
        (float)(((GMLReal)0.08 + wave * (GMLReal)0.04) * fade),
    };
#ifdef PLATFORM_3DS
    if (renderer->vtable->drawGlyphRun != nullptr && renderer->drawHalign == 0 && renderer->drawValign == 0) {
        C3D_drawGlyphGlowRun(renderer, writerGlyphs, count, alpha);
        return;
    }
#endif
    for (int32_t i = 0; i < count; ++i) {
        const RendererGlyph* glyph = &writerGlyphs[WRITER_GLOW_PASSES * i];
        char text[5];
        int32_t length = TextUtils_utf8EncodeCodepoint(glyph->character, text);
        text[length] = '\0';
        renderer->drawColor = glyph->color;
        for (int32_t pass = 0; pass < WRITER_GLOW_PASSES; ++pass) {
            renderer->drawAlpha = alpha[pass == 0 ? 0 : pass <= 4 ? 1 : 2];
            renderer->vtable->drawText(renderer, text, glyph[pass].x, glyph[pass].y, 1.0f, 1.0f, 0.0f, -1.0f);
        }
    }
}

static void writerDrawGlyphs(Renderer* renderer, int32_t count, float scale) {
    if (renderer->vtable->drawGlyphRun != nullptr && renderer->drawHalign == 0 && renderer->drawValign == 0) {
        if (count > 0) renderer->vtable->drawGlyphRun(renderer, writerGlyphs, count, scale, scale);
        return;
    }
    for (int32_t i = 0; i < count; ++i) {
        const RendererGlyph* glyph = &writerGlyphs[i];
        char text[5];
        int32_t length = TextUtils_utf8EncodeCodepoint(glyph->character, text);
        text[length] = '\0';
        renderer->drawColor = glyph->color;
        renderer->vtable->drawText(renderer, text, glyph->x, glyph->y, scale, scale, 0.0f, -1.0f);
    }
}

static void writerDrawOutlined(Renderer* renderer, int32_t count, float textAlpha) {
#ifdef PLATFORM_3DS
    if (renderer->vtable->drawGlyphRun != nullptr && renderer->drawHalign == 0 && renderer->drawValign == 0) {
        float alpha = renderer->drawAlpha;
        for (int32_t i = 0; i < count;) {
            const RendererGlyph* shadow = &writerGlyphs[2 * i];
            bool tinted = writerOutlines[i].tinted;
            if (!tinted && alpha == 1.0f && textAlpha == 1.0f) {
                int32_t end = i + 1;
                while (end < count && !writerOutlines[end].tinted) ++end;
                renderer->drawAlpha = 1.0f;
                renderer->vtable->drawGlyphRun(renderer, shadow, 2 * (end - i), 1.0f, 1.0f);
                i = end;
                continue;
            }
            renderer->drawAlpha = tinted ? 0.3f : textAlpha;
            renderer->vtable->drawGlyphRun(renderer, shadow, 1, 1.0f, 1.0f);
            renderer->drawAlpha = tinted ? 1.0f : alpha;
            if (tinted) C3D_drawGradientGlyph(renderer, shadow + 1, writerOutlines[i].ink);
            else renderer->vtable->drawGlyphRun(renderer, shadow + 1, 1, 1.0f, 1.0f);
            ++i;
        }
        renderer->drawAlpha = alpha;
        return;
    }
#endif
    for (int32_t i = 0; i < count; ++i) {
        const RendererGlyph* shadow = &writerGlyphs[2 * i];
        const RendererGlyph* glyph = shadow + 1;
        WriterOutline outline = writerOutlines[i];
        char text[5];
        int32_t length = TextUtils_utf8EncodeCodepoint(glyph->character, text);
        text[length] = '\0';
        renderer->vtable->drawTextColor(renderer, text, shadow->x, shadow->y, 1.0f, 1.0f, 0.0f,
            shadow->color, shadow->color, outline.ink, outline.ink, outline.tinted ? 0.3f : textAlpha, -1.0f);
        if (outline.tinted) {
            renderer->vtable->drawTextColor(renderer, text, glyph->x, glyph->y, 1.0f, 1.0f, 0.0f,
                glyph->color, glyph->color, outline.ink, outline.ink, 1.0f, -1.0f);
        } else {
            renderer->drawColor = glyph->color;
            renderer->vtable->drawText(renderer, text, glyph->x, glyph->y, 1.0f, 1.0f, 0.0f, -1.0f);
        }
    }
}

static bool writerDraw(VMContext* ctx, RValue* outResult) {
    Instance* self = ctx->currentCallFrame->self;
    Instance* global = ctx->globalScopeInstance;
    Runner* runner = ctx->runner;
    Renderer* renderer = runner->renderer;
    if (self == nullptr || renderer == nullptr || renderer->vtable->drawText == nullptr) return false;

    GMLReal epsilon = runner->mathEpsilon;
    if (NativeScript_compareReals(self->imageAlpha, 0, epsilon) == 0) {
        *outResult = RValue_makeUndefined();
        return true;
    }
    if (!writerEqual(WRITER_GET(self, formatted), 1, epsilon)) return false;
    if (writerEqual(WRITER_GET(self, jpspecial), 1, epsilon)) return false;
    if (!writerEqual(WRITER_GET(self, pinkballoonid), -1, epsilon)) return false;
    if (!writerEqual(WRITER_GET(self, fadeonend), 0, epsilon)) return false;
    if (RValue_toBool(WRITER_GET(self, reachedend_sound_play))) return false;
    if (writerFirst(ctx, cache.pinkEnemyObject) != nullptr) return false;
    RValue special = WRITER_GET(self, special);
    if (special.type != RVALUE_REAL && special.type != RVALUE_INT32) return false;
    GMLReal style = RValue_toReal(special);
    if (style != 0 && style != 1 && style != 2) return false;
    bool outlined = style == 1;
    if (outlined && renderer->vtable->drawTextColor == nullptr) return false;
    RValue source = WRITER_GET(self, mystring);
    if (source.type != RVALUE_STRING || source.string == nullptr) return false;

    GMLReal mashBuffer = WRITER_NUMBER(self, prevent_mash_buffer);
    bool inputAllowed = NativeScript_compareReals(mashBuffer, 0, epsilon) <= 0;
    bool button1 = writerCall(ctx, &cache.button1Pressed, "gml_Script_button1_p", epsilon) && inputAllowed;
    bool button2 = writerCall(ctx, &cache.button2Held, "gml_Script_button2_h", epsilon) && inputAllowed;
    int32_t automash = -1;
    RValue flag = WRITER_GET(global, flag);
    GMLArray* flags = flag.type == RVALUE_ARRAY ? flag.array : nullptr;
    bool debugSkip = writerEqual(GMLArray_get(flags, 10), 1, epsilon);
    if (!debugSkip) debugSkip = writerTruthy(ctx, &cache.debug, "gml_Script_scr_debug");
    if (debugSkip) {
        bool noskip = RValue_toBool(WRITER_GET(self, preventcskip));
        if (writerTruthy(ctx, &cache.button3Pressed, "gml_Script_button3_p")) noskip = false;
        if (!noskip && writerCall(ctx, &cache.button3Held, "gml_Script_button3_h", epsilon)) {
            mashBuffer = 3;
            automash = writerEqual(WRITER_GET(self, automash_timer), 0, epsilon) ? 1 : 0;
            if (automash == 0) button1 = true;
            if (automash == 1) button2 = true;
        }
    }
    if (RValue_toBool(WRITER_GET(self, disablebutton1))) button1 = false;
    if (RValue_toBool(WRITER_GET(self, disablebutton2))) button2 = false;
    if (RValue_toBool(WRITER_GET(self, forcebutton1))) button1 = true;
    mashBuffer -= 1;

    GMLReal textAlpha = WRITER_NUMBER(self, textalpha);
    GMLReal textAlphaGain = WRITER_NUMBER(self, textalphagain);
    bool textAlphaChanged = NativeScript_compareReals(textAlphaGain, 0, epsilon) != 0;
    if (textAlphaChanged) {
        textAlpha += textAlphaGain;
        if (0 > textAlpha) textAlpha = 0;
        if (textAlpha > 1) textAlpha = 1;
    }
    bool fadedText = NativeScript_compareReals(textAlpha, 1, epsilon) != 0;

    bool runcheck = RValue_toBool(WRITER_GET(self, runcheck));
    bool runcheckCleared = false;
    if (runcheck) {
        bool held = writerTruthy(ctx, &cache.button2Held, "gml_Script_button2_h");
        bool pressed = writerTruthy(ctx, &cache.button2Pressed, "gml_Script_button2_p");
        bool skipHeld = writerTruthy(ctx, &cache.button3Held, "gml_Script_button3_h");
        bool skipPressed = writerTruthy(ctx, &cache.button3Pressed, "gml_Script_button3_p");
        if ((!held && !pressed) || skipHeld || skipPressed) {
            runcheck = false;
            runcheckCleared = true;
        }
    }

    RValue halt = WRITER_GET(self, halt);
    GMLReal position = WRITER_NUMBER(self, pos);
    bool skip = writerEqual(WRITER_GET(self, skipme), 1, epsilon);
    if (writerEqual(halt, 0, epsilon) && button2 && writerEqual(WRITER_GET(self, skippable), 1, epsilon) && !runcheck) {
        RValue length = WRITER_GET(self, length);
        if (length.type != RVALUE_UNDEFINED &&
            NativeScript_compareReals(position, RValue_toReal(length), epsilon) < 0) skip = true;
    }
    const char* text = source.string;
    int32_t length = (int32_t)strlen(text);
    if (skip) position = (GMLReal)(TextUtils_utf8CodepointCount(text, length) + 1);
    if (!(position >= 0 && position <= WRITER_GLYPH_CAPACITY + 1)) return false;
    int32_t stop = (int32_t)position;
    if (NativeScript_compareReals((GMLReal)stop, position, epsilon) < 0) ++stop;

    bool battle = writerFirst(ctx, cache.battlecontrollerObject) != nullptr;
    bool battleFace = battle && writerFirst(ctx, cache.faceObject) != nullptr;

    int32_t font = RValue_toInt32(WRITER_GET(self, myfont));
    RValue defaultColor = WRITER_GET(self, mycolor);
    WriterFrame frame = {
        .x = WRITER_NUMBER(self, writingx), .y = WRITER_NUMBER(self, writingy),
        .halt = halt, .xcolor = WRITER_GET(self, xcolor), .emotion = -1,
        .nextFace = -1, .portrait = -1, .skippable = -1, .musicFlag = -1,
        .drawColor = RValue_toColour(defaultColor),
    };
    if (battle) {
        frame.charline = RValue_makeReal(battleFace ? 29.0 : 37.0);
        frame.charlineChanged = true;
    }
    if (style == 0 && !writerFloweryOffset(ctx, epsilon, &frame.offsetY)) return false;
    Random random = runner->random;
    if (!writerLayout(ctx, text, length, stop, font, defaultColor, (int32_t)style, &frame, &random)) return false;

    GMLReal siner = WRITER_NUMBER(self, siner);
    if (button1 && NativeScript_compareReals(siner, 0, epsilon) > 0 && !writerEqual(frame.halt, 0, epsilon)) return false;

    WRITER_SET(self, button1, button1);
    WRITER_SET(self, button2, button2);
    WRITER_SET(self, button3, 0);
    WRITER_SET(self, miniface_drawn, -1);
    WRITER_SET(self, prevent_mash_buffer, mashBuffer);
    if (automash >= 0) WRITER_SET(self, automash_timer, automash);
    Instance_setSelfVar(self, cache.rainbowtimer, RValue_makeReal(WRITER_NUMBER(self, rainbowtimer) + 1));
    if (textAlphaChanged) WRITER_SET(self, textalpha, textAlpha);
    if (runcheckCleared) Instance_setSelfVar(self, cache.runcheck, RValue_makeInt32(0));
    if (skip) {
        Instance_setSelfVar(self, cache.pos, RValue_makeReal(position));
        WRITER_SET(self, reachedend, 1);
        RValue off = RValue_makeReal(-1.0);
        VMBuiltins_setVariable(ctx, self, BUILTIN_VAR_ALARM, "alarm", off, 0);
        VMBuiltins_setVariable(ctx, self, BUILTIN_VAR_ALARM, "alarm", off, 1);
    }
    if (frame.current.bytes != nullptr) writerSaveChar(self, cache.mychar, frame.current);
    if (frame.command.bytes != nullptr) {
        writerSaveChar(self, cache.nextchar, frame.command);
        writerSaveChar(self, cache.nextchar2, frame.argument);
    }
    if (frame.emotion >= 0) WRITER_SET(global, fe, frame.emotion);
    if (frame.nextFace >= 0) WRITER_SET(self, __nextface, frame.nextFace);
    if (frame.portrait >= 0) WRITER_SET(global, fc, frame.portrait);
    if (frame.musicFlag >= 0) {
        RValue* flagSlot = IntRValueHashMap_getOrInsertUndefined(&global->selfVars, cache.flag);
        ctx->currentArrayOwner = &cache;
        VM_setArrayElement(ctx, flagSlot, 20, RValue_makeReal(frame.musicFlag));
    }
    if (frame.voiceChanged) Instance_setSelfVar(global, cache.voiceclipmode, RValue_makeString(frame.voiceclip));
    if (frame.skippable >= 0) WRITER_SET(self, skippable, frame.skippable);
    if (frame.haltChanged) Instance_setSelfVar(self, cache.halt, frame.halt);
    if (frame.reachedEnd) WRITER_SET(self, reachedend, 1);
    if (frame.charlineChanged) Instance_setSelfVar(self, cache.charline, frame.charline);
    if (frame.xcolorChanged) Instance_setSelfVar(self, cache.xcolor, frame.xcolor);
    WRITER_SET(self, colorchange, frame.colorChange);
    WRITER_SET(self, accept, frame.accept);
    WRITER_SET(self, wx, frame.x);
    WRITER_SET(self, wy, frame.y);
    WRITER_SET(self, n, frame.n);
    WRITER_SET(self, rainbow, 0);
    WRITER_SET(self, skipme, 0);
    WRITER_SET(self, siner, siner + 1);
    runner->random = random;

    renderer->drawFont = font;
    if (fadedText) renderer->drawAlpha = (float)textAlpha;
    if (outlined) {
        writerDrawOutlined(renderer, frame.glyphCount, (float)textAlpha);
    } else if (style == 2) {
        if (frame.drewCharacter) {
            writerDrawGlow(renderer, frame.glyphCount, siner, WRITER_NUMBER(self, specfade));
            renderer->drawAlpha = 1.0f;
        }
    } else {
        writerDrawGlyphs(renderer, frame.glyphCount, (float)WRITER_NUMBER(self, textscale));
    }
    renderer->drawColor = frame.drawColor;
    if (fadedText) renderer->drawAlpha = 1.0f;
    *outResult = RValue_makeUndefined();
    return true;
}

static int32_t writerFindObject(VMContext* ctx, const char* name) {
    for (uint32_t i = 0; i < ctx->dataWin->objt.count; ++i) {
        const GameObject* object = &ctx->dataWin->objt.objects[i];
        if (object->present && object->name != nullptr && strcmp(object->name, name) == 0) return (int32_t)i;
    }
    return -1;
}

void NativeChapter5WriterDraw_register(VMContext* ctx) {
    const char* title = ctx->dataWin->gen8.displayName;
    if (title == nullptr || strcmp(title, "DELTARUNE Chapter 5") != 0) return;

    cache.battlecontrollerObject = writerFindObject(ctx, "obj_battlecontroller");
    cache.faceObject = writerFindObject(ctx, "obj_face");
    cache.pinkEnemyObject = writerFindObject(ctx, "obj_pink_enemy");
    cache.floweryEnemyObject = writerFindObject(ctx, "obj_flowery_enemy");
    cache.blconObject = writerFindObject(ctx, "obj_battleblcon");
    cache.blconLongSprite = -1;
    for (uint32_t i = 0; i < ctx->dataWin->sprt.count; ++i) {
        const char* name = ctx->dataWin->sprt.sprites[i].name;
        if (name != nullptr && strcmp(name, "spr_battleblcon_long") == 0) cache.blconLongSprite = (int32_t)i;
    }
    if (cache.battlecontrollerObject < 0 || cache.faceObject < 0 || cache.blconLongSprite < 0) return;

    NativeCallBinding* bindings[] = {
        &cache.button1Pressed, &cache.button2Held, &cache.button2Pressed, &cache.button3Pressed, &cache.button3Held, &cache.debug,
    };
    const char* names[] = {
        "gml_Script_button1_p", "gml_Script_button2_h", "gml_Script_button2_p", "gml_Script_button3_p",
        "gml_Script_button3_h", "gml_Script_scr_debug",
    };
    for (size_t i = 0; i < sizeof(bindings) / sizeof(bindings[0]); i++) {
        *bindings[i] = (NativeCallBinding)NATIVE_CALL_BINDING_INIT;
        if (!NativeScript_canCall(ctx, bindings[i], names[i])) return;
    }
    if (!VM_registerNativeScript(ctx, "gml_Object_obj_writer_Draw_0", writerDraw)) return;

#define RESOLVE_SELF(name) cache.name = NativeScript_getSelfVarID(ctx, #name);
#define RESOLVE_GLOBAL(name) cache.name = VM_getOrAllocateVarID(ctx, #name);
    WRITER_SELF_VARS(RESOLVE_SELF)
    WRITER_GLOBAL_VARS(RESOLVE_GLOBAL)
#undef RESOLVE_GLOBAL
#undef RESOLVE_SELF
}
