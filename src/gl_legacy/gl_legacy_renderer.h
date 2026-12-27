#ifndef _BS_GL_LEGACY_RENDERER_H_
#define _BS_GL_LEGACY_RENDERER_H_

#include "common.h"
#include "gl_common.h"
#include "renderer.h"
#include "runner.h"

#ifdef PLATFORM_PS3
#include "ps3gl.h"
#include "rsxutil.h"
#elif PLATFORM_VITA
#include <vitaGL.h>
#else
#include <glad/glad.h>
#endif

typedef struct {
    GLRenderer base; // Must be first field for struct embedding

    int32_t primitiveCapacity;
    GLuint* surfaceDepth;
    GLuint* primitiveTextures; // Isolated TPAG regions for legacy repeating UVs.
    uint32_t primitiveTextureCount;
    bool depthTest, depthWrite, cull;
    bool guiActive, savedDepthTest, savedDepthWrite, savedCull;
    Matrix4f savedGUIWorld;

    // True if the GPU doesn't support NPOT textures (GL < 2.0), requiring
    // FBO color-attachment textures to have power-of-two dimensions.
    bool needsPOT;

    bool fogEnable;
    uint32_t fogColor; // BGR
    float fogStart, fogEnd;
} GLLegacyRenderer;

bool GLLegacyRenderer_ensureTextureLoaded(GLRenderer* gl, uint32_t pageId);
Renderer* GLLegacyRenderer_create(void);

#endif /* _BS_GL_LEGACY_RENDERER_H_ */
