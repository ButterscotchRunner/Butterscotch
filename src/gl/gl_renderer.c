#include "gl_renderer.h"
#include "matrix_math.h"
#include "text_utils.h"
#include "runner.h"
#include "file_system.h"

#if defined(__EMSCRIPTEN__) || defined(__ANDROID__) || defined(__SWITCH__)
#include <GLES3/gl3.h>
#elif PLATFORM_VITA
#include <vitaGL.h>
#include "vita_textures.h"
#elif defined(__SYMBIAN32__)
#include <gles2/gl2.h>
#include <gles2/gl2ext.h>
#include "vita_textures.h"
#else
#include <glad/glad.h>
#endif
#include <ctype.h>
#include "stdio_compat.h"
#include <stdlib.h>
#include "string_compat.h"
#include "math_compat.h"

#include "stb_image.h"
#include "stb_ds.h"
#include "utils.h"
#include "image_decoder.h"
#include "gl_common.h"
#include "gl_wrappers.h"
#include "default_font/default_font.h"
#include "vm_builtins.h"

// ===[ Constants ]===
#define MAX_QUADS 4096
#define VERTICES_PER_TRIANGLE 3
#define VERTICES_PER_QUAD 4
#define INDICES_PER_QUAD 6

#if !defined(__SYMBIAN32__)
#define MODERN_DESKTOP_D3D 1
#else
#define MODERN_DESKTOP_D3D 0
#endif

// ===[ Shader Sources ]===

static const char* baseVertexShader =
    "uniform mat4 uWorldViewProjection;\n"
    "uniform mat4 uWorldView;\n"
    "uniform vec2 uFogRange;\n"
    "uniform vec4 uFogColor;\n"
    "void main() {\n"
    "    gl_Position = uWorldViewProjection * vec4(aPos, 1.0);\n"
    // GML exposes Direct3D-style clip Z; OpenGL clips against [-w, w].
    "    gl_Position.z = 2.0 * gl_Position.z - gl_Position.w;\n"
    "    vTexCoord = aTexCoord;\n"
    "    vColor = aColor;\n"
    "    float depth = (uWorldView * vec4(aPos, 1.0)).z;\n"
    "    vFogFactor = (1.0 - (uFogRange.y - depth) * uFogRange.x) * uFogColor.a;\n"
    "}\n";

static const char* baseFragmentShader =
    "uniform sampler2D uTexture;\n"
    "uniform float uAlphaTestRef;\n"
    "uniform bool uAlphaTestEnabled;\n"
    "uniform vec4 uFogColor;\n"
    "uniform vec4 uTextureRect;\n"
    "uniform bool uLocalUV;\n"
    "void main() {\n"
    "    vec2 uv = uLocalUV ? uTextureRect.xy + fract(vTexCoord) * uTextureRect.zw : vTexCoord;\n"
    "    vec4 c = TEXTURE_2D(uTexture, uv) * vColor;\n"
    "    if (uAlphaTestEnabled) {\n"
    "        if (uAlphaTestRef >= c.a) discard;\n"
    "    }\n"
    "    c.rgb = mix(c.rgb, uFogColor.rgb, clamp(vFogFactor, 0.0, 1.0));\n"
    "    FRAG_COLOR = c;\n"
    "}\n";

// ===[ Runtime OpenGL extension checks ]===

static bool hasFBO() {
#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__) && !defined(__VITA__) && !defined(__SWITCH__) && !defined(__SYMBIAN32__)
    return glGenFramebuffers;
#else
    return true;
#endif
}

static bool hasVAO() {
#if defined(__SYMBIAN32__)
    return false;
#elif !defined(__EMSCRIPTEN__) && !defined(__ANDROID__) && !defined(__VITA__) && !defined(__SWITCH__)
    return glGenVertexArrays;
#else
    return true;
#endif
}

// ===[ Shader Compilation ]===

#ifdef PLATFORM_VITA
// replaces every instance of (thing *= blahblah) with (thing = thing * (blahblah).)
// vitaGL doesn't support the operator *= so...
// this assumes that every line ends with ; so its a bit finicky
char *fixShaderForVita(const char *src) {
    size_t src_len = strlen(src);
    size_t cap = src_len * 2 + 64;
    char *out = malloc(cap);
    size_t out_len = 0;
    if (!out) return NULL;

    #define ENSURE(n) do { \
    if (out_len + (size_t)(n) + 1 > cap) { \
        cap = (out_len + (size_t)(n) + 1) * 2; \
        char *tmp = realloc(out, cap); \
        if (!tmp) { free(out); return NULL; } \
            out = tmp; \
    } \
    } while (0)

    #define APPEND(s, n) do { ENSURE(n); memcpy(out + out_len, (s), (n)); out_len += (n); } while (0)
    #define APPEND_STR(s) APPEND((s), strlen(s))
    #define APPEND_CH(c) do { ENSURE(1); out[out_len++] = (char)(c); } while (0)

    size_t i = 0;
    while (i < src_len) {
        char c = src[i];
        if (c == '/' && i + 1 < src_len && src[i + 1] == '/') {
            size_t start = i;
            while (i < src_len && src[i] != '\n') i++;
            APPEND(src + start, i - start);
            continue;
        }

        if (c == '/' && i + 1 < src_len && src[i + 1] == '*') {
            size_t start = i;
            i += 2;
            while (i + 1 < src_len && !(src[i] == '*' && src[i + 1] == '/')) i++;
            i = (i + 1 < src_len) ? i + 2 : src_len;
            APPEND(src + start, i - start);
            continue;
        }

        if (isalpha((unsigned char)c) || c == '_') {
            size_t id_start = i;
            size_t j = i;

            while (j < src_len && (isalnum((unsigned char)src[j]) || src[j] == '_')) j++;

            size_t k = j;
            for (;;) {
                size_t save = k;
                while (k < src_len && isspace((unsigned char)src[k])) k++;

                if (k < src_len && src[k] == '.') {
                    size_t after_dot = k + 1;
                    while (after_dot < src_len && isspace((unsigned char)src[after_dot])) after_dot++;
                    if (after_dot < src_len && (isalpha((unsigned char)src[after_dot]) || src[after_dot] == '_')) {
                        k = after_dot;
                        while (k < src_len && (isalnum((unsigned char)src[k]) || src[k] == '_')) k++;
                        continue;
                    }
                    k = save;
                    break;
                } else if (k < src_len && src[k] == '[') {
                    int depth = 1;
                    size_t m = k + 1;
                    while (m < src_len && depth > 0) {
                        if (src[m] == '[') depth++;
                        else if (src[m] == ']') depth--;
                        m++;
                    }
                    if (depth == 0) { k = m; continue; }
                    k = save;
                    break;
                } else {
                    k = save;
                    break;
                }
            }

            size_t m = k;
            while (m < src_len && isspace((unsigned char)src[m])) m++;

            if (m + 1 < src_len && src[m] == '*' && src[m + 1] == '=' &&
                !(m + 2 < src_len && src[m + 2] == '=')) {

                size_t rhs_start = m + 2;
            size_t p = rhs_start;
            int depth = 0;
            while (p < src_len) {
                char rc = src[p];
                if (rc == '(' || rc == '[') depth++;
                else if (rc == ')' || rc == ']') depth--;
                else if (rc == ';' && depth == 0) break;
                p++;
            }

            if (p < src_len && src[p] == ';') {
                size_t rhs_end = p;
                while (rhs_end > rhs_start && isspace((unsigned char)src[rhs_end - 1])) rhs_end--;
                size_t rhs_s = rhs_start;
                while (rhs_s < rhs_end && isspace((unsigned char)src[rhs_s])) rhs_s++;

                APPEND(src + id_start, k - id_start);   /* lvalue */
                APPEND_STR(" = ");
                APPEND(src + id_start, k - id_start);   /* lvalue again */
                APPEND_STR(" * (");
                APPEND(src + rhs_s, rhs_end - rhs_s);   /* expr */
                APPEND_CH(')');
                APPEND_CH(';');

                i = p + 1;
                continue;
            }
                }
        }

        APPEND_CH(c);
        i++;
    }

    ENSURE(0);
    out[out_len] = '\0';
    return out;

    #undef ENSURE
    #undef APPEND
    #undef APPEND_STR
    #undef APPEND_CH
}
#endif

#if defined(__EMSCRIPTEN__)
static bool isGLES1Shader(const char* shaderSource) {
    return strstr(shaderSource, "#version 100") != nullptr || strstr(shaderSource, "#version ") == nullptr;
}

// See three.js' WebGLProgram.js
static char* convertVertexShaderToES3(const char* shaderSource) {
    size_t len = strlen(shaderSource) + 1024;
    char* out = safeMalloc(len);

    snprintf(
        out,
        len,
        "#version 300 es\n#define attribute in\n#define varying out\n#define texture2D texture\n%s",
        // Read up until the first line and skip it
        strchr(shaderSource, '\n') + 1
    );

    return out;
}

// See three.js' WebGLProgram.js
static char* convertFragmentShaderToES3(const char* shaderSource) {
    size_t len = strlen(shaderSource) + 1024;
    char* out = safeMalloc(len);

    snprintf(
        out,
        len,
        "#version 300 es\nprecision highp float;\n#define varying in\nlayout(location = 0) out highp vec4 pc_fragColor;\n#define gl_FragColor pc_fragColor\n#define gl_FragDepthEXT gl_FragDepth\n#define texture2D texture\n#define textureCube texture\n#define texture2DProj textureProj\n#define texture2DLodEXT textureLod\n#define texture2DProjLodEXT textureProjLod\n#define textureCubeLodEXT textureLod\n#define texture2DGradEXT textureGrad\n#define texture2DProjGradEXT textureProjGrad\n#define textureCubeGradEXT textureGrad\n%s",
        // Read up until the first line and skip it
        strchr(shaderSource, '\n') + 1
    );

    return out;
}
#endif

static GLuint compileShader(GLenum type, const char* source, bool* ok) {
    #ifdef PLATFORM_VITA
    const char* actualSource = fixShaderForVita(source);
    #else
    const char* actualSource = source;
    #endif
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &actualSource, nullptr);
    glCompileShader(shader);

    GLint success;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (!success) {
        char infoLog[512];
        glGetShaderInfoLog(shader, sizeof(infoLog), nullptr, infoLog);
        logError("GL: Shader compilation failed: %s\n", infoLog);
        *ok = false;
        return 0;
    }
    *ok = true;
    #ifdef PLATFORM_VITA
    free((char*)actualSource);
    #endif
    return shader;
}

static GLuint linkProgram(const char* name, uint32_t vertexAttributeCount, const char** vertexAttributes, GLuint vertShader, GLuint fragShader, bool *success2) {
    GLuint program = glCreateProgram();
    glAttachShader(program, vertShader);
    glAttachShader(program, fragShader);

    repeat(vertexAttributeCount, i) {
        glBindAttribLocation(program, i, vertexAttributes[i]);
    }

    glLinkProgram(program);

    GLint success;
    glGetProgramiv(program, GL_LINK_STATUS, &success);
    if (!success) {
        char infoLog[512];
        glGetProgramInfoLog(program, sizeof(infoLog), nullptr, infoLog);
        logError("GL: Shader %s linking failed: %s\n", name, infoLog);
        *success2 = false;
    } else {
        *success2 = true;
        logInfo("GL: Shader %s succesfully linked!\n", name);
    }
    return program;
}

static GLShaderUniform* getShaderUniform(GMLShader* shader, const char* name, GLenum type) {
    GLint location = glGetUniformLocation(shader->shaderId, name);
    if (location < 0) return NULL;

    GLShaderUniform* uniform = (GLShaderUniform*) safeCalloc(1, sizeof(GLShaderUniform));
    uniform->location = location;
    uniform->type = type;
    return uniform;
}

// ===[ Batch Flush ]===

static void flushBatch(GLRenderer* gl) {
    GLModernRenderer* modernGl = (GLModernRenderer*) gl;

    if (modernGl->batchCount == 0) return;

    if (gl->base.currentShader != -1) {
        GMLShader* shader = &modernGl->gmlShaders[gl->base.currentShader];

        GLShaderUniform* uniform = shader->gmBaseTexture;
        if (uniform != nullptr)
            glActiveTexture(GL_TEXTURE0 + uniform->samplerSlot);
        glBindTexture(GL_TEXTURE_2D, modernGl->currentTextureId);
    } else {
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, modernGl->currentTextureId);
        glUniform1i(modernGl->uLocalUV, modernGl->batchLocalUV);
        if (modernGl->batchLocalUV) glUniform4fv(modernGl->uTextureRect, 1, modernGl->batchUVRect);
    }

    int32_t indexCount = modernGl->batchCount * INDICES_PER_QUAD;

    glBindBuffer(GL_ARRAY_BUFFER, modernGl->vbo);
#ifdef PLATFORM_VITA
    int32_t totalVboSize = MAX_QUADS * VERTICES_PER_QUAD * sizeof(GlVertex);
    vglBufferData(GL_ARRAY_BUFFER, (void*)gl->vertexData);
    gl->vertexData = (GlVertex*)vglAllocFromScratch((size_t)totalVboSize);
    //glBufferData(GL_ARRAY_BUFFER, totalVboSize, (void*)gl->vertexData, GL_DYNAMIC_DRAW);
#else
    int32_t singleVertexCount = (modernGl->batchType == BATCHTYPE_QUAD) ? VERTICES_PER_QUAD : VERTICES_PER_TRIANGLE;
    int32_t vertexCount = modernGl->batchCount * singleVertexCount;
    glBufferData(GL_ARRAY_BUFFER, vertexCount * sizeof(GlVertex), gl->vertexData, GL_STREAM_DRAW);
#endif


#ifndef __SYMBIAN32__
    if (hasVAO()) {
        glBindVertexArray(modernGl->vao);
    } else
#endif
    {
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, modernGl->ebo);

        int32_t stride = sizeof(GlVertex);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (void*) offsetof(GlVertex, x));
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride, (void*) offsetof(GlVertex, r));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, (void*) offsetof(GlVertex, u));
        glEnableVertexAttribArray(2);
    }

    if (modernGl->batchType == BATCHTYPE_QUAD) {
        glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_SHORT, nullptr);
    } else if (modernGl->batchType == BATCHTYPE_TRIANGLE) {
        glDrawArrays(GL_TRIANGLES, 0, modernGl->batchCount * VERTICES_PER_TRIANGLE);
    }

    if (!hasVAO()) {
        glDisableVertexAttribArray(0);
        glDisableVertexAttribArray(1);
        glDisableVertexAttribArray(2);
    }

    modernGl->batchCount = 0;
    if (gl->base.currentShader == -1 && modernGl->batchLocalUV) glUniform1i(modernGl->uLocalUV, 0);
}

static void flushIfNeededAndSetActiveState(GLRenderer* gl, BatchType batchType, GLuint textureId) {
    GLModernRenderer* modernGl = (GLModernRenderer*) gl;
    
    if (modernGl->batchCount != 0) {
        // TODO: This should be changed down the road from MAX_QUADS to MAX_WHATEVER_BATCH_TYPE_ARE_WE_USING
        if (modernGl->batchType != batchType || modernGl->currentTextureId != textureId || modernGl->batchLocalUV || modernGl->batchCount == MAX_QUADS) {
            flushBatch(gl);
        }
    }

    modernGl->batchType = batchType;
    modernGl->currentTextureId = textureId;
    modernGl->batchLocalUV = false;
}

static bool glResolveTextureHandle(GLRenderer* gl, uint32_t texHandle, TexturePageItem** outTpag, GLuint* outTexId, int32_t* outTexW, int32_t* outTexH);

static GLenum primitiveTypeToGL(int32_t primitiveType) {
    switch (primitiveType) {
        case PRIMITIVE_POINTS:
            return GL_POINTS;
        case PRIMITIVE_LINES:
            return GL_LINES;
        case PRIMITIVE_LINE_STRIP:
            return GL_LINE_STRIP;
        case PRIMITIVE_TRIANGLES:
            return GL_TRIANGLES;
        case PRIMITIVE_TRIANGLE_STRIP:
            return GL_TRIANGLE_STRIP;
        case PRIMITIVE_TRIANGLE_FAN:
            return GL_TRIANGLE_FAN;
        default:
            return GL_TRIANGLES;
    }
}

static void glPrimitiveBegin(Renderer* renderer, int32_t primitiveType) {
    GLRenderer* gl = (GLRenderer*) renderer;
    ((GLModernRenderer*)gl)->primitiveLocalUV = false;
    GLCommon_primitiveBegin(&gl->currentPrimitive, primitiveType, gl->whiteTexture);
}

static bool glResolvePrimitiveTexture(GLRenderer* gl, int32_t texture, GLuint* textureId, float* rect) {
    if (texture <= 0)
        return false;

    TexturePageItem* tpag = nullptr;
    int32_t texW = 0;
    int32_t texH = 0;

    if (glResolveTextureHandle(
            gl, (uint32_t)texture,
            &tpag, textureId, &texW, &texH)) {

        if (tpag && texW > 0 && texH > 0) {
            rect[0] = (float)tpag->sourceX / texW;
            rect[1] = (float)tpag->sourceY / texH;
            rect[2] = (float)tpag->sourceWidth / texW;
            rect[3] = (float)tpag->sourceHeight / texH;
        }
        return *textureId != 0;
    }

    if (glIsTexture((GLuint)texture)) {
        *textureId = (GLuint)texture;
        return true;
    }

    return false;
}

static void glPrimitiveBeginTexture(
    Renderer* renderer,
    int32_t primitiveType,
    int32_t texture
) {
    GLRenderer* gl = (GLRenderer*)renderer;
    GLModernRenderer* modernGl = (GLModernRenderer*)gl;
    modernGl->primitiveLocalUV = renderer->legacyTextureCoordinates;
    modernGl->primitiveUVRect[0] = modernGl->primitiveUVRect[1] = 0;
    modernGl->primitiveUVRect[2] = modernGl->primitiveUVRect[3] = 1;
    GLuint texId = 0;
    glResolvePrimitiveTexture(gl, texture, &texId, modernGl->primitiveUVRect);
    GLCommon_primitiveBeginTexture(gl, primitiveType, texId);
}

static void glBatchPrimitiveTriangle(GLModernRenderer* modernGl, GLuint textureId, int a, int b, int c) {
    GLRenderer* gl = &modernGl->base;
    bool localUV = modernGl->primitiveLocalUV;
    if (modernGl->batchCount != 0 &&
        (modernGl->batchType != BATCHTYPE_TRIANGLE || modernGl->currentTextureId != textureId ||
         modernGl->batchLocalUV != localUV || modernGl->batchCount == MAX_QUADS ||
         (localUV && memcmp(modernGl->batchUVRect, modernGl->primitiveUVRect, sizeof(modernGl->batchUVRect)) != 0))) {
        flushBatch(gl);
    }
    modernGl->batchType = BATCHTYPE_TRIANGLE;
    modernGl->currentTextureId = textureId;
    modernGl->batchLocalUV = localUV;
    if (localUV) memcpy(modernGl->batchUVRect, modernGl->primitiveUVRect, sizeof(modernGl->batchUVRect));
    GlVertex* target = gl->vertexData + modernGl->batchCount * VERTICES_PER_TRIANGLE;
    target[0] = modernGl->primitiveVertices[a];
    target[1] = modernGl->primitiveVertices[b];
    target[2] = modernGl->primitiveVertices[c];
    modernGl->batchCount++;
}

static void glPrimitiveEnd(Renderer* renderer) {
    GLRenderer* gl = (GLRenderer*)renderer;
    GLModernRenderer* modernGl = (GLModernRenderer*)gl;

    GLenum mode;
    GLuint textureId;

    if (!GLCommon_primitivePrepare(
            &gl->currentPrimitive,
            gl->whiteTexture,
            &mode,
            &textureId))
        return;

    // Keep compatible geometry in the ordinary triangle batch. Separate
    // strips/fans are expanded with their original winding and vertex data.
    int32_t count = gl->currentPrimitive.vertexCount;
    if (renderer->currentShader == -1 && mode == GL_TRIANGLES) {
        for (int32_t i = 0; i + 2 < count; i += 3) glBatchPrimitiveTriangle(modernGl, textureId, i, i+1, i+2);
    } else if (renderer->currentShader == -1 && mode == GL_TRIANGLE_STRIP) {
        for (int32_t i = 0; i + 2 < count; i++) glBatchPrimitiveTriangle(modernGl, textureId, i+(i&1), i+1-(i&1), i+2);
    } else if (renderer->currentShader == -1 && mode == GL_TRIANGLE_FAN) {
        for (int32_t i = 1; i + 1 < count; i++) glBatchPrimitiveTriangle(modernGl, textureId, 0, i, i+1);
    } else {
        // Points, lines and custom shaders retain separate draw calls/topology.
        flushBatch(gl);

        GLShaderUniform* sampler = renderer->currentShader == -1 ? nullptr
            : modernGl->gmlShaders[renderer->currentShader].gmBaseTexture;
        glActiveTexture(sampler ? GL_TEXTURE0 + sampler->samplerSlot : GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, textureId);
        glBindBuffer(GL_ARRAY_BUFFER, modernGl->vbo);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(count * sizeof(GlVertex)), modernGl->primitiveVertices, GL_DYNAMIC_DRAW);

#ifndef __SYMBIAN32__
        if (hasVAO()) {
            glBindVertexArray(modernGl->vao);
        } else
#endif
        {
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, modernGl->ebo);
            int32_t stride = sizeof(GlVertex);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(GlVertex, x));
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride, (void*)offsetof(GlVertex, r));
            glEnableVertexAttribArray(1);
            glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(GlVertex, u));
            glEnableVertexAttribArray(2);
        }

        if (renderer->currentShader == -1 && modernGl->primitiveLocalUV) {
            glUniform4fv(modernGl->uTextureRect, 1, modernGl->primitiveUVRect);
            glUniform1i(modernGl->uLocalUV, 1);
        }
        glDrawArrays(mode, 0, count);
        if (renderer->currentShader == -1) glUniform1i(modernGl->uLocalUV, 0);

        if (!hasVAO()) {
            glDisableVertexAttribArray(0);
            glDisableVertexAttribArray(1);
            glDisableVertexAttribArray(2);
        }
    }

    gl->currentPrimitive.vertexCount = 0;
}

static void glDrawVertex(Renderer* renderer, float x, float y, float z, uint32_t color, float alpha, float u, float v) {
    GLRenderer* gl = (GLRenderer*) renderer;
    GLModernRenderer* modernGl = (GLModernRenderer*) gl;
    if (gl->currentPrimitive.vertexCount < 0) {
        gl->currentPrimitive.vertexCount = 0;
    }
    if ((size_t)gl->currentPrimitive.vertexCount >= modernGl->primitiveVertexCapacity) {
        modernGl->primitiveVertexCapacity = modernGl->primitiveVertexCapacity ? modernGl->primitiveVertexCapacity * 2 : 256;
        modernGl->primitiveVertices = (GlVertex*)safeRealloc(modernGl->primitiveVertices, modernGl->primitiveVertexCapacity * sizeof(GlVertex));
    }
    GlVertex* vertex = &modernGl->primitiveVertices[gl->currentPrimitive.vertexCount++];
    vertex->x = x; vertex->y = y; vertex->z = z;
    vertex->u = u; vertex->v = v;
    vertex->r = (uint8_t)BGR_R(color);
    vertex->g = (uint8_t)BGR_G(color);
    vertex->b = (uint8_t)BGR_B(color);
    vertex->a = floatToUnormByte(alpha);
}

// ===[ Vtable Implementations ]===

static bool compileProgram(GMLShader* gmlShader, const char* name, const char* vertexShaderSource, const char* fragmentShaderSource, uint32_t vertexAttributeCount, const char** vertexAttributes) {
    logInfo("GL: Compiling %s vertex shader\n", name);
    bool vertexShaderOK = false;
    bool fragmentShaderOK = false;

    char* convertedVertexShaderSource;
#if defined(__EMSCRIPTEN__)
    if (isGLES1Shader(vertexShaderSource)) {
        convertedVertexShaderSource = convertVertexShaderToES3(vertexShaderSource);
    } else {
        convertedVertexShaderSource = strdup(vertexShaderSource);
    }
#else
    convertedVertexShaderSource = strdup(vertexShaderSource);
#endif

    GLuint vertShaderT = compileShader(
        GL_VERTEX_SHADER,
        convertedVertexShaderSource,
        &vertexShaderOK
    );
    free(convertedVertexShaderSource);

    if (!vertexShaderOK) {
        logError("GL: Failed to compile %s vertex shader!\n", name);
        return false;
    }
    logInfo("GL: Compiling %s fragment shader\n", name);

    char* convertedFragmentShaderSource;
#if defined(__EMSCRIPTEN__)
    if (isGLES1Shader(fragmentShaderSource)) {
        convertedFragmentShaderSource = convertFragmentShaderToES3(fragmentShaderSource);
    } else {
        convertedFragmentShaderSource = strdup(fragmentShaderSource);
    }
#else
    convertedFragmentShaderSource = strdup(fragmentShaderSource);
#endif

    GLuint fragShaderT = compileShader(
        GL_FRAGMENT_SHADER,
        convertedFragmentShaderSource,
        &fragmentShaderOK
    );
    free(convertedFragmentShaderSource);

    if (!fragmentShaderOK) {
        logError("GL: Failed to compile %s fragment shader!\n", name);
        return false;
    }

    bool success;
    GLuint shaderId = linkProgram(name, vertexAttributeCount, vertexAttributes, vertShaderT, fragShaderT, &success);
    glDeleteShader(vertShaderT);
    glDeleteShader(fragShaderT);
    //Texture Set Stage BS has to be done bruh :(
    int32_t samplerIndex = 0;
    GLint uniformCount;
    glGetProgramiv(shaderId, GL_ACTIVE_UNIFORMS, &uniformCount);

    gmlShader->uniformCount = uniformCount;
    gmlShader->uniforms = (GLShaderUniform *)safeCalloc(uniformCount, sizeof(GLShaderUniform));

    // We can only get the length of a specific uniform in OpenGL 4.3+...
    GLint maxUniformNameLength = 0;
    glGetProgramiv(shaderId, GL_ACTIVE_UNIFORM_MAX_LENGTH, &maxUniformNameLength);

    repeat(uniformCount, b) {
        GLsizei length = 0;
        GLint size = 0;
        GLenum type = 0;

        char* uniformName = (char *)safeMalloc(maxUniformNameLength + 1);

        glGetActiveUniform(shaderId, b, maxUniformNameLength, &length, &size, &type, uniformName);

        gmlShader->uniforms[b].location = glGetUniformLocation(shaderId, uniformName);
        gmlShader->uniforms[b].name = uniformName;
        gmlShader->uniforms[b].type = type;

        if (type == GL_SAMPLER_2D) {
            glUseProgram(shaderId);
            glUniform1i(gmlShader->uniforms[b].location, samplerIndex);
            gmlShader->uniforms[b].samplerSlot = samplerIndex;
            samplerIndex += 1;
        }

        if (strcmp(uniformName, "gm_BaseTexture") == 0)
            gmlShader->gmBaseTexture = &gmlShader->uniforms[b];
#ifdef PLATFORM_VITA
        if (strcmp(uniformName, "gm_Matrices") == 0)
#else
        if (strcmp(uniformName, "gm_Matrices[0]") == 0)
#endif
            gmlShader->gmMatrices = &gmlShader->uniforms[b];
        if (strcmp(uniformName, "gm_FogColour") == 0)
            gmlShader->gmFogColour = &gmlShader->uniforms[b];
        if (strcmp(uniformName, "gm_AlphaTestEnabled") == 0)
            gmlShader->gmAlphaTestEnabled = &gmlShader->uniforms[b];
        if (strcmp(uniformName, "gm_AlphaRefValue") == 0)
            gmlShader->gmAlphaRefValue = &gmlShader->uniforms[b];
    }

    gmlShader->shaderId = shaderId;
    gmlShader->compiled = true;
    return true;
}

static void glInit(Renderer* renderer, DataWin* dataWin) {
    GLRenderer* gl = (GLRenderer*) renderer;
    GLModernRenderer *modernGl = (GLModernRenderer*) renderer;
    renderer->dataWin = dataWin;

    GLVer ver = GLCommon_getGLVersion();
    if (ver.major < 2) {
        logError("GL: The modern-gl renderer requires OpenGL 2.0 or newer\n");
        abort();
    }
    modernGl->isGL3 = (ver.major >= 3);
    modernGl->isGLES = ver.isGLES;

    GLCommon_init(renderer);

    if (!hasFBO()) {
        logError("GL: The modern-gl renderer requires FBO support\n");
        abort();
    }
    
    GMLShader* defaultShader = (GMLShader*)safeCalloc(1, sizeof(GMLShader));

    char vertSrc[1024];
    char fragSrc[1024];
    const char* vertHeader = "";
    const char* fragHeader = "";

#ifndef __SYMBIAN32__
    if (modernGl->isGL3) {
        if (modernGl->isGLES) {
            vertHeader = "#version 300 es\nprecision highp float;\n";
            fragHeader = "#version 300 es\nprecision highp float;\n";

            snprintf(
                vertSrc,
                sizeof(vertSrc),
                "%s"
                "layout(location = 0) in vec3 aPos;\nlayout(location = 1) in vec4 aColor;\nlayout(location = 2) in vec2 aTexCoord;\n"
                "out vec2 vTexCoord;\nout vec4 vColor;\nout float vFogFactor;\n%s",
                vertHeader,
                baseVertexShader
            );
        } else {
            vertHeader = "#version 130\n";
            fragHeader = "#version 130\n";

            snprintf(
                vertSrc,
                sizeof(vertSrc),
                "%s"
                "in vec3 aPos;\nin vec4 aColor;\nin vec2 aTexCoord;\n"
                "out vec2 vTexCoord;\nout vec4 vColor;\nout float vFogFactor;\n%s",
                vertHeader,
                baseVertexShader
            );
        }

        snprintf(
            fragSrc,
            sizeof(fragSrc),
            "%s"
            "in vec2 vTexCoord;\nin vec4 vColor;\nin float vFogFactor;\nout vec4 fragColor;\n"
            "#define TEXTURE_2D texture\n#define FRAG_COLOR fragColor\n%s",
            fragHeader,
            baseFragmentShader
        );
    } else
#endif
    {
        if (modernGl->isGLES) {
#ifdef __SYMBIAN32__
            vertHeader = "#version 100\nprecision mediump float;\n";
            fragHeader = "#version 100\nprecision mediump float;\n";
#else
            vertHeader = "#version 100\nprecision highp float;\n";
            fragHeader = "#version 100\nprecision highp float;\n";
#endif
        } else {
            vertHeader = "#version 110\n";
            fragHeader = "#version 110\n";
        }

        snprintf(
            vertSrc,
            sizeof(vertSrc),
            "%s"
            "attribute vec3 aPos;\nattribute vec4 aColor;\nattribute vec2 aTexCoord;\n"
            "varying vec2 vTexCoord;\nvarying vec4 vColor;\nvarying float vFogFactor;\n%s",
            vertHeader,
            baseVertexShader
        );

        snprintf(
            fragSrc,
            sizeof(fragSrc),
            "%s"
            "varying vec2 vTexCoord;\nvarying vec4 vColor;\nvarying float vFogFactor;\n"
            "#define TEXTURE_2D texture2D\n#define FRAG_COLOR gl_FragColor\n%s",
            fragHeader,
            baseFragmentShader
        );
    }

    const char* defaultAttributes[] = { "aPos", "aColor", "aTexCoord" };
    bool success = compileProgram(defaultShader, "default", vertSrc, fragSrc, 3, defaultAttributes);
    if (!success) {
        logError("GL: Failed to compile default shaders! Bailing...\n");
        abort();
    }

    modernGl->defaultShaderProgram = defaultShader;
    modernGl->uTextureRect = glGetUniformLocation(defaultShader->shaderId, "uTextureRect");
    modernGl->uLocalUV = glGetUniformLocation(defaultShader->shaderId, "uLocalUV");
#if MODERN_DESKTOP_D3D
    modernGl->depthWrite = true;
#endif

    modernGl->uWorldViewProjection = getShaderUniform(defaultShader, "uWorldViewProjection", GL_FLOAT_MAT4);
    modernGl->uWorldView           = getShaderUniform(defaultShader, "uWorldView",           GL_FLOAT_MAT4);
    modernGl->uFogRange            = getShaderUniform(defaultShader, "uFogRange",            GL_FLOAT_VEC2);
    modernGl->uFogColor            = getShaderUniform(defaultShader, "uFogColor",            GL_FLOAT_VEC4);
    modernGl->uAlphaTestRef        = getShaderUniform(defaultShader, "uAlphaTestRef",        GL_FLOAT);
    modernGl->uAlphaTestEnabled    = getShaderUniform(defaultShader, "uAlphaTestEnabled",    GL_BOOL);
    modernGl->uTexture             = getShaderUniform(defaultShader, "uTexture",             GL_SAMPLER_2D);

    modernGl->gmlShaders = (GMLShader *)safeCalloc(dataWin->shdr.count, sizeof(GMLShader));
    logInfo("GL: %u Shaders Found\n", dataWin->shdr.count);

    repeat(dataWin->shdr.count, i) {
        Shader* shdr = &dataWin->shdr.shaders[i];
        GMLShader* gmlShader = &modernGl->gmlShaders[i];

        if (!shdr->present) {
            modernGl->gmlShaderCount++;
            logWarn("GL: Skipping shader %d because it isn't present!\n", (int)i);
            continue;
        }

        logInfo("GL: Compiling %s\n", shdr->name);

        const char* vertexShaderSource = modernGl->isGLES ? shdr->glslES_Vertex : shdr->glsl_Vertex;
        const char* fragmentShaderSource = modernGl->isGLES ? shdr->glslES_Fragment : shdr->glsl_Fragment;

        char* patchedVertexSource = nullptr;
        char* patchedFragmentSource = nullptr;

        if (!modernGl->isGLES && ver.major == 2 && ver.minor == 0) { // super opengl 2.0 fuckery go go
            if (vertexShaderSource && strstr(vertexShaderSource, "#version 120")) {
                patchedVertexSource = safeStrdup(vertexShaderSource);
                char* loc = strstr(patchedVertexSource, "#version 120");
                if (loc) loc[10] = '1';
                vertexShaderSource = patchedVertexSource;
            }
            if (fragmentShaderSource && strstr(fragmentShaderSource, "#version 120")) {
                patchedFragmentSource = safeStrdup(fragmentShaderSource);
                char* loc = strstr(patchedFragmentSource, "#version 120");
                if (loc) loc[10] = '1';
                fragmentShaderSource = patchedFragmentSource;
            }
        }

        compileProgram(
            gmlShader,
            shdr->name,
            vertexShaderSource,
            fragmentShaderSource,
            shdr->vertexAttributeCount,
            shdr->vertexAttributes
        );

        if (patchedVertexSource) free(patchedVertexSource);
        if (patchedFragmentSource) free(patchedFragmentSource);

        modernGl->gmlShaderCount++;
    }
    modernGl->fogEnable = false;
    modernGl->fogColor = 0;
    modernGl->fogEnd = 1;
    glUseProgram(modernGl->defaultShaderProgram->shaderId);
    glUniform1f(modernGl->uAlphaTestRef->location, -1.0f);
    glUniform4f(modernGl->uFogColor->location, 0.0f, 0.0f, 0.0f, 0.0f);
    glUniform2f(modernGl->uFogRange->location, 1.0f, 1.0f);

    // Create VAO/VBO/EBO
#ifndef __SYMBIAN32__
    if (hasVAO()) {
        glGenVertexArrays(1, &modernGl->vao);
        glGenVertexArrays(1, &modernGl->vertexBufferVao);
        glBindVertexArray(modernGl->vao);
    }
#endif
    glGenBuffers(1, &modernGl->vbo);
    glGenBuffers(1, &modernGl->ebo);

    // VBO: sized for max quads
    glBindBuffer(GL_ARRAY_BUFFER, modernGl->vbo);
#ifndef PLATFORM_VITA // We don't really need to warm up the buffer since we have scratch memory on VitaGL...
    int32_t vboSize = MAX_QUADS * VERTICES_PER_QUAD * sizeof(GlVertex);
    glBufferData(GL_ARRAY_BUFFER, vboSize, nullptr, GL_DYNAMIC_DRAW);
#endif

    int32_t eboSize = MAX_QUADS * INDICES_PER_QUAD * sizeof(uint16_t);
    uint16_t* indices = (uint16_t*)safeMalloc(eboSize);
    for (int32_t i = 0; MAX_QUADS > i; i++) {
        uint16_t base = i * 4;
        indices[i*6+0] = base+0; indices[i*6+1] = base+1; indices[i*6+2] = base+2;
        indices[i*6+3] = base+2; indices[i*6+4] = base+3; indices[i*6+5] = base+0;
    }
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, modernGl->ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, eboSize, indices, GL_STATIC_DRAW);
    free(indices);

#ifndef __SYMBIAN32__
    if (hasVAO()) {
        // Vertex attributes: XYZ, normalized RGBA8, UV.
        int32_t stride = sizeof(GlVertex);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (void*) offsetof(GlVertex, x));
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride, (void*) offsetof(GlVertex, r));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, (void*) offsetof(GlVertex, u));
        glEnableVertexAttribArray(2);
        glBindVertexArray(0);
    }
#endif

    // Allocate CPU-side vertex buffer
#if PLATFORM_VITA
    gl->vertexData = (GlVertex *)vglAllocFromScratch(MAX_QUADS * VERTICES_PER_QUAD * sizeof(GlVertex));
#else
    gl->vertexData = (GlVertex *)safeMalloc(MAX_QUADS * VERTICES_PER_QUAD * sizeof(GlVertex));
#endif

    modernGl->batchCount = 0;
    modernGl->currentTextureId = 0;

    logInfo("GL: Renderer initialized (%u texture pages)\n", gl->textureCount);
}

static void glApplyCullWinding(Renderer* renderer) {
    GLModernRenderer* modernGl = (GLModernRenderer*)renderer;
    // The view is left-handed, and uploaded projections flip clip Y. A normal
    // perspective projection therefore makes outward-facing triangles CCW in
    // GL; the negative-height rectangle projection reverses that orientation.
    const float* projection = renderer->gmlMatrices[MATRIX_PROJECTION].m;
    float orientation = projection[0] * projection[5] - projection[1] * projection[4];
    GLenum frontFace = orientation >= 0 ? GL_CCW : GL_CW;
    if (modernGl->frontFace != frontFace) {
        glFrontFace(frontFace);
        modernGl->frontFace = frontFace;
    }
}

static void glGpuSetShader(Renderer* renderer, int32_t shaderIndex) {
    GLRenderer* gl = (GLRenderer*) renderer;
    GLModernRenderer* modernGl = (GLModernRenderer*) renderer;
    
    flushBatch(gl);
    GMLShader* gmlShader = &modernGl->gmlShaders[shaderIndex];

    glUseProgram(gmlShader->shaderId);
    glApplyCullWinding(renderer);
    //Gotta set those built-ins! they ain't gonna set themselves
    GLShaderUniform* gmMatricesUniform = gmlShader->gmMatrices;
    GLShaderUniform* gmFogColourUniform = gmlShader->gmFogColour;

    //Lights are for another time

    GLShaderUniform* gmAlphaTestEnabledUniform = gmlShader->gmAlphaTestEnabled;
    GLShaderUniform* gmAlphaRefValue = gmlShader->gmAlphaRefValue;

    Matrix4f flippedClip[MATRICES_MAX];
    memcpy(flippedClip, renderer->gmlMatrices, sizeof(flippedClip));

    Matrix4f_flipClipY(&flippedClip[MATRIX_PROJECTION]);
    Matrix4f_flipClipY(&flippedClip[MATRIX_WORLD_VIEW_PROJECTION]);

    if (gmMatricesUniform != nullptr) {
        glUniformMatrix4fv(gmMatricesUniform->location, 5, GL_FALSE, flippedClip[0].m);
    }
    if (gmFogColourUniform != nullptr) {
        glUniform1i(gmFogColourUniform->location, modernGl->fogColor);
    }
    if (gmAlphaTestEnabledUniform != nullptr) {
        glUniform1i(gmAlphaTestEnabledUniform->location, gl->alphaTestEnable);
    }
    if (gmAlphaRefValue != nullptr) {
        glUniform1f(gmAlphaRefValue->location, gl->alphaTestRef);
    }

    renderer->currentShader = shaderIndex;
}

static void glShaderSettingsRefresh(Renderer* renderer) {
    GLRenderer* gl = (GLRenderer*) renderer;
    GLModernRenderer* modernGl = (GLModernRenderer*) renderer;

    flushBatch(gl);
    glApplyCullWinding(renderer);
    if (renderer->currentShader != -1) {
        glGpuSetShader(renderer, (int32_t) renderer->currentShader);
    } else {
        float fogR = (float) BGR_R(modernGl->fogColor) / 255.0f;
        float fogG = (float) BGR_G(modernGl->fogColor) / 255.0f;
        float fogB = (float) BGR_B(modernGl->fogColor) / 255.0f;

        glUseProgram(modernGl->defaultShaderProgram->shaderId);

        Matrix4f flippedClip[MATRICES_MAX];
        memcpy(flippedClip, renderer->gmlMatrices, sizeof(flippedClip));
        //I was making the Legacy OpenGL renderer work with the projections, then I realized I think I only need to flip the Projection(s) and not the other ones
        Matrix4f_flipClipY(&flippedClip[MATRIX_PROJECTION]);
        Matrix4f_flipClipY(&flippedClip[MATRIX_WORLD_VIEW_PROJECTION]);

        glUniformMatrix4fv(modernGl->uWorldViewProjection->location, 1, GL_FALSE, flippedClip[MATRIX_WORLD_VIEW_PROJECTION].m);
        glUniformMatrix4fv(modernGl->uWorldView->location, 1, GL_FALSE, renderer->gmlMatrices[MATRIX_WORLD_VIEW].m);
        float range = modernGl->fogEnd - modernGl->fogStart;
        glUniform2f(modernGl->uFogRange->location, range == 0 ? 0 : 1.0f / range, modernGl->fogEnd);
        glUniform4f(modernGl->uFogColor->location, fogR, fogG, fogB, modernGl->fogEnable ? 1.0f : 0.0f);
        glUniform1f(modernGl->uAlphaTestRef->location, gl->alphaTestRef);
        glUniform1i(modernGl->uAlphaTestEnabled->location, gl->alphaTestEnable);
        glUniform1i(modernGl->uTexture->location, 1);
    }
}

// camera_apply: swap the active world->clip projection on the current target without touching its viewport.
static void glApplyProjection(Renderer* renderer, const Matrix4f* viewMatrix,const Matrix4f* projectionMatrix) {
    GLRenderer* gl = (GLRenderer*) renderer;

    // Flush first so pending quads draw under the projection they were issued with.
    flushBatch(gl);
    
    Renderer_applyProjection(renderer, viewMatrix, projectionMatrix);

    glShaderSettingsRefresh(renderer);
}

static void glGpuResetShader(Renderer* renderer) {
    GLRenderer* gl = (GLRenderer*) renderer;
    GLModernRenderer* modernGl = (GLModernRenderer*) renderer;

    flushBatch(gl);
    glUseProgram(modernGl->defaultShaderProgram->shaderId);
    renderer->currentShader = -1;
    glShaderSettingsRefresh(renderer);
}

static void freeShader(GMLShader* shader) {
    if (shader->compiled)
        glDeleteProgram(shader->shaderId);

    repeat(shader->uniformCount, i) {
        free(shader->uniforms[i].name);
    }
    free(shader->uniforms);
}

static void glDestroy(Renderer* renderer) {
    GLRenderer* gl = (GLRenderer*) renderer;
    GLModernRenderer* modernGl = (GLModernRenderer*) gl;

    repeat(modernGl->gmlShaderCount, i) {
        freeShader(&modernGl->gmlShaders[i]);
    }

    free(modernGl->gmlShaders);
    freeShader(modernGl->defaultShaderProgram);
    free(modernGl->defaultShaderProgram);
#ifndef __SYMBIAN32__
    if (hasVAO()) {
        glDeleteVertexArrays(1, &modernGl->vao);
        glDeleteVertexArrays(1, &modernGl->vertexBufferVao);
    }
#endif
    glDeleteBuffers(1, &modernGl->vbo);
    glDeleteBuffers(1, &modernGl->ebo);

    free(modernGl->uWorldViewProjection);
    free(modernGl->uFogColor);
    free(modernGl->uWorldView);
    free(modernGl->uFogRange);
    free(modernGl->uAlphaTestRef);
    free(modernGl->uAlphaTestEnabled);
    free(modernGl->uTexture);

#if MODERN_DESKTOP_D3D
    for (uint32_t i = 0; i < gl->surfaceCount; i++) {
        if (modernGl->surfaceDepth[i]) glDeleteRenderbuffers(1, &modernGl->surfaceDepth[i]);
    }
    free(modernGl->surfaceDepth);
#endif
    free(modernGl->primitiveVertices);
    GLCommon_destroy(renderer);
}

#if MODERN_DESKTOP_D3D
static void glSetDepthState(Renderer* renderer, bool test, bool write, bool cull) {
    GLModernRenderer* modernGl = (GLModernRenderer*)renderer;
    if (modernGl->depthTest == test && modernGl->depthWrite == write && modernGl->cull == cull) return;
    flushBatch((GLRenderer*)renderer);
    modernGl->depthTest = test;
    modernGl->depthWrite = write;
    modernGl->cull = cull;
    if (test) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(write ? GL_TRUE : GL_FALSE);
    if (cull) glEnable(GL_CULL_FACE); else glDisable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glApplyCullWinding(renderer);
}
#endif

static void glClearDepthBuffer(Renderer* renderer, float depth) {
#if MODERN_DESKTOP_D3D
    GLModernRenderer* modernGl = (GLModernRenderer*)renderer;
    flushBatch((GLRenderer*)renderer);
    glDepthMask(GL_TRUE);
#if defined(__EMSCRIPTEN__) || defined(__ANDROID__) || defined(__SWITCH__) || defined(__SYMBIAN32__)
    glClearDepthf(depth);
#else
    if (modernGl->isGLES) {
        glClearDepthf(depth);
    } else {
        glClearDepth(depth);
    }
#endif
    glClear(GL_DEPTH_BUFFER_BIT);
    glDepthMask(modernGl->depthWrite ? GL_TRUE : GL_FALSE);
#endif
}

static void glBeginFrame(Renderer* renderer, int32_t gameW, int32_t gameH, int32_t windowW, int32_t windowH) {
    GLRenderer* gl = (GLRenderer*) renderer;
    GLModernRenderer* modernGl = (GLModernRenderer*) gl;

    modernGl->batchCount = 0;
    modernGl->currentTextureId = 0;
    
    GLCommon_beginFrame(gl, gameW, gameH, windowW, windowH);
#if MODERN_DESKTOP_D3D
    GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    glDisable(GL_SCISSOR_TEST);
    glClearDepthBuffer(renderer, 1.0f);
    if (scissor) glEnable(GL_SCISSOR_TEST);
#endif
}

static void glBeginView(Renderer* renderer, MAYBE_UNUSED int32_t viewX, MAYBE_UNUSED int32_t viewY, MAYBE_UNUSED int32_t viewW, MAYBE_UNUSED int32_t viewH, int32_t portX, int32_t portY, int32_t portW, int32_t portH, MAYBE_UNUSED float viewAngle) {
    GLModernRenderer* modernGl = (GLModernRenderer*) renderer;
    modernGl->batchCount = 0;
    modernGl->currentTextureId = 0;

    GLCommon_beginView(renderer, portX, portY, portW, portH, GL_TEXTURE1);
    VMBuiltins_applyD3DDefaultView(renderer, viewX, viewY, viewW, viewH, viewAngle);
    glClearDepthBuffer(renderer, 1.0f);

#ifndef __SYMBIAN32__
    if (hasVAO()) glBindVertexArray(modernGl->vao);
#endif
}

static void glEndView(Renderer* renderer) {
    GLRenderer* gl = (GLRenderer*) renderer;
    flushBatch(gl);
    GLCommon_endView();
}

static void glBeginGUI(Renderer* renderer, int32_t guiW, int32_t guiH, int32_t portX, int32_t portY, int32_t portW, int32_t portH, int32_t targetSurfaceId) {
    GLModernRenderer* modernGl = (GLModernRenderer*) renderer;
#if MODERN_DESKTOP_D3D
    // surface_reset_target rebinds the GUI target through this same callback.
    // Save world state only on entry, not again while already inside the pass.
    if (!modernGl->guiActive) {
        modernGl->savedDepthTest = modernGl->depthTest;
        modernGl->savedDepthWrite = modernGl->depthWrite;
        modernGl->savedCull = modernGl->cull;
        modernGl->savedGUIWorld = renderer->gmlMatrices[MATRIX_WORLD];
        modernGl->guiActive = true;
    }
    glSetDepthState(renderer, false, false, false);
    Matrix4f identity;
    Matrix4f_identity(&identity);
    renderer->vtable->setMatrix(renderer, MATRIX_WORLD, identity);
#endif

    modernGl->batchCount = 0;
    modernGl->currentTextureId = 0;

    GLCommon_beginGUI(
        renderer, targetSurfaceId, modernGl->hostFramebuffer, GL_TEXTURE1, glApplyProjection,
        guiW, guiH, portX, portY, portW, portH
    );

#ifndef __SYMBIAN32__
    if (hasVAO()) glBindVertexArray(modernGl->vao);
#endif
}

static void glSetGuiProjection(Renderer* renderer, int32_t guiW, int32_t guiH, MAYBE_UNUSED int32_t portW, MAYBE_UNUSED int32_t portH, MAYBE_UNUSED bool renderingToUserSurface) {
    GLRenderer* gl = (GLRenderer*) renderer;
    flushBatch(gl);

    GLCommon_setGuiProjection(renderer, renderingToUserSurface, glApplyProjection, guiW, guiH);
}

static void glEndGUI(Renderer* renderer) {
    GLRenderer* gl = (GLRenderer*) renderer;
    flushBatch(gl);
    glDisable(GL_SCISSOR_TEST);
    GLModernRenderer* modernGl = (GLModernRenderer*)renderer;
#if MODERN_DESKTOP_D3D
    renderer->vtable->setMatrix(renderer, MATRIX_WORLD, modernGl->savedGUIWorld);
    glSetDepthState(renderer, modernGl->savedDepthTest, modernGl->savedDepthWrite, modernGl->savedCull);
#endif
    modernGl->guiActive = false;
}

static void glEndFrameInit(Renderer* renderer) {
    GLRenderer* gl = (GLRenderer*) renderer;
    GLModernRenderer* modernGl = (GLModernRenderer*) gl;

#ifndef __SYMBIAN32__
    if (hasVAO()) glBindVertexArray(0);
#endif

    if (renderer->runner->usingAppSurface && !renderer->runner->appSurfaceAutoDraw) {
        glBindFramebuffer(GL_FRAMEBUFFER, modernGl->hostFramebuffer);
        return;
    }
}

static void glEndFrameEnd(Renderer* renderer) {
    GLRenderer* gl = (GLRenderer*) renderer;
    GLModernRenderer* modernGl = (GLModernRenderer*) gl;

    if (renderer->runner->usingAppSurface && !renderer->runner->appSurfaceAutoDraw) {
        return;
    }
    int32_t appId = gl->base.runner->applicationSurfaceId;

#ifndef __SYMBIAN32__
    if (modernGl->isGL3) {
        GLCommon_beginLetterboxBlit(gl->surfaces[appId], modernGl->hostFramebuffer);
        GLCommon_endLetterboxBlit(gl->surfaceWidth[appId], gl->surfaceHeight[appId], gl->gameW, gl->gameH, gl->windowW, gl->windowH, modernGl->hostFramebuffer);
    } else
#endif
    {
        glBindFramebuffer(GL_FRAMEBUFFER, modernGl->hostFramebuffer);
        GLboolean scissorWasEnabled = glIsEnabled(GL_SCISSOR_TEST);
        if (scissorWasEnabled) glDisable(GL_SCISSOR_TEST);

        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        glViewport(0, 0, gl->windowW, gl->windowH);

        renderer->vtable->setGuiProjection(renderer, gl->windowW, gl->windowH, gl->windowW, gl->windowH, false);
        glDisable(GL_BLEND);

        int32_t sx, sy, ex, ey;
        GLCommon_computeLetterbox(gl->gameW, gl->gameH, gl->windowW, gl->windowH, &sx, &sy, &ex, &ey);
        float scaleX = (float)(ex - sx) / (float)gl->gameW;
        float scaleY = (float)(ey - sy) / (float)gl->gameH;

        renderer->vtable->drawSurface(renderer, appId, 0, 0, gl->gameW, gl->gameH, (float)sx, (float)sy, scaleX, scaleY, 0.0f, 0xFFFFFF, 1.0f);
        flushBatch(gl);

        glEnable(GL_BLEND);
        if (scissorWasEnabled) glEnable(GL_SCISSOR_TEST);
    }
}

static void glRendererFlush(Renderer* renderer) {
    flushBatch((GLRenderer*) renderer);
}

static void glClearScreen(Renderer* renderer, uint32_t color, float alpha) {
    GLRenderer* gl = (GLRenderer*) renderer;
    flushBatch(gl);

    float r = (float) BGR_R(color) / 255.0f;
    float g = (float) BGR_G(color) / 255.0f;
    float b = (float) BGR_B(color) / 255.0f;

    // GML draw_clear ignores the active scissor and clears the whole target. Disable scissor for the clear and restore it after.
    //No it doesn't?
    glClearColor(r, g, b, alpha);
    glClear(GL_COLOR_BUFFER_BIT);
    // HTML5 draw_clear/draw_clear_alpha also clear depth on the current target.
    glClearDepthBuffer(renderer, 1.0f);
}

#ifdef __SYMBIAN32__
static bool unloadOldestTexture(GLRenderer* gl, uint32_t currentPageId) {
    GLModernRenderer* modernGl = (GLModernRenderer*) gl;
    uint32_t res = UINT32_MAX;
    int min = INT32_MAX;
    
    for (uint32_t i = 0; i < gl->textureCount && i < gl->originalTexturePageCount; ++i) {
        if (i == currentPageId || !gl->textureLoaded[i] || gl->glTextures[i] == modernGl->currentTextureId)
            continue;
        
        int j = gl->textureLastUsed[i];
        if (j >= min) continue;
        
        min = j;
        res = i;
    }
    
    if (res == UINT32_MAX) return false;
    
    flushBatch(gl);
    GLRenderer_unloadTexture(gl, res);
    glFlush();
    return true;
}
#endif

// Lazily decodes and uploads a TXTR page on first access.
// Returns true if the texture is ready, false if it failed to decode.
bool GLRenderer_ensureTextureLoaded(GLRenderer* gl, uint32_t pageId) {
    if (gl->textureLoaded[pageId]) {
        if (gl->textureWidths[pageId] != 0) {
            gl->textureLastUsed[pageId] = gl->base.runner->frameCount;
            return true;
        }
        return false;
    }

    gl->textureLoaded[pageId] = true;
    gl->textureLastUsed[pageId] = gl->base.runner->frameCount;
    
#ifdef __SYMBIAN32__
	#define UNLOAD_THRESHOLD 1000
    if (gl->base.runner->frameCount > UNLOAD_THRESHOLD) {
		GLModernRenderer* modernGl = (GLModernRenderer*) gl;
		bool flushed = false;
		int threshold = gl->base.runner->frameCount - UNLOAD_THRESHOLD;
		
		for (uint32_t i = 0; i < gl->textureCount && i < gl->originalTexturePageCount; ++i) {
			if (i == pageId || !gl->textureLoaded[i] || gl->glTextures[i] == modernGl->currentTextureId)
				continue;
			if (gl->textureLastUsed[i] > threshold)
				continue;
			
			if (!flushed) {
				flushBatch(gl);
				flushed = true;
			}
			GLRenderer_unloadTexture(gl, i);
		}
    }
#endif

#if defined(PLATFORM_VITA) || defined(__SYMBIAN32__)
    if (VitaTextures_Active()) {
        glBindTexture(GL_TEXTURE_2D, gl->glTextures[pageId]);
        if (!VitaTextures_LoadPage(gl, pageId, &gl->textureWidths[pageId], &gl->textureHeights[pageId])) {
            logError("GL: Failed to load Vita TXTR page %u", pageId);
            return false;
        }
        // TODO: handle gl_out_of_memory case here?
        GLCommon_applyTexFilter(gl->base.texFilter);
        logInfo("GL: Loaded TXTR page %u (%dx%d)\n", pageId, gl->textureWidths[pageId], gl->textureHeights[pageId]);
        return true;
    }
#endif

    DataWin* dw = gl->base.dataWin;
    Texture* txtr = &dw->txtr.textures[pageId];

    DataWin_loadTxtrIfNeeded(dw, pageId);

    int w, h;
    bool gm2022_5 = DataWin_isVersionAtLeast(dw, 2022, 5, 0, 0);
    uint8_t* externalData = nullptr;
    int32_t externalSize = 0;
    if (txtr->externalPath != nullptr && gl->base.runner != nullptr)
        gl->base.runner->fileSystem->vtable->readFileBinary(gl->base.runner->fileSystem,
            txtr->externalPath, &externalData, &externalSize);
    uint8_t* pixels = ImageDecoder_decodeToRgba(externalData ? externalData : txtr->blobData,
        externalData ? (size_t)externalSize : (size_t)txtr->blobSize, gm2022_5, &w, &h);
    free(externalData);
    if (pixels == nullptr) {
        logWarn("GL: Failed to decode TXTR page %u\n", pageId);
        return false;
    }
    if (!txtr->mapped) {
        free(txtr->blobData);
        txtr->blobData = nullptr;
    } else if (txtr->blobData && txtr->blobSize) {
        dropMappedRange(txtr->blobData, 0, txtr->blobSize);
    }

    gl->textureWidths[pageId] = w;
    gl->textureHeights[pageId] = h;

    if (gl->glTextures[pageId] == 0) {
        glGenTextures(1, &gl->glTextures[pageId]);
    }
    glBindTexture(GL_TEXTURE_2D, gl->glTextures[pageId]); 

#ifdef __SYMBIAN32__
    if (gl->textureFormat == GL_RGBA4) {
        uint16_t* rgba4444 = (uint16_t*)pixels;
        int n = w * h;
        for (int i = 0; i < n; i++) {
            rgba4444[i] = (((uint16_t)pixels[i * 4] >> 4) << 12) |
                          (((uint16_t)pixels[i * 4 + 1] >> 4) << 8) |
                          (((uint16_t)pixels[i * 4 + 2] >> 4) << 4) |
                          ((uint16_t)pixels[i * 4 + 3] >> 4);
        }
    }
    
    while (true) {
        while (glGetError() != GL_NO_ERROR);
        
        if (gl->textureFormat == GL_RGBA4) {
            GLint previousUnpackAlignment = 4;
            glGetIntegerv(GL_UNPACK_ALIGNMENT, &previousUnpackAlignment);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 2);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_SHORT_4_4_4_4, pixels);
            glPixelStorei(GL_UNPACK_ALIGNMENT, previousUnpackAlignment);
        } else {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        }
        
        if (glGetError() != GL_OUT_OF_MEMORY) break;
        logWarn("GL: Failed to upload TXTR page %u (%dx%d), retrying\n",
            pageId, gl->textureWidths[pageId], gl->textureHeights[pageId]);
        
        if (!unloadOldestTexture(gl, pageId)) {
            logError("GL: Failed to free VRAM, aborting texture upload\n");
            free(pixels);
            return false;
        }
        
        glBindTexture(GL_TEXTURE_2D, gl->glTextures[pageId]);
    }
#else
    glTexImage2D(GL_TEXTURE_2D, 0, gl->textureFormat, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
#endif

    free(pixels);

    bool isPOT = (w & (w - 1)) == 0 && (h & (h - 1)) == 0;
    GLint wrapMode = isPOT ? GL_REPEAT : GL_CLAMP_TO_EDGE;

    GLCommon_applyTexFilter(gl->base.texFilter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrapMode);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrapMode);

    logInfo("GL: Loaded TXTR page %u (%dx%d)\n", pageId, gl->textureWidths[pageId], gl->textureHeights[pageId]);
    return true;
}

void GLRenderer_unloadTexture(GLRenderer* gl, uint32_t pageId) {
    if (!gl->textureLoaded[pageId]) return;
    
    if (gl->glTextures[pageId] != 0) {
        glDeleteTextures(1, &gl->glTextures[pageId]);
        gl->glTextures[pageId] = 0;
    }
    
    gl->textureLoaded[pageId] = false;
    gl->textureWidths[pageId] = 0;
    gl->textureHeights[pageId] = 0;
    
    logInfo("GL: Unloaded TXTR page %u\n", pageId);
}

// Resolves a TPAG index to a loaded GL texture. Returns false if drawing should be skipped.
static bool resolveSpriteTexture(GLRenderer* gl, int32_t tpagIndex, TexturePageItem** outTpag, GLuint* outTexId, int32_t* outTexW, int32_t* outTexH) {
    DataWin* dw = gl->base.dataWin;
    if (0 > tpagIndex || dw->tpag.count <= (uint32_t) tpagIndex) return false;
    TexturePageItem* tpag = &dw->tpag.items[tpagIndex];
    int16_t pageId = tpag->texturePageId;
    if (0 > pageId || gl->textureCount <= (uint32_t) pageId) return false;
    if (!GLRenderer_ensureTextureLoaded(gl, (uint32_t) pageId)) return false;
    *outTpag = tpag;
    *outTexId = gl->glTextures[pageId];
    *outTexW = gl->textureWidths[pageId];
    *outTexH = gl->textureHeights[pageId];
    return true;
}

// Emits a single textured quad into the batch given 4 final screen-space corners (TL, TR, BR, BL), 4 UVs forming a rect (u0,v0)-(u1,v1), and a flat color/alpha.
// Handles texture rebinding and batch flushing.
static void emitTexturedQuad(
    GLRenderer* gl, GLuint texId,
    float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3,
    float u0, float v0, float u1, float v1,
    uint8_t r0, uint8_t g0, uint8_t b0,
    uint8_t r1, uint8_t g1, uint8_t b1,
    uint8_t r2, uint8_t g2, uint8_t b2,
    uint8_t r3, uint8_t g3, uint8_t b3,
    float alpha
) {
    GLModernRenderer* modernGl = (GLModernRenderer*) gl;

    flushIfNeededAndSetActiveState(gl, BATCHTYPE_QUAD, texId);

    GlVertex* verts = gl->vertexData + modernGl->batchCount * VERTICES_PER_QUAD;
    uint8_t ca = floatToUnormByte(alpha);

    verts[0].x = x0; verts[0].y = y0; verts[0].u = u0; verts[0].v = v0; verts[0].r = r0; verts[0].g = g0; verts[0].b = b0; verts[0].a = ca;
    for (int i = 0; i < 4; i++) verts[i].z = gl->base.drawDepth;
    verts[1].x = x1; verts[1].y = y1; verts[1].u = u1; verts[1].v = v0; verts[1].r = r1; verts[1].g = g1; verts[1].b = b1; verts[1].a = ca;
    verts[2].x = x2; verts[2].y = y2; verts[2].u = u1; verts[2].v = v1; verts[2].r = r2; verts[2].g = g2; verts[2].b = b2; verts[2].a = ca;
    verts[3].x = x3; verts[3].y = y3; verts[3].u = u0; verts[3].v = v1; verts[3].r = r3; verts[3].g = g3; verts[3].b = b3; verts[3].a = ca;

    modernGl->batchCount++;
}

static void drawMultiColoredTextureWithTransform(
    GLRenderer* renderer, GLuint textureId, Matrix4f transform,
    float localX0, float localY0, float localX1, float localY1,
    float u0, float v0, float u1, float v1,
    uint8_t r0, uint8_t g0, uint8_t b0,
    uint8_t r1, uint8_t g1, uint8_t b1,
    uint8_t r2, uint8_t g2, uint8_t b2,
    uint8_t r3, uint8_t g3, uint8_t b3,
    float alpha
) {
    float x0, y0, x1, y1, x2, y2, x3, y3;
    Matrix4f_transformPoint(&transform, localX0, localY0, &x0, &y0);
    Matrix4f_transformPoint(&transform, localX1, localY0, &x1, &y1);
    Matrix4f_transformPoint(&transform, localX1, localY1, &x2, &y2);
    Matrix4f_transformPoint(&transform, localX0, localY1, &x3, &y3);

    emitTexturedQuad(
        renderer, textureId,
        x0, y0, x1, y1, x2, y2, x3, y3,
        u0, v0, u1, v1,
        r0, g0, b0,
        r1, g1, b1,
        r2, g2, b2,
        r3, g3, b3,
        alpha
    );
}

static void drawTextureWithTransform(
    GLRenderer* renderer, GLuint textureId, Matrix4f transform,
    float localX0, float localY0, float localX1, float localY1,
    float u0, float v0, float u1, float v1,
    uint32_t color, float alpha
) {
    uint8_t r = (uint8_t) BGR_R(color);
    uint8_t g = (uint8_t) BGR_G(color);
    uint8_t b = (uint8_t) BGR_B(color);

    drawMultiColoredTextureWithTransform(
        renderer, textureId, transform,
        localX0, localY0, localX1, localY1,
        u0, v0, u1, v1,
        r, g, b,
        r, g, b,
        r, g, b,
        r, g, b,
        alpha
    );
}

static void drawTexture(
    GLRenderer* renderer,
    GLuint textureId,
    float x,
    float y,
    // Locals = the coordinate in relation to the sprite "frame" itself, includes originX/originY and trimmed transparency
    float localX0,
    float localY0,
    float localX1,
    float localY1,
    float u0,
    float v0,
    float u1,
    float v1,
    float xscale,
    float yscale,
    float angleDeg,
    uint32_t color,
    float alpha
) {
    if (angleDeg == 0.0f) {
        uint8_t r = (uint8_t) BGR_R(color);
        uint8_t g = (uint8_t) BGR_G(color);
        uint8_t b = (uint8_t) BGR_B(color);
        float x0 = x + localX0 * xscale;
        float y0 = y + localY0 * yscale;
        float x1 = x + localX1 * xscale;
        float y1 = y + localY1 * yscale;

        emitTexturedQuad(renderer, textureId, x0, y0, x1, y0, x1, y1, x0, y1,
            u0, v0, u1, v1, r, g, b, r, g, b, r, g, b, r, g, b, alpha);
        return;
    }
    
    // Build 2D transform: T(x,y) * R(-angleDeg) * S(xscale, yscale)
    // GML rotation is counter-clockwise, OpenGL rotation is counter-clockwise, but
    // since we have Y-down, we negate the angle to get the correct visual rotation
    float angleRad = -angleDeg * ((float) M_PI / 180.0f);
    Matrix4f transform;
    Matrix4f_setTransform2D(&transform, x, y, xscale, yscale, angleRad);

    drawTextureWithTransform(
        renderer,
        textureId,
        transform,
        localX0,
        localY0,
        localX1,
        localY1,
        u0,
        v0,
        u1,
        v1,
        color,
        alpha
    );
}

static void glDrawSprite(Renderer* renderer, int32_t tpagIndex, float x, float y, float originX, float originY, float xscale, float yscale, float angleDeg, uint32_t color, float alpha) {
    GLRenderer* gl = (GLRenderer*) renderer;
    TexturePageItem* tpag;
    GLuint texId;
    int32_t texW, texH;
    if (!resolveSpriteTexture(gl, tpagIndex, &tpag, &texId, &texW, &texH)) return;

    // Compute normalized UVs from TPAG source rect
    float u0 = (float) tpag->sourceX / (float) texW;
    float v0 = (float) tpag->sourceY / (float) texH;
    float u1 = (float) (tpag->sourceX + tpag->sourceWidth) / (float) texW;
    float v1 = (float) (tpag->sourceY + tpag->sourceHeight) / (float) texH;

    // Use targetWidth/Height (draw size in bounding rect), not sourceWidth/Height (texture sample size).
    // They differ when the texture was auto-downscaled by GMS to fit a texture page.
    float localX0 = (float) tpag->targetX - originX;
    float localY0 = (float) tpag->targetY - originY;
    float localX1 = localX0 + (float) tpag->targetWidth;
    float localY1 = localY0 + (float) tpag->targetHeight;

    drawTexture(
        gl,
        texId,
        x,
        y,
        localX0,
        localY0,
        localX1,
        localY1,
        u0,
        v0,
        u1,
        v1,
        xscale,
        yscale,
        angleDeg,
        color,
        alpha
    );
}

static void drawTiled(
    GLRenderer* gl,
    GLuint texId,
    float gridX,
    float gridY,
    float tileW,
    float tileH,
    bool tileX,
    bool tileY,
    float roomW,
    float roomH,
    float quadOffsetX0,
    float quadW,
    float quadOffsetY0,
    float quadH,
    float u0,
    float v0,
    float u1,
    float v1,
    uint32_t color,
    float alpha
) {
    if (0 >= tileW || 0 >= tileH) return;

    float startX, endX, startY, endY;
    if (tileX) {
        startX = fmodf(gridX, tileW);
        if (startX > 0) startX -= tileW;
        endX = roomW;
    } else {
        startX = gridX;
        endX = startX + tileW;
    }
    if (tileY) {
        startY = fmodf(gridY, tileH);
        if (startY > 0) startY -= tileH;
        endY = roomH;
    } else {
        startY = gridY;
        endY = startY + tileH;
    }

    // Optimization for 2D affine projects: Clip the tiled extent to the world-space AABB of what the active projection can see.
    const Matrix4f* projection = &gl->base.gmlMatrices[MATRIX_WORLD_VIEW_PROJECTION];
    Matrix4f invProjection;
    if (Matrix4f_isAffine2D(projection) && Matrix4f_inverse(&invProjection, projection)) {
        // The borders of the screen
        static const float ndcCorners[4][2] = {{-1.0f, -1.0f}, {1.0f, -1.0f}, {-1.0f, 1.0f}, {1.0f, 1.0f}};
        float visMinX = 0.0f, visMinY = 0.0f, visMaxX = 0.0f, visMaxY = 0.0f;
        // For each point, get the borders of it in world-space.
        repeat(4, i) {
            float wx, wy;
            Matrix4f_transformPoint(&invProjection, ndcCorners[i][0], ndcCorners[i][1], &wx, &wy);
            if (i == 0 || wx < visMinX) visMinX = wx;
            if (i == 0 || wx > visMaxX) visMaxX = wx;
            if (i == 0 || wy < visMinY) visMinY = wy;
            if (i == 0 || wy > visMaxY) visMaxY = wy;
        }
        if (tileX) {
            // Snap start forward by whole tiles so the tile containing visMinX is kept
            if (visMinX > startX) startX += floorf((visMinX - startX) / tileW) * tileW;
            if (visMaxX < endX) endX = visMaxX;
        }
        if (tileY) {
            if (visMinY > startY) startY += floorf((visMinY - startY) / tileH) * tileH;
            if (visMaxY < endY) endY = visMaxY;
        }
    }
    if (startX >= endX || startY >= endY) return;

    uint8_t r = (uint8_t) BGR_R(color), g = (uint8_t) BGR_G(color), b = (uint8_t) BGR_B(color);

    // Integer tile counts avoid FP-comparison drift; the inner break handles overshoot at the boundary
    int32_t tilesX = (int32_t) ((endX - startX) / tileW) + 1;
    int32_t tilesY = (int32_t) ((endY - startY) / tileH) + 1;
    if (0 >= tilesX || 0 >= tilesY) return;

    repeat(tilesY, iy) {
        float dy = startY + (float) iy * tileH;
        if (dy >= endY) break;
        float vy0 = dy + quadOffsetY0;
        float vy1 = vy0 + quadH;
        repeat(tilesX, ix) {
            float dx = startX + (float) ix * tileW;
            if (dx >= endX) break;
            float vx0 = dx + quadOffsetX0;
            float vx1 = vx0 + quadW;
            emitTexturedQuad(gl, texId, vx0, vy0, vx1, vy0, vx1, vy1, vx0, vy1, u0, v0, u1, v1, r, g, b, r, g, b, r, g, b, r, g, b, alpha);
        }
    }
}

static void glDrawSpriteTiled(Renderer* renderer, int32_t tpagIndex, float originX, float originY, float x, float y, float xscale, float yscale, bool tileX, bool tileY, float roomW, float roomH, uint32_t color, float alpha) {
    GLRenderer* gl = (GLRenderer*) renderer;
    TexturePageItem* tpag;
    GLuint texId;
    int32_t texW, texH;
    if (!resolveSpriteTexture(gl, tpagIndex, &tpag, &texId, &texW, &texH)) return;

    float axScale = fabsf(xscale);
    float ayScale = fabsf(yscale);
    float tileW = (float) tpag->boundingWidth * axScale;
    float tileH = (float) tpag->boundingHeight * ayScale;

    float u0 = (float) tpag->sourceX / (float) texW;
    float v0 = (float) tpag->sourceY / (float) texH;
    float u1 = (float) (tpag->sourceX + tpag->sourceWidth) / (float) texW;
    float v1 = (float) (tpag->sourceY + tpag->sourceHeight) / (float) texH;

    // Use targetWidth/Height (draw size in bounding rect), not sourceWidth/Height (texture sample size).
    // They differ when the texture was auto-downscaled by GMS to fit a texture page.
    float localX0 = (float) tpag->targetX - originX;
    float localY0 = (float) tpag->targetY - originY;
    // Per-tile quad origin = grid cell (dx) + originX*axScale (cancels the grid anchor) + xscale*localX0
    float quadOffX0 = originX * axScale + xscale * localX0;
    float quadOffY0 = originY * ayScale + yscale * localY0;
    float quadW = xscale * (float) tpag->targetWidth;
    float quadH = yscale * (float) tpag->targetHeight;

    drawTiled(
        gl,
        texId,
        x - originX * axScale,
        y - originY * ayScale,
        tileW,
        tileH,
        tileX,
        tileY,
        roomW,
        roomH,
        quadOffX0,
        quadW,
        quadOffY0,
        quadH,
        u0,
        v0,
        u1,
        v1,
        color,
        alpha
    );
}

static void glDrawSpritePartColor(Renderer* renderer, int32_t tpagIndex, float srcOffX, float srcOffY, float srcW, float srcH, float x, float y, float xscale, float yscale, float angleDeg, float pivotX, float pivotY, uint32_t color1, uint32_t color2, uint32_t color3, uint32_t color4, float alpha) {
    GLRenderer* gl = (GLRenderer*) renderer;
    DataWin* dw = renderer->dataWin;

    if (0 > tpagIndex || dw->tpag.count <= (uint32_t) tpagIndex) return;

    TexturePageItem* tpag = &dw->tpag.items[tpagIndex];
    int16_t pageId = tpag->texturePageId;
    if (0 > pageId || gl->textureCount <= (uint32_t) pageId) return;
    if (!GLRenderer_ensureTextureLoaded(gl, (uint32_t) pageId)) return;

    GLuint texId = gl->glTextures[pageId];
    int32_t texW = gl->textureWidths[pageId];
    int32_t texH = gl->textureHeights[pageId];

    // Compute UVs for the sub-region within the atlas
    float u0 = (float) (tpag->sourceX + srcOffX) / (float) texW;
    float v0 = (float) (tpag->sourceY + srcOffY) / (float) texH;
    float u1 = (float) (tpag->sourceX + srcOffX + srcW) / (float) texW;
    float v1 = (float) (tpag->sourceY + srcOffY + srcH) / (float) texH;

    // Convert BGR colors to RGB bytes
    uint8_t r1 = (uint8_t) BGR_R(color1), g1 = (uint8_t) BGR_G(color1), b1 = (uint8_t) BGR_B(color1);
    uint8_t r2 = (uint8_t) BGR_R(color2), g2 = (uint8_t) BGR_G(color2), b2 = (uint8_t) BGR_B(color2);
    uint8_t r3 = (uint8_t) BGR_R(color3), g3 = (uint8_t) BGR_G(color3), b3 = (uint8_t) BGR_B(color3);
    uint8_t r4 = (uint8_t) BGR_R(color4), g4 = (uint8_t) BGR_G(color4), b4 = (uint8_t) BGR_B(color4);

    // Quad corners (no origin offset - draw_sprite_part ignores sprite origin)
    float cx0, cy0, cx1, cy1, cx2, cy2, cx3, cy3;
    if (angleDeg == 0.0f) {
        cx0 = x;                         cy0 = y;
        cx1 = x + (float) srcW * xscale; cy1 = y;
        cx2 = x + (float) srcW * xscale; cy2 = y + (float) srcH * yscale;
        cx3 = x;                         cy3 = y + (float) srcH * yscale;
    } else {
        float angleRad = -angleDeg * ((float) M_PI / 180.0f);
        float cosA = cosf(angleRad);
        float sinA = sinf(angleRad);
        float qx0 = x,                         qy0 = y;
        float qx1 = x + (float) srcW * xscale, qy1 = y;
        float qx2 = x + (float) srcW * xscale, qy2 = y + (float) srcH * yscale;
        float qx3 = x,                         qy3 = y + (float) srcH * yscale;
        float dx, dy;
        dx = qx0 - pivotX; dy = qy0 - pivotY; cx0 = cosA * dx - sinA * dy + pivotX; cy0 = sinA * dx + cosA * dy + pivotY;
        dx = qx1 - pivotX; dy = qy1 - pivotY; cx1 = cosA * dx - sinA * dy + pivotX; cy1 = sinA * dx + cosA * dy + pivotY;
        dx = qx2 - pivotX; dy = qy2 - pivotY; cx2 = cosA * dx - sinA * dy + pivotX; cy2 = sinA * dx + cosA * dy + pivotY;
        dx = qx3 - pivotX; dy = qy3 - pivotY; cx3 = cosA * dx - sinA * dy + pivotX; cy3 = sinA * dx + cosA * dy + pivotY;
    }

    emitTexturedQuad(gl, texId, cx0, cy0, cx1, cy1, cx2, cy2, cx3, cy3, u0, v0, u1, v1, r1, g1, b1, r2, g2, b2, r3, g3, b3, r4, g4, b4, alpha);
}

static void glDrawSpritePart(Renderer* renderer, int32_t tpagIndex, float srcOffX, float srcOffY, float srcW, float srcH, float x, float y, float xscale, float yscale, float angleDeg, float pivotX, float pivotY, uint32_t color, float alpha) {
    glDrawSpritePartColor(renderer, tpagIndex, srcOffX, srcOffY, srcW, srcH, x, y, xscale, yscale, angleDeg, pivotX, pivotY, color, color, color, color, alpha);
}

static void glDrawSpritePos(Renderer* renderer, int32_t tpagIndex, float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4, float alpha) {
    GLRenderer* gl = (GLRenderer*) renderer;
    TexturePageItem* tpag;
    GLuint texId;
    int32_t texW, texH;
    if (!resolveSpriteTexture(gl, tpagIndex, &tpag, &texId, &texW, &texH)) return;

    float u0 = (float) tpag->sourceX / (float) texW;
    float v0 = (float) tpag->sourceY / (float) texH;
    float u1 = (float) (tpag->sourceX + tpag->sourceWidth) / (float) texW;
    float v1 = (float) (tpag->sourceY + tpag->sourceHeight) / (float) texH;

    emitTexturedQuad(gl, texId, x1, y1, x2, y2, x3, y3, x4, y4, u0, v0, u1, v1, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, alpha);
}

// Emits a single colored quad into the batch using the white pixel texture
static void emitMultiColoredQuad(
    GLRenderer* gl,
    float x0,
    float y0,
    float x1,
    float y1,
    float x2,
    float y2,
    float x3,
    float y3,
    uint8_t r0,
    uint8_t g0,
    uint8_t b0,
    uint8_t r1,
    uint8_t g1,
    uint8_t b1,
    uint8_t r2,
    uint8_t g2,
    uint8_t b2,
    uint8_t r3,
    uint8_t g3,
    uint8_t b3,
    float a
) {
    emitTexturedQuad(
        gl,
        gl->whiteTexture,
        x0,
        y0,
        x1,
        y1,
        x2,
        y2,
        x3,
        y3,
        // Points to the middle of the whiteTexture
        0.5f,
        0.5f,
        0.5f,
        0.5f,
        r0,
        g0,
        b0,
        r1,
        g1,
        b1,
        r2,
        g2,
        b2,
        r3,
        g3,
        b3,
        a
    );
}

static void emitColoredQuad(
    GLRenderer* gl,
    float x0,
    float y0,
    float x1,
    float y1,
    float x2,
    float y2,
    float x3,
    float y3,
    uint8_t r,
    uint8_t g,
    uint8_t b,
    float a
) {
    emitTexturedQuad(
        gl,
        gl->whiteTexture,
        x0,
        y0,
        x1,
        y1,
        x2,
        y2,
        x3,
        y3,
        // Points to the middle of the whiteTexture
        0.5f,
        0.5f,
        0.5f,
        0.5f,
        r,
        g,
        b,
        r,
        g,
        b,
        r,
        g,
        b,
        r,
        g,
        b,
        a
    );
}

// Helper method that emits a colored rectangle
static void emitMultiColoredRectangle(
    GLRenderer* gl,
    float x0,
    float y0,
    float x1,
    float y1,
    uint8_t r0,
    uint8_t g0,
    uint8_t b0,
    uint8_t r1,
    uint8_t g1,
    uint8_t b1,
    uint8_t r2,
    uint8_t g2,
    uint8_t b2,
    uint8_t r3,
    uint8_t g3,
    uint8_t b3,
    float a
) {
    emitMultiColoredQuad(
        gl,
        // top-left
        x0,
        y0,
        // top-right
        x1,
        y0,
        // bottom-right
        x1,
        y1,
        // bottom-left
        x0,
        y1,
        r0,
        g0,
        b0,
        r1,
        g1,
        b1,
        r2,
        g2,
        b2,
        r3,
        g3,
        b3,
        a
    );
}

// Helper method that emits a colored rectangle
static void emitColoredRectangle(
    GLRenderer* gl,
    float x0,
    float y0,
    float x1,
    float y1,
    uint8_t r,
    uint8_t g,
    uint8_t b,
    float a
) {
    emitMultiColoredRectangle(gl, x0, y0, x1, y1, r, g, b, r, g, b, r, g, b, r, g, b, a);
}

static void glDrawRectangle(Renderer* renderer, float x1, float y1, float x2, float y2, uint32_t color, float alpha, bool outline) {
    GLRenderer* gl = (GLRenderer*) renderer;

    uint8_t r = (uint8_t) BGR_R(color), g = (uint8_t) BGR_G(color), b = (uint8_t) BGR_B(color);

    if (outline) {
        // Draw 4 one-pixel-wide edges: top, bottom, left, right
        emitColoredRectangle(gl, x1, y1, x2 + 1, y1 + 1, r, g, b, alpha); // top
        emitColoredRectangle(gl, x1, y2, x2 + 1, y2 + 1, r, g, b, alpha); // bottom
        emitColoredRectangle(gl, x1, y1 + 1, x1 + 1, y2, r, g, b, alpha); // left
        emitColoredRectangle(gl, x2, y1 + 1, x2 + 1, y2, r, g, b, alpha); // right
    } else {
        // Filled rectangle: GML adds +1 to width/height for filled rects
        emitColoredRectangle(gl, x1, y1, x2 + 1,y2 + 1, r, g, b, alpha);
    }
}

// ===[ Line Drawing ]===

static void glDrawLine(Renderer* renderer, float x1, float y1, float x2, float y2, float width, uint32_t color, float alpha) {
    GLRenderer* gl = (GLRenderer*) renderer;

    uint8_t r = (uint8_t) BGR_R(color), g = (uint8_t) BGR_G(color), b = (uint8_t) BGR_B(color);

    // Compute perpendicular offset for line thickness
    float dx = x2 - x1;
    float dy = y2 - y1;
    float len = sqrtf(dx * dx + dy * dy);
    if (0.0001f > len) return;

    float halfW = width * 0.5f;
    float px = (-dy / len) * halfW;
    float py = (dx / len) * halfW;

    emitColoredQuad(gl, x1 + px, y1 + py, x1 - px, y1 - py, x2 - px, y2 - py, x2 + px, y2 + py, r, g, b, alpha);
}

static void glDrawLineColor(Renderer* renderer, float x1, float y1, float x2, float y2, float width, uint32_t color1, uint32_t color2, float alpha) {
    GLRenderer* gl = (GLRenderer*) renderer;

    uint8_t r1 = (uint8_t) BGR_R(color1), g1 = (uint8_t) BGR_G(color1), b1 = (uint8_t) BGR_B(color1);
    uint8_t r2 = (uint8_t) BGR_R(color2), g2 = (uint8_t) BGR_G(color2), b2 = (uint8_t) BGR_B(color2);

    // Compute perpendicular offset for line thickness
    float dx = x2 - x1;
    float dy = y2 - y1;
    float len = sqrtf(dx * dx + dy * dy);
    if (0.0001f > len) return;

    float halfW = width * 0.5f;
    float px = (-dy / len) * halfW;
    float py = (dx / len) * halfW;

    emitMultiColoredQuad(
        gl,
        x1 + px,
        y1 + py,
        x1 - px,
        y1 - py,
        x2 - px,
        y2 - py,
        x2 + px,
        y2 + py,
        r1,
        g1,
        b1,
        r1,
        g1,
        b1,
        r2,
        g2,
        b2,
        r2,
        g2,
        b2,
        alpha
    );
}

static void glDrawRectangleColor(Renderer* renderer, float x1, float y1, float x2, float y2, uint32_t color1, uint32_t color2, uint32_t color3, uint32_t color4, float alpha, bool outline) {
    GLRenderer* gl = (GLRenderer*) renderer;

    uint8_t r1 = (uint8_t) BGR_R(color1), g1 = (uint8_t) BGR_G(color1), b1 = (uint8_t) BGR_B(color1);
    uint8_t r2 = (uint8_t) BGR_R(color2), g2 = (uint8_t) BGR_G(color2), b2 = (uint8_t) BGR_B(color2);
    uint8_t r3 = (uint8_t) BGR_R(color3), g3 = (uint8_t) BGR_G(color3), b3 = (uint8_t) BGR_B(color3);
    uint8_t r4 = (uint8_t) BGR_R(color4), g4 = (uint8_t) BGR_G(color4), b4 = (uint8_t) BGR_B(color4);

    if (outline) {
        // Draw 4 one-pixel-wide edges: top, bottom, left, right
        glDrawLineColor(renderer, x1, y1, x2, y1, 1.0, color1, color2, alpha);
        glDrawLineColor(renderer, x2, y1, x2, y2, 1.0, color2, color3, alpha);
        glDrawLineColor(renderer, x2, y2, x1, y2, 1.0, color3, color4, alpha);
        glDrawLineColor(renderer, x1, y2, x1, y1, 1.0, color4, color1, alpha);
    } else {
        // Filled rectangle: GML adds +1 to width/height for filled rects
        emitMultiColoredRectangle(
            gl,
            x1,
            y1,
            x2 + 1,
            y2 + 1,
            r1,
            g1,
            b1,
            r2,
            g2,
            b2,
            r3,
            g3,
            b3,
            r4,
            g4,
            b4,
            alpha
        );
    }
}

static void glDrawTriangle(Renderer *renderer, float x1, float y1, float x2, float y2, float x3, float y3, uint32_t color1, uint32_t color2, uint32_t color3, float alpha, bool outline) {
    GLRenderer* gl = (GLRenderer*) renderer;
    GLModernRenderer* modernGl = (GLModernRenderer*) gl;

    if (outline) {
        glDrawLineColor(renderer, x1, y1, x2, y2, 1, color1, color2, alpha);
        glDrawLineColor(renderer, x2, y2, x3, y3, 1, color2, color3, alpha);
        glDrawLineColor(renderer, x3, y3, x1, y1, 1, color3, color1, alpha);
    } else {
        flushIfNeededAndSetActiveState(gl, BATCHTYPE_TRIANGLE, gl->whiteTexture);

        // Woo, pointers!
        // This gets the vertex data for the new triangle batch
        GlVertex* verts = gl->vertexData + modernGl->batchCount * VERTICES_PER_TRIANGLE;
        uint8_t ca = floatToUnormByte(alpha);
        for (int i = 0; i < 3; i++) verts[i].z = renderer->drawDepth;

        verts[0].x = x1; verts[0].y = y1; verts[0].u = 0.0f; verts[0].v = 0.0f; verts[0].r = (uint8_t) BGR_R(color1); verts[0].g = (uint8_t) BGR_G(color1); verts[0].b = (uint8_t) BGR_B(color1); verts[0].a = ca;
        verts[1].x = x2; verts[1].y = y2; verts[1].u = 0.0f; verts[1].v = 0.0f; verts[1].r = (uint8_t) BGR_R(color2); verts[1].g = (uint8_t) BGR_G(color2); verts[1].b = (uint8_t) BGR_B(color2); verts[1].a = ca;
        verts[2].x = x3; verts[2].y = y3; verts[2].u = 0.0f; verts[2].v = 0.0f; verts[2].r = (uint8_t) BGR_R(color3); verts[2].g = (uint8_t) BGR_G(color3); verts[2].b = (uint8_t) BGR_B(color3); verts[2].a = ca;

        modernGl->batchCount++;
    }
}

static int vertex_type_components(int type)
{
    switch (type) {
        case VERTEX_TYPE_FLOAT1:
            return 1;
        case VERTEX_TYPE_FLOAT2:
            return 2;
        case VERTEX_TYPE_FLOAT3:
            return 3;
        case VERTEX_TYPE_FLOAT4:
            return 4;
        case VERTEX_TYPE_UBYTE4:
            return 4;
        case VERTEX_TYPE_COLOR:
            return 4;
    }

    return 4;
}

static bool glResolveTextureHandle(GLRenderer* gl, uint32_t texHandle, TexturePageItem** outTpag, GLuint* outTexId, int32_t* outTexW, int32_t* outTexH);

static void glDrawVertexBuffer(MAYBE_UNUSED Renderer* renderer, VertexBuffer* buffer, int32_t primitive, int32_t texture, int32_t offset, int32_t number) {
    if (!buffer || !buffer->format)
        return;

    GLRenderer* gl = (GLRenderer*) renderer;
    GLModernRenderer* modernGl = (GLModernRenderer*) gl;
    flushBatch(gl);

    typedef struct {
        GLuint vbo;
    } GLVertexBuffer;

    GLVertexBuffer *glBuffer = (GLVertexBuffer *)buffer->rendererData;

    if (!glBuffer) {
        glBuffer = (GLVertexBuffer *)malloc(sizeof(*glBuffer));
        glGenBuffers(1, &glBuffer->vbo);
        buffer->rendererData = (void *) glBuffer;
    }

    GLenum mode = primitiveTypeToGL(primitive);

#ifndef __SYMBIAN32__
    if (hasVAO()) {
        glBindVertexArray(modernGl->vertexBufferVao);
    }
#endif
    glBindBuffer(GL_ARRAY_BUFFER, glBuffer->vbo);
    glBufferData(GL_ARRAY_BUFFER, buffer->size, buffer->data, GL_DYNAMIC_DRAW);

    for (int i = 0; i < 4; i++) glDisableVertexAttribArray(i);

    bool hasColor = false;
    bool hasTexcoord = false;

    for (int i = 0; i < buffer->format->numElements; i++) {
        VertexElement *e = &buffer->format->elements[i];

        switch (e->usage) {
            case VERTEX_USAGE_POSITION:
                glEnableVertexAttribArray(0);
                glVertexAttribPointer(
                    0,
                    vertex_type_components(e->type),
                    GL_FLOAT,
                    GL_FALSE,
                    buffer->format->stride,
                    (void*)(intptr_t)e->offset
                );
                break;

            case VERTEX_USAGE_COLOR:
                hasColor = true;
                glEnableVertexAttribArray(1);
                glVertexAttribPointer(
                    1,
                    4,
                    GL_UNSIGNED_BYTE,
                    GL_TRUE,
                    buffer->format->stride,
                    (void*)(intptr_t)e->offset
                );
                break;

            case VERTEX_USAGE_NORMAL:
                glEnableVertexAttribArray(3);
                glVertexAttribPointer(
                    3,
                    3,
                    GL_FLOAT,
                    GL_FALSE,
                    buffer->format->stride,
                    (void*)(intptr_t)e->offset
                );
                break;

            case VERTEX_USAGE_TEXCOORD:
                hasTexcoord = true;
                glEnableVertexAttribArray(2);
                glVertexAttribPointer(
                    2,
                    2,
                    GL_FLOAT,
                    GL_FALSE,
                    buffer->format->stride,
                    (void*)(intptr_t)e->offset
                );
                break;
        }
    }

    if (!hasColor) {
        glDisableVertexAttribArray(1);
        glVertexAttrib4f(1, 1.0f, 1.0f, 1.0f, 1.0f);
    }

    if (!hasTexcoord) {
        glDisableVertexAttribArray(2);
        glVertexAttrib2f(2, 0.5f, 0.5f);
    }

    GLuint drawTexture = gl->whiteTexture;
    if (texture != -1) {
        TexturePageItem* textureTpag = nullptr;
        GLuint resolvedTexId = 0;
        int32_t resolvedTexW = 0;
        int32_t resolvedTexH = 0;

        if (glResolveTextureHandle(gl, (uint32_t) texture, &textureTpag, &resolvedTexId, &resolvedTexW, &resolvedTexH) && resolvedTexId != 0) {
            drawTexture = resolvedTexId;
        } else if (glIsTexture((GLuint) texture)) {
            // Backward compatibility with callers that already pass raw GL ids.
            drawTexture = (GLuint) texture;
        }
    }

    // Position/color-only vertex formats should render untextured.
    if (!hasTexcoord) {
        drawTexture = gl->whiteTexture;
    }

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, drawTexture);

    int vertexCount = buffer->size / buffer->format->stride;
    if (vertexCount <= 0) {
#ifndef __SYMBIAN32__
        if (hasVAO()) glBindVertexArray(modernGl->vao); else
#endif
        for (int i = 0; i < 4; i++) glDisableVertexAttribArray(i);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        return;
    }

    if (offset < 0) offset = 0;
    if (offset > vertexCount) offset = vertexCount;

    if (number == -1) {
        number = vertexCount - offset;
    } else {
        if (number < 0) number = 0;
        if (offset + number > vertexCount) {
            number = vertexCount - offset;
        }
    }

    if (number <= 0) {
#ifndef __SYMBIAN32__
        if (hasVAO()) glBindVertexArray(modernGl->vao); else
#endif
        for (int i = 0; i < 4; i++) glDisableVertexAttribArray(i);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        return;
    }

    glDrawArrays(
        mode,
        offset,
        number
    );

#ifndef __SYMBIAN32__
    if (hasVAO()) glBindVertexArray(modernGl->vao); else
#endif
    for (int i = 0; i < 4; i++) glDisableVertexAttribArray(i);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

// ===[ Text Drawing ]===

// Resolved font state shared between glDrawText and glDrawTextColor
typedef struct {
    Font* font;
    TexturePageItem* fontTpag; // single TPAG for regular fonts (nullptr for sprite fonts)
    GLuint texId;
    int32_t texW, texH;
    Sprite* spriteFontSprite; // source sprite for sprite fonts (nullptr for regular fonts)
} GlFontState;

// ===[ Debug UI font (drawTextUI) ]===
// drawTextUI must not depend on game fonts (data.win may ship none), so it uses
// the embedded default font from gl_common.h, uploaded as its own GL texture.
// A synthetic Font + GlFontState pair is built per renderer instance and passed
// as real pointers into drawText().

// Resolves font texture state
// Returns false if the font can't be drawn
static bool glResolveFontState(GLRenderer* gl, DataWin* dw, Font* font, GlFontState* state) {
    state->font = font;
    state->fontTpag = nullptr;
    state->texId = 0;
    state->texW = 0;
    state->texH = 0;
    state->spriteFontSprite = nullptr;

    if (DefaultFont_isDefault(font)) {
        GLCommon_initDefaultUIFont(&gl->defaultUI);
        if (!GLCommon_ensureDefaultFontTexture(gl, &gl->defaultUI)) return false;

        state->fontTpag = &gl->defaultUI.tpag;
        state->texId = gl->defaultUI.texture;
        state->texW = DEFAULTFONT_ATLAS_W;
        state->texH = DEFAULTFONT_ATLAS_H;
        return true;
    }

    if (!font->isSpriteFont) {
        int32_t fontTpagIndex = font->tpagIndex;
        if (0 > fontTpagIndex) return false;

        state->fontTpag = &dw->tpag.items[fontTpagIndex];
        int16_t pageId = state->fontTpag->texturePageId;
        if (0 > pageId || (uint32_t) pageId >= gl->textureCount) return false;
        if (!GLRenderer_ensureTextureLoaded(gl, (uint32_t) pageId)) return false;

        state->texId = gl->glTextures[pageId];
        state->texW = gl->textureWidths[pageId];
        state->texH = gl->textureHeights[pageId];
    } else if (font->spriteIndex >= 0 && dw->sprt.count > (uint32_t) font->spriteIndex) {
        state->spriteFontSprite = &dw->sprt.sprites[font->spriteIndex];
    }
    return true;
}

// Resolves UV coordinates, texture ID, and local position for a single glyph
// Returns false if the glyph can't be drawn
static bool glResolveGlyph(GLRenderer* gl, DataWin* dw, GlFontState* state, FontGlyph* glyph, float cursorX, float cursorY, GLuint* outTexId, float* outU0, float* outV0, float* outU1, float* outV1, float* outLocalX0, float* outLocalY0) {
    Font* font = state->font;
    if (font->isSpriteFont && state->spriteFontSprite != nullptr) {
        Sprite* sprite = state->spriteFontSprite;
        int32_t glyphIndex = (int32_t) (glyph - font->glyphs);
        if (0 > glyphIndex ||  glyphIndex >= (int32_t) sprite->textureCount) return false;

        int32_t tpagIdx = sprite->tpagIndices[glyphIndex];
        if (0 > tpagIdx) return false;

        TexturePageItem* glyphTpag = &dw->tpag.items[tpagIdx];
        int16_t pid = glyphTpag->texturePageId;
        if (0 > pid || (uint32_t) pid >= gl->textureCount) return false;
        if (!GLRenderer_ensureTextureLoaded(gl, (uint32_t) pid)) return false;

        *outTexId = gl->glTextures[pid];
        int32_t tw = gl->textureWidths[pid];
        int32_t th = gl->textureHeights[pid];

        *outU0 = (float) glyphTpag->sourceX / (float) tw;
        *outV0 = (float) glyphTpag->sourceY / (float) th;
        *outU1 = (float) (glyphTpag->sourceX + glyphTpag->sourceWidth) / (float) tw;
        *outV1 = (float) (glyphTpag->sourceY + glyphTpag->sourceHeight) / (float) th;

        // Sprite-font glyphs sit at the cell offset. GM 2023.2+ subtracts the sprite origin, pre-2023.2 it cancels.
        // (See GameMaker-HTML5's commit a7c5b909209d5a28602fedfe2031965386a99921)
        *outLocalX0 = cursorX + (float) glyph->offset;
        *outLocalY0 = cursorY + (float) (int32_t) glyphTpag->targetY - (float) font->spriteOriginYAdjust;
    } else {
        *outTexId = state->texId;
        *outU0 = (float) (state->fontTpag->sourceX + glyph->sourceX) / (float) state->texW;
        *outV0 = (float) (state->fontTpag->sourceY + glyph->sourceY) / (float) state->texH;
        *outU1 = (float) (state->fontTpag->sourceX + glyph->sourceX + glyph->sourceWidth) / (float) state->texW;
        *outV1 = (float) (state->fontTpag->sourceY + glyph->sourceY + glyph->sourceHeight) / (float) state->texH;

        *outLocalX0 = cursorX + glyph->offset;
        *outLocalY0 = cursorY + DefaultFont_glyphYOffset(font, glyph->character);
    }
    return true;
}

static void drawText(
    Renderer* renderer,
    const char* text,
    float x,
    float y,
    float xscale,
    float yscale,
    float angleDeg,
    float lineSeparation,
    uint32_t _c1,
    uint32_t _c2,
    uint32_t _c3,
    uint32_t _c4,
    float alpha,
    Font *font,
    GlFontState *fs
) {
    GLRenderer* gl = (GLRenderer*) renderer;
    DataWin* dw = renderer->dataWin;

    if (!font) {
        int32_t fontIndex = renderer->drawFont;
        if (dw != nullptr && 0 <= fontIndex && dw->font.count > (uint32_t) fontIndex) {
            font = &dw->font.fonts[fontIndex];
        } else {
            int32_t defaultFontIndex = DefaultFont_ensureLoaded(dw);
            if (defaultFontIndex >= 0 && dw != nullptr && dw->font.count > (uint32_t) defaultFontIndex) {
                renderer->drawFont = defaultFontIndex;
                font = &dw->font.fonts[defaultFontIndex];
            }
        }
    }

    GlFontState fontState;
    if (!fs) {
        if (!glResolveFontState(gl, dw, font, &fontState))
            return;
    } else
        fontState = *fs;

    int32_t textLen = (int32_t) strlen(text);
    if (textLen == 0)
        return;

    // Count lines, treating \r\n and \n\r as single breaks
    int32_t lineCount = TextUtils_countLines(text, textLen);

    float lineStride = (0.0f > lineSeparation) ? TextUtils_lineStride(font) : (lineSeparation / (font->scaleY != 0.0f ? font->scaleY : 1.0f));

    // Vertical alignment offset
    float totalHeight = (float) lineCount * lineStride;
    float valignOffset = 0;
    if (renderer->drawValign == 1) valignOffset = -totalHeight / 2.0f;
    else if (renderer->drawValign == 2) valignOffset = -totalHeight;

    // Build transform matrix
    float angleRad = -angleDeg * ((float) M_PI / 180.0f);
    Matrix4f transform;
    Matrix4f_setTransform2D(&transform, x, y, xscale * font->scaleX, yscale * font->scaleY, angleRad);

    // Iterate through lines. HTML5 subtracts ascenderOffset from per-line y offset.
    float cursorY = valignOffset - (float) font->ascenderOffset;
    int32_t lineStart = 0;

    int32_t c1 = _c1;
    int32_t c2 = _c2;
    int32_t c3 = _c3;
    int32_t c4 = _c4;
    bool needsLerpingOnTheFly = c1 != c2 || c2 != c3 || c3 != c4;

    for (int32_t lineIdx = 0; lineCount > lineIdx; lineIdx++) {
        // Find end of current line
        int32_t lineEnd = lineStart;
        while (textLen > lineEnd && !TextUtils_isNewlineChar(text[lineEnd])) {
            lineEnd++;
        }
        int32_t lineLen = lineEnd - lineStart;

        // Horizontal alignment offset for this line
        float lineWidth = TextUtils_measureLineWidth(font, text + lineStart, lineLen);
        float halignOffset = 0;
        if (renderer->drawHalign == 1) halignOffset = -lineWidth / 2.0f;
        else if (renderer->drawHalign == 2) halignOffset = -lineWidth;

        float cursorX = halignOffset;
        // Pixel-position cursor for the gradient
        float gradientX = 0.0f;

        // Render each glyph in the line - decode each codepoint once and carry it forward as next iteration's ch (also used for kerning)
        int32_t pos = 0;
        uint16_t ch = 0;
        bool hasCh = false;
        if (lineLen > pos) {
            ch = TextUtils_decodeUtf8(text + lineStart, lineLen, &pos);
            hasCh = true;
        }

        while (hasCh) {
            FontGlyph* glyph = TextUtils_findGlyph(font, ch);

            uint16_t nextCh = 0;
            bool hasNext = lineLen > pos;
            if (hasNext) nextCh = TextUtils_decodeUtf8(text + lineStart, lineLen, &pos);

            if (glyph != nullptr) {
                float advance = (float) glyph->shift;
                float leftFrac = (lineWidth > 0.0f) ? (gradientX / lineWidth) : 0.0f;
                float rightFrac = (lineWidth > 0.0f) ? ((gradientX + advance) / lineWidth) : 1.0f;
                if (needsLerpingOnTheFly) {
                    c1 = Color_lerp(_c1, _c2, leftFrac);
                    c2 = Color_lerp(_c1, _c2, rightFrac);
                    c3 = Color_lerp(_c4, _c3, rightFrac);
                    c4 = Color_lerp(_c4, _c3, leftFrac);
                }

                uint8_t r0 = (uint8_t) BGR_R(c1), g0 = (uint8_t) BGR_G(c1), b0 = (uint8_t) BGR_B(c1);
                uint8_t r1 = (uint8_t) BGR_R(c2), g1 = (uint8_t) BGR_G(c2), b1 = (uint8_t) BGR_B(c2);
                uint8_t r2 = (uint8_t) BGR_R(c3), g2 = (uint8_t) BGR_G(c3), b2 = (uint8_t) BGR_B(c3);
                uint8_t r3 = (uint8_t) BGR_R(c4), g3 = (uint8_t) BGR_G(c4), b3 = (uint8_t) BGR_B(c4);

                bool drewSuccessfully = false;
                if (ch == ' ') {
                    drewSuccessfully = true;
                } else if (glyph->sourceWidth != 0 && glyph->sourceHeight != 0) {
                    float u0, v0, u1, v1;
                    float localX0, localY0;
                    GLuint glyphTexId;

                    if (glResolveGlyph(gl, dw, &fontState, glyph, cursorX, cursorY, &glyphTexId, &u0, &v0, &u1, &v1, &localX0, &localY0)) {
                        float localX1 = localX0 + (float) glyph->sourceWidth;
                        float localY1 = localY0 + (float) glyph->sourceHeight;

                        drawMultiColoredTextureWithTransform(
                            gl,
                            glyphTexId,
                            transform,
                            localX0,
                            localY0,
                            localX1,
                            localY1,
                            u0,
                            v0,
                            u1,
                            v1,
                            r0,
                            g0,
                            b0,
                            r1,
                            g1,
                            b1,
                            r2,
                            g2,
                            b2,
                            r3,
                            g3,
                            b3,
                            alpha
                        );
                        drewSuccessfully = true;
                    }
                }

                cursorX += glyph->shift;
                gradientX += glyph->shift;
                if (drewSuccessfully && hasNext) {
                    float kern = TextUtils_getKerningOffset(glyph, nextCh);
                    cursorX += kern;
                    gradientX += kern;
                }
            }

            ch = nextCh;
            hasCh = hasNext;
        }

        cursorY += lineStride;
        // Skip past the newline, treating \r\n and \n\r as single breaks
        if (textLen > lineEnd) {
            lineStart = TextUtils_skipNewline(text, lineEnd, textLen);
        } else {
            lineStart = lineEnd;
        }
    }
}

static void glDrawText(Renderer* renderer, const char* text, float x, float y, float xscale, float yscale, float angleDeg, float lineSeparation) {
    drawText(
        renderer,
        text,
        x,
        y,
        xscale,
        yscale,
        angleDeg,
        lineSeparation,
        renderer->drawColor,
        renderer->drawColor,
        renderer->drawColor,
        renderer->drawColor,
        renderer->drawAlpha,
        nullptr,
        nullptr
    );
}

static void glDrawTextColor(Renderer* renderer, const char* text, float x, float y, float xscale, float yscale, float angleDeg, int32_t _c1, int32_t _c2, int32_t _c3, int32_t _c4, float alpha, float lineSeparation) {
    drawText(
        renderer,
        text,
        x,
        y,
        xscale,
        yscale,
        angleDeg,
        lineSeparation,
        _c1,
        _c2,
        _c3,
        _c4,
        alpha,
        nullptr,
        nullptr
    );
}

static void glDrawTextUI(Renderer* renderer, const char* text, float x, float y, float xscale, float yscale, float angleDeg, int32_t _c1, int32_t _c2, int32_t _c3, int32_t _c4, float alpha, float lineSeparation) {
    if (text == nullptr) return;
    GLRenderer* gl = (GLRenderer*) renderer;
    GLCommon_initDefaultUIFont(&gl->defaultUI);
    if (!GLCommon_ensureDefaultFontTexture(gl, &gl->defaultUI)) return;

    GlFontState fs;
    fs.font = &gl->defaultUI.font;
    fs.fontTpag = &gl->defaultUI.tpag;
    fs.texId = gl->defaultUI.texture;
    fs.texW = DEFAULTFONT_ATLAS_W;
    fs.texH = DEFAULTFONT_ATLAS_H;
    fs.spriteFontSprite = nullptr;

    drawText(
        renderer,
        text,
        x,
        y,
        xscale,
        yscale,
        angleDeg,
        lineSeparation,
        _c1,
        _c2,
        _c3,
        _c4,
        alpha,
        fs.font,
        &fs
    );
}

// ===[ Dynamic Sprite Creation/Deletion ]===

// Finds a free dynamic texture page slot (glTextures[i] == 0), or appends a new one.
static uint32_t findOrAllocTexturePageSlot(GLRenderer* gl) {
    // Scan dynamic range for a reusable slot
    for (uint32_t i = gl->originalTexturePageCount; gl->textureCount > i; i++) {
        if (gl->glTextures[i] == 0) return i;
    }
    // No free slot found, grow the arrays
    uint32_t newPageId = gl->textureCount;
    gl->textureCount++;
    gl->glTextures = (GLuint *)safeRealloc(gl->glTextures, gl->textureCount * sizeof(GLuint));
    gl->textureWidths = (int32_t *)safeRealloc(gl->textureWidths, gl->textureCount * sizeof(int32_t));
    gl->textureHeights = (int32_t *)safeRealloc(gl->textureHeights, gl->textureCount * sizeof(int32_t));
    gl->textureLoaded = (bool *)safeRealloc(gl->textureLoaded, gl->textureCount * sizeof(bool));
    gl->textureLastUsed = (int *)safeRealloc(gl->textureLastUsed, gl->textureCount * sizeof(int));
    gl->glTextures[newPageId] = 0;
    gl->textureWidths[newPageId] = 0;
    gl->textureHeights[newPageId] = 0;
    gl->textureLoaded[newPageId] = false;
    return newPageId;
}

// Finds a free dynamic TPAG slot (texturePageId == -1), or appends a new one.
static uint32_t findOrAllocTpagSlot(DataWin* dw, uint32_t originalTpagCount) {
    for (uint32_t i = originalTpagCount; dw->tpag.count > i; i++) {
        if (dw->tpag.items[i].texturePageId == -1) return i;
    }
    uint32_t newIndex = dw->tpag.count;
    dw->tpag.count++;
    dw->tpag.items = (TexturePageItem *)safeRealloc(dw->tpag.items, dw->tpag.count * sizeof(TexturePageItem));
    memset(&dw->tpag.items[newIndex], 0, sizeof(TexturePageItem));
    dw->tpag.items[newIndex].texturePageId = -1;
    return newIndex;
}

static int32_t glCreateSurface(Renderer* renderer, int32_t width, int32_t height) {
    GLRenderer* gl = (GLRenderer*) renderer;
    flushBatch(gl);

    // Save the current FBO binding so creating a surface doesn't change the active render target.
    GLint prevBinding = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevBinding);

    uint32_t surfaceIndex = GLCommon_allocateSurfaceSlot(&gl->surfaces, &gl->surfaceTexture, &gl->surfaceWidth, &gl->surfaceHeight, &gl->surfaceCount);
#if MODERN_DESKTOP_D3D
    GLModernRenderer* modernGl = (GLModernRenderer*)renderer;
    modernGl->surfaceDepth = (GLuint*)safeRealloc(modernGl->surfaceDepth, gl->surfaceCount * sizeof(GLuint));
    modernGl->surfaceDepth[surfaceIndex] = 0;
#endif

    glGenFramebuffers(1, &gl->surfaces[surfaceIndex]);

    glGenTextures(1, &gl->surfaceTexture[surfaceIndex]);
    
    glBindTexture(GL_TEXTURE_2D, gl->surfaceTexture[surfaceIndex]);
#ifdef __SYMBIAN32__
    if (GLCommon_surfaceInternalFormat(gl) == GL_RGBA4) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_SHORT_4_4_4_4, nullptr);
    } else {
        glTexImage2D(GL_TEXTURE_2D, 0, GLCommon_surfaceInternalFormat(gl), width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    }
#else
    glTexImage2D(GL_TEXTURE_2D, 0, GLCommon_surfaceInternalFormat(gl), width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
#endif
    bool isPOT = (width & (width - 1)) == 0 && (height & (height - 1)) == 0;
    GLint wrapMode = isPOT ? GL_REPEAT : GL_CLAMP_TO_EDGE;

    GLCommon_applyTexFilter(renderer->texFilter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrapMode);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrapMode);


    glBindFramebuffer(GL_FRAMEBUFFER, gl->surfaces[surfaceIndex]);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, gl->surfaceTexture[surfaceIndex], 0);
#if MODERN_DESKTOP_D3D
    glGenRenderbuffers(1, &modernGl->surfaceDepth[surfaceIndex]);
    glBindRenderbuffer(GL_RENDERBUFFER, modernGl->surfaceDepth[surfaceIndex]);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, modernGl->surfaceDepth[surfaceIndex]);
    GLboolean scissorEnabled = glIsEnabled(GL_SCISSOR_TEST);
    glDisable(GL_SCISSOR_TEST);
    glClearDepthBuffer(renderer, 1.0f);
    if (scissorEnabled) glEnable(GL_SCISSOR_TEST);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        logError("GL: Incomplete depth-capable surface %u\n", surfaceIndex);
#endif

    gl->surfaceWidth[surfaceIndex] = width;
    gl->surfaceHeight[surfaceIndex] = height;

    logInfo("GL: Created surface %u with size (%dx%d)\n", surfaceIndex, width, height);
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint) prevBinding);

    return (int32_t) surfaceIndex;
}

static int32_t glEnsureApplicationSurface(Renderer* renderer, int32_t width, int32_t height) {
    GLRenderer* gl = (GLRenderer*) renderer;
    int32_t id = renderer->runner->applicationSurfaceId;

    bool needsCreate = (id < 0) || ((uint32_t) id >= gl->surfaceCount) || (gl->surfaces[id] == 0);
    if (needsCreate) {
        id = glCreateSurface(renderer, width, height);
        // Publish immediately so anything that re-queries the runner during this frame sees the new ID.
        renderer->runner->applicationSurfaceId = id;
        return id;
    }

    if (gl->surfaceWidth[id] != width || gl->surfaceHeight[id] != height) {
        renderer->vtable->surfaceResize(renderer, id, width, height);
    }
    return id;
}

static void glSurfaceFree(Renderer* renderer, int32_t surfaceID) {
    GLRenderer* gl = (GLRenderer*) renderer;
    flushBatch(gl);

    if (0 > surfaceID || (uint32_t) surfaceID >= gl->surfaceCount) return;

    // Freeing the application_surface is a no-op from GML; the runner manages its lifecycle via application_surface_enable.
    if (surfaceID == renderer->runner->applicationSurfaceId) return;
#if MODERN_DESKTOP_D3D
    GLModernRenderer* modernGl = (GLModernRenderer*)renderer;
    if (modernGl->surfaceDepth[surfaceID]) glDeleteRenderbuffers(1, &modernGl->surfaceDepth[surfaceID]);
    modernGl->surfaceDepth[surfaceID] = 0;
#endif

    if (gl->surfaceTexture[surfaceID] != 0) glDeleteTextures(1, &gl->surfaceTexture[surfaceID]);
    if (gl->surfaces[surfaceID] != 0) glDeleteFramebuffers(1, &gl->surfaces[surfaceID]);
    gl->surfaces[surfaceID] = 0;
    gl->surfaceTexture[surfaceID] = 0;
    gl->surfaceWidth[surfaceID] = 0;
    gl->surfaceHeight[surfaceID] = 0;
    logInfo("GL: Freed Surface %u\n", surfaceID);
}

static void glSurfaceResize(Renderer* renderer, int32_t surfaceID, int32_t width, int32_t height) {
    GLRenderer* gl = (GLRenderer*) renderer;
    flushBatch(gl);

    if (0 > surfaceID || (uint32_t) surfaceID >= gl->surfaceCount) return;
    if (gl->surfaces[surfaceID] == 0) return;
    if (gl->surfaceWidth[surfaceID] == width && gl->surfaceHeight[surfaceID] == height) return;

    GLint prevBinding = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevBinding);

    if (gl->surfaceTexture[surfaceID] != 0) glDeleteTextures(1, &gl->surfaceTexture[surfaceID]);

    glGenTextures(1, &gl->surfaceTexture[surfaceID]);
    glBindTexture(GL_TEXTURE_2D, gl->surfaceTexture[surfaceID]);
#ifdef __SYMBIAN32__
    if (GLCommon_surfaceInternalFormat(gl) == GL_RGBA4) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_SHORT_4_4_4_4, nullptr);
    } else {
        glTexImage2D(GL_TEXTURE_2D, 0, GLCommon_surfaceInternalFormat(gl), width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    }
#else
    glTexImage2D(GL_TEXTURE_2D, 0, GLCommon_surfaceInternalFormat(gl), width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
#endif
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glBindFramebuffer(GL_FRAMEBUFFER, gl->surfaces[surfaceID]);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, gl->surfaceTexture[surfaceID], 0);
#if MODERN_DESKTOP_D3D
    GLModernRenderer* modernGl = (GLModernRenderer*)renderer;
    glBindRenderbuffer(GL_RENDERBUFFER, modernGl->surfaceDepth[surfaceID]);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
    GLboolean scissorEnabled = glIsEnabled(GL_SCISSOR_TEST);
    glDisable(GL_SCISSOR_TEST);
    glClearDepthBuffer(renderer, 1.0f);
    if (scissorEnabled) glEnable(GL_SCISSOR_TEST);
#endif

    gl->surfaceWidth[surfaceID] = width;
    gl->surfaceHeight[surfaceID] = height;

    logInfo("GL: Resized Surface %u Size (%dx%d)\n", surfaceID, width, height);
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint) prevBinding);
}

static bool glSurfaceExists(Renderer* renderer, int32_t surfaceId) {
    GLRenderer* gl = (GLRenderer*) renderer;
    if (0 > surfaceId || (uint32_t) surfaceId >= gl->surfaceCount) return false;
    return gl->surfaces[surfaceId] != 0;
}

static bool glSurfaceGetPixels(Renderer* renderer, int32_t surfaceId, uint8_t* outRGBA) {
    GLRenderer* gl = (GLRenderer*) renderer;
    flushBatch(gl);
    return GLCommon_surfaceGetPixels(gl->surfaces, gl->surfaceWidth, gl->surfaceHeight, gl->surfaceCount, surfaceId, outRGBA);
}

static bool glSetRenderTarget(Renderer* renderer, int32_t surfaceId, bool implicitApplicationSurface) {
    GLRenderer* gl = (GLRenderer*) renderer;
    flushBatch(gl);

    int32_t viewCurrent = 0;
    if (renderer->runner->viewsEnabled) {
    viewCurrent = renderer->runner->viewCurrent;
    }
    RuntimeView* view = &renderer->runner->views[viewCurrent];
    gl->base.cameraCurrent = view->cameraId;
    GMLCamera* camera = Runner_getCameraById(renderer->runner, gl->base.cameraCurrent);

    if (0 > surfaceId || (uint32_t) surfaceId >= gl->surfaceCount) return false;
    if (gl->surfaces[surfaceId] == 0) return false;

    glBindFramebuffer(GL_FRAMEBUFFER, gl->surfaces[surfaceId]);

    if (surfaceId == renderer->runner->applicationSurfaceId && implicitApplicationSurface) {
        gl->base.CPortX = 0;
        gl->base.CPortY = 0;
        gl->base.CPortW = gl->gameW;
        gl->base.CPortH = gl->gameH;

        glViewport(gl->base.CPortX, gl->base.CPortY, gl->base.CPortW, gl->base.CPortH);
        glEnable(GL_SCISSOR_TEST);
        glScissor(gl->base.CPortX, gl->base.CPortY, gl->base.CPortW, gl->base.CPortH);

        Runner_applyCameraProjection(renderer->runner, camera);

        return true;
    }


    if (surfaceId == view->surfaceId) {
    //the surface belongs to the view we are rending, we use the view's camera.
    glViewport(0, 0, gl->surfaceWidth[surfaceId], gl->surfaceHeight[surfaceId]);
    glDisable(GL_SCISSOR_TEST);
    glApplyProjection(renderer,&camera->viewMatrix,&camera->projectionMatrix);
    return true;
    } else {
    //camera will use full surface.
    gl->base.cameraCurrent = SURFACE_CAMERA;
    GMLCamera* camera =  &renderer->runner->surfaceCamera;

    camera->allocated = true;
    camera->viewX = 0.0;
    camera->viewY = 0.0;
    camera->viewWidth = gl->surfaceWidth[surfaceId];
    camera->viewHeight = gl->surfaceHeight[surfaceId];
    camera->borderX = 0;
    camera->borderY = 0;
    camera->speedX = 0;
    camera->speedY = 0;
    camera->objectId = -1;
    camera->viewAngle = 0;
    Runner_updateCameraViewSimple(camera);

    glViewport(0, 0, gl->surfaceWidth[surfaceId], gl->surfaceHeight[surfaceId]);
    glDisable(GL_SCISSOR_TEST);
    glApplyProjection(renderer, &camera->viewMatrix,&camera->projectionMatrix);
    return true;
    }
}

static void glSurfaceCopy(Renderer* renderer, int32_t destSurfaceID, int32_t destX, int32_t destY, int32_t srcSurfaceID, int32_t srcX, int32_t srcY, int32_t srcW, int32_t srcH, bool part) {
    GLRenderer* gl = (GLRenderer*) renderer;
    GLModernRenderer* modernGl = (GLModernRenderer*) gl;

    flushBatch(gl);

    if (0 > srcSurfaceID || (uint32_t) srcSurfaceID >= gl->surfaceCount || gl->surfaces[srcSurfaceID] == 0) return;
    if (0 > destSurfaceID || (uint32_t) destSurfaceID >= gl->surfaceCount || gl->surfaces[destSurfaceID] == 0) return;

#ifndef __SYMBIAN32__
    if (modernGl->isGL3) {
        GLCommon_surfaceBlit(gl->surfaces, gl->surfaceWidth, gl->surfaceHeight, gl->surfaceCount, destSurfaceID, destX, destY, srcSurfaceID, srcX, srcY, srcW, srcH, part);
    } else
#endif
    {
        GLint prevBinding = 0;
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevBinding);
        Matrix4f prevProj = renderer->gmlMatrices[MATRIX_WORLD_VIEW_PROJECTION];
        bool prevBlend = glIsEnabled(GL_BLEND);
        GLint prevViewport[4];
        glGetIntegerv(GL_VIEWPORT, prevViewport);

        glBindFramebuffer(GL_FRAMEBUFFER, gl->surfaces[destSurfaceID]);
        glViewport(0, 0, gl->surfaceWidth[destSurfaceID], gl->surfaceHeight[destSurfaceID]);
        glDisable(GL_BLEND);

        renderer->vtable->setGuiProjection(renderer, gl->surfaceWidth[destSurfaceID], gl->surfaceHeight[destSurfaceID], gl->surfaceWidth[destSurfaceID], gl->surfaceHeight[destSurfaceID], true);

        int32_t sX = part ? srcX : 0;
        int32_t sY = part ? srcY : 0;
        int32_t sW = part ? srcW : gl->surfaceWidth[srcSurfaceID];
        int32_t sH = part ? srcH : gl->surfaceHeight[srcSurfaceID];

        renderer->vtable->drawSurface(renderer, srcSurfaceID, sX, sY, sW, sH, (float)destX, (float)destY, 1.0f, 1.0f, 0.0f, 0xFFFFFF, 1.0f);
        flushBatch(gl);

        glBindFramebuffer(GL_FRAMEBUFFER, (GLuint) prevBinding);
        renderer->gmlMatrices[MATRIX_WORLD_VIEW_PROJECTION] = prevProj;
        glShaderSettingsRefresh(renderer);
        if (prevBlend) glEnable(GL_BLEND);
        glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3]);
    }
}

static float glGetSurfaceWidth(Renderer* renderer, int32_t surfaceId) {
    GLRenderer* gl = (GLRenderer*) renderer;
    if (0 > surfaceId || (uint32_t) surfaceId >= gl->surfaceCount) return 0.0f;
    if (gl->surfaces[surfaceId] == 0) return 0.0f;
    return (float) gl->surfaceWidth[surfaceId];
}

static float glGetSurfaceHeight(Renderer* renderer, int32_t surfaceId) {
    GLRenderer* gl = (GLRenderer*) renderer;
    if (0 > surfaceId || (uint32_t) surfaceId >= gl->surfaceCount) return 0.0f;
    if (gl->surfaces[surfaceId] == 0) return 0.0f;
    return (float) gl->surfaceHeight[surfaceId];
}

static void glDrawSurface(Renderer* renderer, int32_t surfaceID, int32_t srcLeft, int32_t srcTop, int32_t srcWidth, int32_t srcHeight, float x, float y, float xscale, float yscale, float angleDeg, uint32_t color, float alpha) {
    GLRenderer* gl = (GLRenderer*) renderer;

    if (0 > surfaceID || (uint32_t) surfaceID >= gl->surfaceCount) return;
    if (gl->surfaceTexture[surfaceID] == 0) return;

    GLuint texId = gl->surfaceTexture[surfaceID];
    int32_t texW = gl->surfaceWidth[surfaceID];
    int32_t texH = gl->surfaceHeight[surfaceID];

    if (0 > srcWidth) { srcLeft = 0; srcTop = 0; srcWidth = texW; srcHeight = texH; }

    float u0 = (float) srcLeft / (float) texW;
    float v0 = (float) srcTop / (float) texH;
    float u1 = (float) (srcLeft + srcWidth) / (float) texW;
    float v1 = (float) (srcTop + srcHeight) / (float) texH;

    float localX1 = (float) srcWidth;
    float localY1 = (float) srcHeight;

    drawTexture(
        gl,
        texId,
        x,
        y,
        0.0f,
        0.0f,
        localX1,
        localY1,
        u0,
        v0,
        u1,
        v1,
        xscale,
        yscale,
        angleDeg,
        color,
        alpha
    );
}

static void glDrawSurfaceColor(Renderer* renderer, int32_t surfaceID, int32_t srcLeft, int32_t srcTop, int32_t srcWidth, int32_t srcHeight, float x, float y, float xscale, float yscale, float angleDeg, uint32_t color1, uint32_t color2, uint32_t color3, uint32_t color4, float alpha) {
    GLRenderer* gl = (GLRenderer*) renderer;

    if (0 > surfaceID || (uint32_t) surfaceID >= gl->surfaceCount) return;
    if (gl->surfaceTexture[surfaceID] == 0) return;

    GLuint texId = gl->surfaceTexture[surfaceID];
    int32_t texW = gl->surfaceWidth[surfaceID];
    int32_t texH = gl->surfaceHeight[surfaceID];

    if (0 > srcWidth) { srcLeft = 0; srcTop = 0; srcWidth = texW; srcHeight = texH; }

    float u0 = (float) srcLeft / (float) texW;
    float v0 = (float) srcTop / (float) texH;
    float u1 = (float) (srcLeft + srcWidth) / (float) texW;
    float v1 = (float) (srcTop + srcHeight) / (float) texH;

    float localX1 = (float) srcWidth;
    float localY1 = (float) srcHeight;

    uint8_t r1 = (uint8_t) BGR_R(color1);
    uint8_t g1 = (uint8_t) BGR_G(color1);
    uint8_t b1 = (uint8_t) BGR_B(color1);
    uint8_t r2 = (uint8_t) BGR_R(color2);
    uint8_t g2 = (uint8_t) BGR_G(color2);
    uint8_t b2 = (uint8_t) BGR_B(color2);
    uint8_t r3 = (uint8_t) BGR_R(color3);
    uint8_t g3 = (uint8_t) BGR_G(color3);
    uint8_t b3 = (uint8_t) BGR_B(color3);
    uint8_t r4 = (uint8_t) BGR_R(color4);
    uint8_t g4 = (uint8_t) BGR_G(color4);
    uint8_t b4 = (uint8_t) BGR_B(color4);

    float angleRad = -angleDeg * ((float) M_PI / 180.0f);

    Matrix4f transform;
    Matrix4f_setTransform2D(&transform, x, y, xscale, yscale, angleRad);

    drawMultiColoredTextureWithTransform(
        gl,
        texId,
        transform,
        0.0f,
        0.0f,
        localX1,
        localY1,
        u0,
        v0,
        u1,
        v1,
        r1,
        g1,
        b1,
        r2,
        g2,
        b2,
        r3,
        g3,
        b3,
        r4,
        g4,
        b4,
        alpha
    );
}

static void glDrawSurfaceTiled(Renderer* renderer, int32_t surfaceID, float x, float y, float xscale, float yscale, float roomW, float roomH, uint32_t color, float alpha) {
    GLRenderer* gl = (GLRenderer*) renderer;

    if (0 > surfaceID || (uint32_t) surfaceID >= gl->surfaceCount) return;
    if (gl->surfaceTexture[surfaceID] == 0) return;

    GLuint texId = gl->surfaceTexture[surfaceID];
    int32_t texW = gl->surfaceWidth[surfaceID];
    int32_t texH = gl->surfaceHeight[surfaceID];

    float tileW = (float) texW * fabsf(xscale);
    float tileH = (float) texH * fabsf(yscale);

    drawTiled(
        gl,
        texId,
        x,
        y,
        tileW,
        tileH,
        true,
        true,
        roomW,
        roomH,
        0.0f,
        xscale * (float) texW,
        0.0f,
        yscale * (float) texH,
        0.0f,
        0.0f,
        1.0f,
        1.0f,
        color,
        alpha
    );
}

static int32_t glCreateSpriteFromSurface(Renderer* renderer, int32_t surfaceID, int32_t x, int32_t y, int32_t w, int32_t h, bool removeback, bool smooth, int32_t xorig, int32_t yorig) {
    // TODO: implement these
    (void)smooth;
    (void)removeback;
    GLRenderer* gl = (GLRenderer*) renderer;
    DataWin* dw = renderer->dataWin;

    if (0 >= w || 0 >= h) return -1;
    if (0 > surfaceID || (uint32_t) surfaceID >= gl->surfaceCount) return -1;
    if (gl->surfaces[surfaceID] == 0) return -1;

    // Flush any pending draws before reading pixels
    flushBatch(gl);

    glBindFramebuffer(GL_FRAMEBUFFER, gl->surfaces[surfaceID]);

    uint8_t* pixels = (uint8_t *)safeMalloc((size_t) w * (size_t) h * 4);
    if (pixels == nullptr) return -1;

    glReadPixels(x, y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels);

    // Create a new GL texture from the captured pixels
    GLuint newTexId;
    glGenTextures(1, &newTexId);
    glBindTexture(GL_TEXTURE_2D, newTexId);
#ifdef __SYMBIAN32__
    if (gl->textureFormat == GL_RGBA4) {
        GLint previousUnpackAlignment = 4;
        glGetIntegerv(GL_UNPACK_ALIGNMENT, &previousUnpackAlignment);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 2);
        uint16_t* rgba4444 = (uint16_t*)pixels;
        int n = w * h;
        for (int i = 0; i < n; i++) {
            rgba4444[i] = (((uint16_t)pixels[i * 4] >> 4) << 12) |
                          (((uint16_t)pixels[i * 4 + 1] >> 4) << 8) |
                          (((uint16_t)pixels[i * 4 + 2] >> 4) << 4) |
                          ((uint16_t)pixels[i * 4 + 3] >> 4);
        }
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_SHORT_4_4_4_4, pixels);
        glPixelStorei(GL_UNPACK_ALIGNMENT, previousUnpackAlignment);
    } else {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    }
#else
    glTexImage2D(GL_TEXTURE_2D, 0, gl->textureFormat, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
#endif
    GLCommon_applyTexFilter(renderer->texFilter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);

    free(pixels);

    // Find or allocate slots for texture page, TPAG, and sprite
    uint32_t pageId = findOrAllocTexturePageSlot(gl);
    gl->glTextures[pageId] = newTexId;
    gl->textureWidths[pageId] = w;
    gl->textureHeights[pageId] = h;
    gl->textureLoaded[pageId] = true;

    uint32_t tpagIndex = findOrAllocTpagSlot(dw, gl->originalTpagCount);
    TexturePageItem* tpag = &dw->tpag.items[tpagIndex];
    tpag->sourceX = 0;
    tpag->sourceY = 0;
    tpag->sourceWidth = (uint16_t) w;
    tpag->sourceHeight = (uint16_t) h;
    tpag->targetX = 0;
    tpag->targetY = 0;
    tpag->targetWidth = (uint16_t) w;
    tpag->targetHeight = (uint16_t) h;
    tpag->boundingWidth = (uint16_t) w;
    tpag->boundingHeight = (uint16_t) h;
    tpag->texturePageId = (int16_t) pageId;

    uint32_t spriteIndex = DataWin_allocSpriteSlot(dw, gl->originalSpriteCount);
    Sprite* sprite = &dw->sprt.sprites[spriteIndex];
    // name was set by DataWin_allocSpriteSlot ("__newsprite<N>"); don't overwrite it here
    sprite->width = (uint32_t) w;
    sprite->height = (uint32_t) h;
    sprite->originX = xorig;
    sprite->originY = yorig;
    sprite->textureCount = 1;
    sprite->tpagIndices = (int32_t *)safeMalloc(sizeof(int32_t));
    sprite->tpagIndices[0] = (int32_t) tpagIndex;
    sprite->maskCount = 0;
    sprite->masks = nullptr;

    logInfo("GL: Created dynamic sprite %u (%dx%d) from surface %d at (%d,%d)\n", spriteIndex, w, h, surfaceID, x, y);
    return (int32_t) spriteIndex;
}

static void glDeleteSprite(Renderer* renderer, int32_t spriteIndex) {
    GLRenderer* gl = (GLRenderer*) renderer;
    DataWin* dw = renderer->dataWin;

    if (0 > spriteIndex || dw->sprt.count <= (uint32_t) spriteIndex) return;

    // Refuse to delete original data.win sprites
    if (gl->originalSpriteCount > (uint32_t) spriteIndex) {
        logWarn("GL: Cannot delete data.win sprite %d\n", spriteIndex);
        return;
    }

    Sprite* sprite = &dw->sprt.sprites[spriteIndex];
    if (sprite->textureCount == 0) return; // already deleted

    // Clean up GL texture and TPAG entries owned by this sprite.
    // Slots with index >= originalTpagCount are dynamically allocated and ours to free.
    repeat(sprite->textureCount, i) {
        int32_t tpagIdx = sprite->tpagIndices[i];
        if (tpagIdx >= 0 && (uint32_t) tpagIdx >= gl->originalTpagCount) {
            TexturePageItem* tpag = &dw->tpag.items[tpagIdx];
            int16_t pageId = tpag->texturePageId;
            if (pageId >= 0 && gl->textureCount > (uint32_t) pageId) {
                glDeleteTextures(1, &gl->glTextures[pageId]);
                gl->glTextures[pageId] = 0;
            }
            // Mark TPAG slot as free for reuse
            tpag->texturePageId = -1;
        }
    }

    // Clear the sprite entry so it won't be drawn and can be reused. Preserve `name` across the memset: the slot is still in sprt.count and must keep a valid string for asset_get_index / name lookups.
    free(sprite->tpagIndices);
    const char* keepName = sprite->name;
    memset(sprite, 0, sizeof(Sprite));
    sprite->name = keepName;

    logInfo("GL: Deleted sprite %d\n", spriteIndex);
}

static BlendFactors glGpuGetBlendFactors(Renderer* renderer) {
    GLRenderer* gl = (GLRenderer*)renderer;
    BlendFactors ret;
    ret.src = gl->currentSFactor;
    ret.dst = gl->currentDFactor;
    ret.srcAlpha = gl->currentSFactorAlpha;
    ret.dstAlpha = gl->currentDFactorAlpha;
    return ret;
}

static int32_t glGpuGetBlendMode(Renderer* renderer) {
    GLRenderer* gl = (GLRenderer*) renderer;
    return gl->currentBlendMode;
}

static void glGpuSetBlendMode(Renderer* renderer, int32_t mode) {
    GLRenderer* gl = (GLRenderer*) renderer;
    if (mode == gl->currentBlendMode) return;
    flushBatch(gl);

    gl->currentBlendMode = mode;
    gl->currentSFactor = GLCommon_blendModeToSFactor(mode);
    gl->currentDFactor = GLCommon_blendModeToDFactor(mode);
    gl->currentSFactorAlpha = gl->currentSFactor;
    gl->currentDFactorAlpha = gl->currentDFactor;

    glBlendEquation(GLCommon_blendModeToEquation(mode));
    glBlendFunc(gl->currentSFactor, gl->currentDFactor);
}

static void glGpuSetBlendModeExt(Renderer* renderer, int32_t sfactor, int32_t dfactor, int32_t sfactor_alpha, int32_t dfactor_alpha) {
    GLRenderer* gl = (GLRenderer*) renderer;
    if (sfactor == gl->currentSFactor && dfactor == gl->currentDFactor && \
            sfactor_alpha == gl->currentSFactorAlpha && dfactor_alpha == gl->currentDFactorAlpha) return;
    flushBatch(gl);
    gl->currentBlendMode = bm_complex;
    gl->currentSFactor = sfactor;
    gl->currentDFactor = dfactor;
    gl->currentSFactorAlpha = sfactor_alpha;
    gl->currentDFactorAlpha = dfactor_alpha;

    glBlendFuncSeparate(
        GLCommon_blendFactorToGL(sfactor),
        GLCommon_blendFactorToGL(dfactor),
        GLCommon_blendFactorToGL(sfactor_alpha),
        GLCommon_blendFactorToGL(dfactor_alpha)
    );
}

static void glGpuSetBlendEnable(Renderer* renderer, bool enable) {
    GLRenderer* gl = (GLRenderer*) renderer;
    if (gl->blendEnable == enable) return;
    flushBatch(gl);
    enable ? glEnable(GL_BLEND) : glDisable(GL_BLEND);
    gl->blendEnable = enable;
}

static void glGpuSetTexFilter(Renderer* renderer, bool enable) {
    if (renderer->texFilter == enable) return;
    flushBatch((GLRenderer*) renderer);
    GLCommon_setTexFilter(renderer, enable);
}

static bool glGpuGetBlendEnable(Renderer* renderer) {
    GLRenderer* gl = (GLRenderer*) renderer;
    return gl->blendEnable;
}

static void glGpuSetAlphaTestEnable(Renderer* renderer, bool enable) {
    GLRenderer* gl = (GLRenderer*) renderer;
    if (gl->alphaTestEnable == enable) return;
    flushBatch(gl);
    gl->alphaTestEnable = enable;
    glShaderSettingsRefresh(renderer);
}

static bool glGpuGetAlphaTestEnable(Renderer* renderer) {
    GLRenderer* gl = (GLRenderer*) renderer;
    return gl->alphaTestEnable;
}

static void glGpuSetAlphaTestRef(Renderer* renderer, uint8_t ref) {
    GLRenderer* gl = (GLRenderer*) renderer;
    float refF = ref / 255.0f;
    if (gl->alphaTestRef == refF) return;
    flushBatch(gl);
    gl->alphaTestRef = refF;
    glShaderSettingsRefresh(renderer);
}

static void glGpuSetColorWriteEnable(Renderer* renderer, bool red, bool green, bool blue, bool alpha) {
    GLRenderer* gl = (GLRenderer*) renderer;
    if (gl->colorWriteR == red && gl->colorWriteG == green && gl->colorWriteB == blue && gl->colorWriteA == alpha) return;
    flushBatch(gl);
    gl->colorWriteR = red;
    gl->colorWriteG = green;
    gl->colorWriteB = blue;
    gl->colorWriteA = alpha;
    glColorMask(red, green, blue, alpha);
}

static void glGpuGetColorWriteEnable(Renderer* renderer, bool* red, bool* green, bool* blue, bool* alpha) {
    GLRenderer* gl = (GLRenderer*) renderer;
    *red = gl->colorWriteR;
    *green = gl->colorWriteG;
    *blue = gl->colorWriteB;
    *alpha = gl->colorWriteA;
}

#if MODERN_DESKTOP_D3D
static void glGpuSetFog(Renderer* renderer, bool enable, uint32_t color, float start, float end) {
    GLRenderer* gl = (GLRenderer*) renderer;
    GLModernRenderer* modernGl = (GLModernRenderer*) renderer;

    if (modernGl->fogEnable == enable && modernGl->fogColor == color && modernGl->fogStart == start && modernGl->fogEnd == end) return;
    flushBatch(gl);
    modernGl->fogEnable = enable;
    modernGl->fogColor = color;
    modernGl->fogStart = start;
    modernGl->fogEnd = end;
    glShaderSettingsRefresh(renderer);
}
#endif

static void glGpuGetFog(Renderer* renderer, bool* enable, uint32_t* color, float* start, float* end) {
    GLModernRenderer* modernGl = (GLModernRenderer*) renderer;

    *enable = modernGl->fogEnable;
    *color = modernGl->fogColor;
    *start = modernGl->fogStart;
    *end = modernGl->fogEnd;
}

static int32_t glShaderGetUniform(Renderer* renderer, int32_t shaderIndex, char* uniform) {
    GLModernRenderer* modernGl = (GLModernRenderer*) renderer;

    int32_t targetShader = (shaderIndex != -1) ? shaderIndex : renderer->currentShader;
    if (targetShader == -1) return -1;

    GMLShader* shader = &modernGl->gmlShaders[targetShader];
    if (!shader->compiled || shader->shaderId == 0) return -1;

    GLint loc = glGetUniformLocation(shader->shaderId, uniform);
    if (loc != -1) return loc;

    char arrayName[256];
    snprintf(arrayName, sizeof(arrayName), "%s[0]", uniform);
    return glGetUniformLocation(shader->shaderId, arrayName);
}

static GLenum glShaderGetUniformTypeByLocation(GMLShader* shader, int32_t location) {
    if (!shader || location == -1) return GL_NONE;
    for (uint32_t i = 0; i < shader->uniformCount; i++) {
        if (shader->uniforms[i].location == location) {
            return shader->uniforms[i].type;
        }
    }
    return GL_NONE;
}

static void glShaderSetUniformF(Renderer* renderer, int32_t handle, int32_t count, float value1, float value2, float value3, float value4) {
    GLModernRenderer* modernGl = (GLModernRenderer*) renderer;

    if (handle == -1 || renderer->currentShader == -1) return;

    GMLShader* shader = &modernGl->gmlShaders[renderer->currentShader];
    GLenum type = glShaderGetUniformTypeByLocation(shader, handle);

    switch (type) {
        case GL_FLOAT:      glUniform1f(handle, value1); break;
        case GL_FLOAT_VEC2: glUniform2f(handle, value1, value2); break;
        case GL_FLOAT_VEC3: glUniform3f(handle, value1, value2, value3); break;
        case GL_FLOAT_VEC4: glUniform4f(handle, value1, value2, value3, value4); break;
        case GL_INT:        glUniform1i(handle, (GLint)value1); break;
        case GL_INT_VEC2:   glUniform2i(handle, (GLint)value1, (GLint)value2); break;
        case GL_INT_VEC3:   glUniform3i(handle, (GLint)value1, (GLint)value2, (GLint)value3); break;
        case GL_INT_VEC4:   glUniform4i(handle, (GLint)value1, (GLint)value2, (GLint)value3, (GLint)value4); break;
        default:
            if (count == 1)      glUniform1f(handle, value1);
            else if (count == 2) glUniform2f(handle, value1, value2);
            else if (count == 3) glUniform3f(handle, value1, value2, value3);
            else if (count >= 4) glUniform4f(handle, value1, value2, value3, value4);
            break;
    }
}

static void glShaderSetUniformFArray(Renderer* renderer, int32_t handle, float* values, uint32_t count) {
    GLModernRenderer* modernGl = (GLModernRenderer*) renderer;

    if (handle == -1 || renderer->currentShader == -1 || values == NULL || count == 0) return;

    GMLShader* shader = &modernGl->gmlShaders[renderer->currentShader];
    GLenum type = glShaderGetUniformTypeByLocation(shader, handle);

    uint32_t vectorWidth = 1;
    switch (type) {
        case GL_FLOAT_VEC2: vectorWidth = 2; break;
        case GL_FLOAT_VEC3: vectorWidth = 3; break;
        case GL_FLOAT_VEC4: vectorWidth = 4; break;
        default: break;
    }
    float* paddedValues = nullptr;
    if (count % vectorWidth != 0) {
        uint32_t paddedCount = count + vectorWidth - count % vectorWidth;
        paddedValues = (float*) safeCalloc(paddedCount, sizeof(float));
        memcpy(paddedValues, values, count * sizeof(float));
        values = paddedValues;
        count = paddedCount;
    }

    switch (type) {
        case GL_FLOAT:      glUniform1fv(handle, count, values); break;
        case GL_FLOAT_VEC2: glUniform2fv(handle, count / 2, values); break;
        case GL_FLOAT_VEC3: glUniform3fv(handle, count / 3, values); break;
        case GL_FLOAT_VEC4: glUniform4fv(handle, count / 4, values); break;
        case GL_FLOAT_MAT2: glUniformMatrix2fv(handle, count / 4, GL_FALSE, values); break;
        case GL_FLOAT_MAT3: glUniformMatrix3fv(handle, count / 9, GL_FALSE, values); break;
        case GL_FLOAT_MAT4: glUniformMatrix4fv(handle, count / 16, GL_FALSE, values); break;
        default:            glUniform1fv(handle, count, values); break;
    }
    free(paddedValues);
}

static void glShaderSetUniformI(Renderer* renderer, int32_t handle, int32_t count, int32_t value1, int32_t value2, int32_t value3, int32_t value4) {
    GLModernRenderer* modernGl = (GLModernRenderer*) renderer;

    if (handle == -1 || renderer->currentShader == -1) return;

    GMLShader* shader = &modernGl->gmlShaders[renderer->currentShader];
    GLenum type = glShaderGetUniformTypeByLocation(shader, handle);

    switch (type) {
        case GL_INT: glUniform1i(handle, value1); break;
        case GL_INT_VEC2: glUniform2i(handle, value1, value2); break;
        case GL_INT_VEC3: glUniform3i(handle, value1, value2, value3); break;
        case GL_INT_VEC4: glUniform4i(handle, value1, value2, value3, value4); break;
        default:
            if (count == 1)      glUniform1i(handle, value1);
            else if (count == 2) glUniform2i(handle, value1, value2);
            else if (count == 3) glUniform3i(handle, value1, value2, value3);
            else if (count >= 4) glUniform4i(handle, value1, value2, value3, value4);
            break;
    }
}

static int32_t glShaderGetSamplerIndex(Renderer* renderer, int32_t shaderIndex, char* uniform) {
    GLModernRenderer* modernGl = (GLModernRenderer*) renderer;
    GMLShader* shader = &modernGl->gmlShaders[shaderIndex];

    repeat(shader->uniformCount, b) {
        if (strcmp(shader->uniforms[b].name, uniform) == 0) {
            return shader->uniforms[b].samplerSlot;
        }
    }

    fprintf(stderr, "GL: Sampler Index %s not found for shader %d!\n", uniform, shaderIndex);
    return -1;
}

static uint32_t glSpriteGetTexture(Renderer* renderer, int32_t tpagIndex) {
    GLRenderer* gl = (GLRenderer*) renderer;
    TexturePageItem* tpag;
    GLuint texId;
    int32_t texW, texH;
    if (!resolveSpriteTexture(gl, tpagIndex, &tpag, &texId, &texW, &texH)) return 0;
    return (uint32_t) (tpagIndex + 1);
}

// Decode a texture handle produced by glSpriteGetTexture (sprite/tpag) or glSurfaceGetTexture (surface)
// back into its GL id and pixel size. *outTpag is set to NULL for surface handles (no tpag sub-region).
// Returns false for the 0 ("no texture") handle or an unresolvable one.
static bool glResolveTextureHandle(GLRenderer* gl, uint32_t texHandle, TexturePageItem** outTpag, GLuint* outTexId, int32_t* outTexW, int32_t* outTexH) {
    if (texHandle == 0) return false;
    if (texHandle & GL_SURFACE_TEXTURE_FLAG) {
        uint32_t sid = texHandle & ~GL_SURFACE_TEXTURE_FLAG;
        if (sid >= gl->surfaceCount || gl->surfaceTexture[sid] == 0) return false;
        if (outTpag) *outTpag = nullptr;
        *outTexId = gl->surfaceTexture[sid];
        *outTexW = gl->surfaceWidth[sid];
        *outTexH = gl->surfaceHeight[sid];
        return true;
    }
    return resolveSpriteTexture(gl, (int32_t) texHandle - 1, outTpag, outTexId, outTexW, outTexH);
}

// surface_get_texture: returns a handle that texture_get_texel_*/texture_get_uvs/texture_set_stage resolve.
static uint32_t glSurfaceGetTexture(Renderer* renderer, int32_t surfaceID) {
    GLRenderer* gl = (GLRenderer*) renderer;
    if (surfaceID < 0 || (uint32_t) surfaceID >= gl->surfaceCount) return 0;
    if (gl->surfaceTexture[surfaceID] == 0) return 0;
    return GL_SURFACE_TEXTURE_FLAG | (uint32_t) surfaceID;
}

static void glTextureSetStage(Renderer* renderer, int32_t slot, uint32_t texHandle) {
    GLRenderer* gl = (GLRenderer*) renderer;
    GLModernRenderer* modernGl = (GLModernRenderer*) gl;

    if (slot < 0) {
        logWarn("GL: Invalid Texture Stage\n");
        return;
    }
    TexturePageItem* tpag;
    GLuint texID = 0;
    int32_t texW, texH;
    glResolveTextureHandle(gl, texHandle, &tpag, &texID, &texW, &texH);
    if (slot == 0) {
        modernGl->currentTextureId = texID;
    }
    if (slot > MAX_TEXTURE_STAGES) {
        logWarn("GL: Texture Stage Higher Than Max\n");
        return;
    }
    glActiveTexture(GL_TEXTURE0 + slot);
    glBindTexture(GL_TEXTURE_2D, texID);
    glActiveTexture(GL_TEXTURE1);

}

// Look up a texture's pixel size from the renderer's own tables.
MAYBE_UNUSED static bool lookupTextureSize(GLRenderer* gl, uint32_t texID, int32_t* outW, int32_t* outH) {
    repeat(gl->textureCount, i) {
        if (gl->textureLoaded[i] && gl->glTextures[i] == (GLuint) texID) {
            *outW = gl->textureWidths[i];
            *outH = gl->textureHeights[i];
            return true;
        }
    }

    repeat(gl->textureCount, i) {
        if (gl->surfaceTexture[i] == (GLuint) texID) {
            *outW = gl->surfaceWidth[i];
            *outH = gl->surfaceHeight[i];
            return true;
        }
    }

    return false;
}

static float glTextureGetTexelWidth(Renderer* renderer, uint32_t texHandle) {
    GLRenderer* gl = (GLRenderer*) renderer;
    TexturePageItem* tpag;
    GLuint texId;
    int32_t width = 0, height = 0;
    if (!glResolveTextureHandle(gl, texHandle, &tpag, &texId, &width, &height) || 0 >= width) return 1.0f;
    return 1.0f / (float) width;
}

static float glTextureGetTexelHeight(Renderer* renderer, uint32_t texHandle) {
    GLRenderer* gl = (GLRenderer*) renderer;
    TexturePageItem* tpag;
    GLuint texId;
    int32_t width = 0, height = 0;
    if (!glResolveTextureHandle(gl, texHandle, &tpag, &texId, &width, &height) || 0 >= height) return 1.0f;
    return 1.0f / (float) height;
}

static bool glTextureGetUVs(Renderer* renderer, uint32_t texHandle, float* outUVs) {
    GLRenderer* gl = (GLRenderer*) renderer;
    TexturePageItem* tpag;
    GLuint texId;
    int32_t width = 0, height = 0;
    if (!glResolveTextureHandle(gl, texHandle, &tpag, &texId, &width, &height) || 0 >= width || 0 >= height) return false;
    // Surface handles cover the whole texture (no tpag sub-region).
    if (tpag == nullptr) {
        outUVs[0] = 0.0f; outUVs[1] = 0.0f; outUVs[2] = 1.0f; outUVs[3] = 1.0f;
        return true;
    }
    float divW = 1.0f / (float) width;
    float divH = 1.0f / (float) height;
    outUVs[0] = (float) tpag->sourceX * divW;                              // left
    outUVs[1] = (float) tpag->sourceY * divH;                             // top
    outUVs[2] = outUVs[0] + (float) tpag->sourceWidth * divW;            // right
    outUVs[3] = outUVs[1] + (float) tpag->sourceHeight * divH;           // bottom
    return true;
}

static bool glShaderIsCompiled(Renderer* renderer, int32_t shaderID) {
    GLRenderer* gl = (GLRenderer*) renderer;
    GLModernRenderer* modernGl = (GLModernRenderer*) renderer;
    
    DataWin* dw = gl->base.dataWin;
    if (0 > shaderID || (uint32_t) shaderID >= dw->shdr.count) return false;
    return modernGl->gmlShaders[shaderID].compiled;
}

static bool glShadersSupported(void) {
    return true;
}

static void glSetMatrix(Renderer* renderer, int32_t matrixType, Matrix4f matrix) {
    if (memcmp(&renderer->gmlMatrices[matrixType], &matrix, sizeof(Matrix4f)) == 0) return;
    flushBatch((GLRenderer*)renderer);

    renderer->gmlMatrices[matrixType] = matrix;
    //yeah just recalculate everything when we change a matrix
    //TODO LATR: only allow these 3 to be changed directly, other ones should only be allowed to be calculated by the rest of the function
    Matrix4f world = renderer->gmlMatrices[MATRIX_WORLD];
    Matrix4f view = renderer->gmlMatrices[MATRIX_VIEW];
    Matrix4f projection = renderer->gmlMatrices[MATRIX_PROJECTION];

    Matrix4f worldView;
    Matrix4f_multiply(&worldView, &view, &world);

    Matrix4f worldViewProjection;
    Matrix4f_multiply(&worldViewProjection, &projection, &worldView);

    renderer->gmlMatrices[MATRIX_WORLD_VIEW] = worldView;
    renderer->gmlMatrices[MATRIX_WORLD_VIEW_PROJECTION] = worldViewProjection;


    glShaderSettingsRefresh(renderer);
}

// ===[ Vtable ]===

static RendererVtable glVtable;

// ===[ Public API ]===

Renderer* GLRenderer_create(void) {
    GLModernRenderer* modernGl = (GLModernRenderer *)safeCalloc(1, sizeof(GLModernRenderer));
    GLRenderer* gl = &modernGl->base;
    gl->glMode = GL_MODE_MODERN;
    
    Renderer* base = &gl->base;
    base->vtable = &glVtable;
    
    glVtable.init = glInit;
    glVtable.destroy = glDestroy;
    glVtable.beginFrame = glBeginFrame;
    glVtable.endFrameInit = glEndFrameInit;
    glVtable.endFrameEnd = glEndFrameEnd;
    glVtable.beginView = glBeginView;
    glVtable.endView = glEndView;
    glVtable.applyProjection = glApplyProjection;
    glVtable.beginGUI = glBeginGUI;
    glVtable.setGuiProjection = glSetGuiProjection;
    glVtable.endGUI = glEndGUI;
    glVtable.drawSprite = glDrawSprite;
    glVtable.drawSpritePos = glDrawSpritePos;
    glVtable.drawSpritePart = glDrawSpritePart;
    glVtable.drawSpritePartColor = glDrawSpritePartColor;
    glVtable.drawRectangle = glDrawRectangle;
    glVtable.drawRectangleColor = glDrawRectangleColor;
    glVtable.drawLine = glDrawLine;
    glVtable.drawLineColor = glDrawLineColor;
    glVtable.drawTriangle = glDrawTriangle;
    glVtable.drawVertexBuffer = glDrawVertexBuffer;
    glVtable.drawText = glDrawText;
    glVtable.drawTextColor = glDrawTextColor;
    glVtable.drawTextUI = glDrawTextUI;
    glVtable.primitiveBegin = glPrimitiveBegin;
    glVtable.primitiveBeginTexture = glPrimitiveBeginTexture;
    glVtable.primitiveEnd = glPrimitiveEnd;
    glVtable.drawVertex = glDrawVertex;
    glVtable.flush = glRendererFlush;
    glVtable.clearScreen = glClearScreen;
    glVtable.createSpriteFromSurface = glCreateSpriteFromSurface;
    glVtable.deleteSprite = glDeleteSprite;
    glVtable.gpuGetBlendFactors = glGpuGetBlendFactors;
    glVtable.gpuGetBlendMode = glGpuGetBlendMode;
    glVtable.gpuSetBlendMode = glGpuSetBlendMode;
    glVtable.gpuSetBlendModeExt = glGpuSetBlendModeExt;
    glVtable.gpuSetBlendEnable = glGpuSetBlendEnable;
    glVtable.gpuSetTexFilter = glGpuSetTexFilter;
    glVtable.gpuSetAlphaTestEnable = glGpuSetAlphaTestEnable;
    glVtable.gpuGetAlphaTestEnable = glGpuGetAlphaTestEnable;
    glVtable.gpuSetAlphaTestRef = glGpuSetAlphaTestRef;
    glVtable.gpuSetColorWriteEnable = glGpuSetColorWriteEnable;
    glVtable.gpuGetColorWriteEnable = glGpuGetColorWriteEnable;
    glVtable.gpuGetBlendEnable = glGpuGetBlendEnable;
    glVtable.drawTile = nullptr;
    glVtable.drawSpriteTiled = glDrawSpriteTiled;
    glVtable.createSurface = glCreateSurface;
    glVtable.surfaceExists = glSurfaceExists;
    glVtable.setRenderTarget = glSetRenderTarget;
    glVtable.ensureApplicationSurface = glEnsureApplicationSurface;
    glVtable.surfaceCopy = glSurfaceCopy;
    glVtable.surfaceGetPixels = glSurfaceGetPixels;
    glVtable.surfaceSetPixels = GLCommon_surfaceSetPixels;
    glVtable.surfaceUploadPixels = GLCommon_surfaceUploadPixels;
    glVtable.getSurfaceWidth = glGetSurfaceWidth;
    glVtable.getSurfaceHeight = glGetSurfaceHeight;
    glVtable.drawSurface = glDrawSurface;
    glVtable.drawSurfaceColor = glDrawSurfaceColor;
    glVtable.drawSurfaceTiled = glDrawSurfaceTiled;
    glVtable.surfaceResize = glSurfaceResize;
    glVtable.surfaceFree = glSurfaceFree;
    glVtable.gpuSetShader = glGpuSetShader,
    glVtable.gpuResetShader = glGpuResetShader,
    glVtable.shaderGetUniform = glShaderGetUniform,
    glVtable.shaderSetUniformF = glShaderSetUniformF,
    glVtable.shaderSetUniformFArray = glShaderSetUniformFArray,
    glVtable.shaderSetUniformI = glShaderSetUniformI,
    glVtable.spriteGetTexture = glSpriteGetTexture,
    glVtable.surfaceGetTexture = glSurfaceGetTexture,
    glVtable.textureGetTexelWidth = glTextureGetTexelWidth,
    glVtable.textureGetTexelHeight = glTextureGetTexelHeight,
    glVtable.textureGetUVs = glTextureGetUVs,
    glVtable.shaderGetSamplerIndex = glShaderGetSamplerIndex,
    glVtable.textureSetStage = glTextureSetStage,
    glVtable.shaderIsCompiled = glShaderIsCompiled,
    glVtable.shadersSupported = glShadersSupported,
#if MODERN_DESKTOP_D3D
    glVtable.gpuSetFog = glGpuSetFog;
    glVtable.gpuGetFog = glGpuGetFog;
    glVtable.setMatrix = glSetMatrix,
    glVtable.setDepthState = glSetDepthState;
    glVtable.clearDepth = glClearDepthBuffer;
#endif

    base->drawColor = 0xFFFFFF; // white (BGR)
    base->drawAlpha = 1.0f;
    base->drawFont = -1;
    base->drawHalign = 0;
    base->drawValign = 0;
    base->circlePrecision = 24;
    base->currentShader = -1;
    base->cameraCurrent = 0;

    return (Renderer*) modernGl;
}
