/**
 * Auto-generated global data definitions
 * Binary: Game.exe
 */

#include "Source/D2OpenGL/Src/globals.h"
#include "Source/MacSpecific/Source/CD2Textures/CD2Textures.h"
#include "Source/D2OpenGL/Src/COGLAGPTextures.h"
#include "Source/D2OpenGL/Src/COGLTextures.h"
#include "Source/D2OpenGL/Src/oglCore.h"


// =============================================================================
// Initialized data (arrays, structs, tables)
// =============================================================================

uint64_t gqwDoubleOneOver65536 = 0x3ef0000000000000; D2_GLOBAL_GUARD(gqwDoubleOneOver65536, "DAT_00334b80"); // 1.14d mac: 00334b80

float FLOAT_ARRAY_00334be0[2] = { 0.0, 160 }; D2_GLOBAL_GUARD(FLOAT_ARRAY_00334be0, "FLOAT_ARRAY_00334be0");

int INT_ARRAY_ARRAY_00334be8[2][10] = {
    {
        0x0,
        0x1,
        0x3,
        0x4,
        0x6,
        0x7,
        0x9,
        0xa,
        0xc,
        0xd
    },
    {
        0x1,
        0x2,
        0x4,
        0x5,
        0x7,
        0x8,
        0xa,
        0xb,
        0xd,
        0xe
    }
}; D2_GLOBAL_GUARD(INT_ARRAY_ARRAY_00334be8, "INT_ARRAY_ARRAY_00334be8");

int INT_ARRAY_00334c70[6] = { 0x200, 0x800, 0x800, 0x100, 0x100, 0x40 }; D2_GLOBAL_GUARD(INT_ARRAY_00334c70, "INT_ARRAY_00334c70");

uint64_t gqwDoubleTwoPow52 = 0x4330000000000000; D2_GLOBAL_GUARD(gqwDoubleTwoPow52, "DAT_00335278"); // 1.14d mac: 00335278

#if !defined(_WIN32) && D2_MAC_CARBON
#include "Source/D2OpenGL/Src/oglMac.h"
#include "Source/D2OpenGL/Src/oglSmack.h"
#include "Source/D2OpenGL/Src/oglPerspective.h"
#include "Source/D2OpenGL/Src/oglVertex.h"
#include "Source/D2OpenGL/Src/oglFloorCache.h"
#include "Source/D2OpenGL/Src/oglSprite.h"
#include "Source/D2OpenGL/Src/oglDebugFont.h"
#include "Source/D2OpenGL/Src/oglEngine.h"
namespace D2OpenGL {
namespace Renderer {
// 1.14d mac: 003ce6ec
// The renderer's function table, the one slot the Mac D2gfx selects for mode 5 (g_apMacRenderers): the
// 57 entry points in the order D2gfx calls them.
void* OpenGLFunctionTable[57] = {
    (void*)&D2OpenGL::oglCore::OGL_Initialize,
    (void*)&D2OpenGL::oglCore::OGL_InitPerspective,
    (void*)&D2OpenGL::oglCore::OGL_Release,
    (void*)&D2OpenGL::oglCore::OGL_CreateWindow,
    (void*)&D2OpenGL::oglCore::OGL_DestroyWindow,
    (void*)&D2OpenGL::oglCore::OGL_PauseSurface,
    (void*)&D2OpenGL::oglCore::OGL_BeginScene,
    (void*)&D2OpenGL::oglCore::OGL_EndScene1,
    (void*)&D2OpenGL::oglCore::OGL_EndScene2,
    (void*)&D2OpenGL::oglCore::OGL_ResizeWindow,
    (void*)&D2OpenGL::oglCore::OGL_GetBackBuffer,
    (void*)&D2OpenGL::oglMac::OGL_MacClampMouseEvent,
    (void*)&D2OpenGL::oglMac::OGL_MacGlobalToLocal,
    (void*)&D2OpenGL::oglMac::OGL_MacLocalToGlobal,
    (void*)&D2OpenGL::oglMac::OGL_ActivateWindow,
    (void*)&D2OpenGL::oglMac::OGL_SetOption,
    (void*)&D2OpenGL::oglCore::OGL_BeginCutScene,
    (void*)&D2OpenGL::oglCore::OGL_PlayCutScene,
    (void*)&D2OpenGL::oglCore::OGL_CheckCutScene,
    (void*)&D2OpenGL::oglSmack::OGL_DecodeSmacker,
    (void*)&D2OpenGL::oglSmack::OGL_PlayerSmacker,
    (void*)&D2OpenGL::oglSmack::OGL_CloseSmacker,
    (void*)&D2OpenGL::oglCore::OGL_GetRenderStatistics,
    (void*)&D2OpenGL::oglCore::OGL_GetScreenSize,
    (void*)&D2OpenGL::oglCore::OGL_UpdateScaleFactor,
    (void*)&D2OpenGL::oglCore::OGL_SetGamma,
    (void*)&D2OpenGL::oglCore::OGL_CheckGamma,
    (void*)&D2OpenGL::oglPerspective::OGL_SetPerspectiveScale,
    (void*)&D2OpenGL::oglPerspective::OGL_AdjustPerspectivePosition,
    (void*)&D2OpenGL::oglPerspective::OGL_PerspectiveScalePosition,
    (void*)&D2OpenGL::oglPerspective::OGL_SetDefaultPerspectiveFactor,
    (void*)&D2OpenGL::oglCore::OGL_SetPalette,
    (void*)&D2OpenGL::oglCore::OGL_SetPaletteTable,
    (void*)&D2OpenGL::oglVertex::OGL_SetGlobalLight,
    (void*)&D2OpenGL::oglFloorCache::OGL_DrawGroundTile,
    (void*)&D2OpenGL::oglSprite::OGL_DrawPerspectiveImage,
    (void*)&D2OpenGL::oglSprite::OGL_DrawImage,
    (void*)&D2OpenGL::oglSprite::OGL_DrawShiftedImage,
    (void*)&D2OpenGL::oglSprite::OGL_DrawVerticalCropImage,
    (void*)&D2OpenGL::oglSprite::OGL_DrawShadow,
    (void*)&D2OpenGL::oglSprite::OGL_DrawImageFast,
    (void*)&D2OpenGL::oglSprite::OGL_DrawClippedImage,
    (void*)&D2OpenGL::oglVertex::OGL_DrawWallTile,
    (void*)&D2OpenGL::oglVertex::OGL_DrawTransWallTile,
    (void*)&D2OpenGL::oglVertex::OGL_DrawShadowTile,
    (void*)&D2OpenGL::oglEngine::OGL_DrawRect,
    (void*)&D2OpenGL::oglEngine::OGL_DrawRectEx,
    (void*)&D2OpenGL::oglEngine::OGL_DrawSolidRect,
    (void*)&D2OpenGL::oglEngine::OGL_DrawSolidSquare,
    (void*)&D2OpenGL::oglEngine::OGL_DrawSolidRectEx,
    (void*)&D2OpenGL::oglEngine::OGL_DrawSolidRectAlpha,
    (void*)&D2OpenGL::oglEngine::OGL_DrawLine,
    (void*)&D2OpenGL::oglEngine::OGL_ClearScreen,
    (void*)&D2OpenGL::oglDebugFont::OGL_DrawString,
    (void*)&D2OpenGL::oglDebugFont::OGL_DrawLight,
    (void*)&D2OpenGL::oglSprite::OGL_DebugFillBackBuffer,
    (void*)&D2OpenGL::oglCore::OGL_ClearCaches,
};
}  // namespace Renderer
}  // namespace D2OpenGL
#endif

D2OGLCutsceneCapStrc D2OGLCutsceneCapStrc_ARRAY_003ce7d0[3] = {
    {
        /* .eCap = */ 0x84f5,
        /* .bSaved = */ 0x0,
        /* .bWanted = */ 0x0,
        /* .pad_0x6 = */ { '\x00', '\x00' }
    },
    {
        /* .eCap = */ 0xbc0,
        /* .bSaved = */ 0x0,
        /* .bWanted = */ 0x0,
        /* .pad_0x6 = */ { '\x00', '\x00' }
    },
    {
        /* .eCap = */ 0xde1,
        /* .bSaved = */ 0x0,
        /* .bWanted = */ 0x1,
        /* .pad_0x6 = */ { '\x00', '\x00' }
    }
}; D2_GLOBAL_GUARD(D2OGLCutsceneCapStrc_ARRAY_003ce7d0, "D2OGLCutsceneCapStrc_ARRAY_003ce7d0");

D2OGLWallCornerStrc D2OGLWallCornerStrc_ARRAY_ARRAY_003ce7fc[10][6] = {
    {},
    {
        {
            /* .nX = */ 0x0,
            /* .nY = */ 0x5,
            /* .nZ = */ -0x28
        },
        {
            /* .nX = */ 0x0,
            /* .nY = */ 0x3,
            /* .nZ = */ -0x38
        },
        {
            /* .nX = */ 0x0,
            /* .nY = */ 0x1,
            /* .nZ = */ -0x48
        },
        {
            /* .nX = */ 0x0,
            /* .nY = */ -0x1,
            /* .nZ = */ -0x58
        },
        {
            /* .nX = */ 0x0,
            /* .nY = */ -0x3,
            /* .nZ = */ -0x68
        },
        {
            /* .nX = */ 0x0,
            /* .nY = */ -0x5,
            /* .nZ = */ -0x78
        }
    },
    {
        {
            /* .nX = */ -0x5,
            /* .nY = */ 0x0,
            /* .nZ = */ -0x78
        },
        {
            /* .nX = */ -0x3,
            /* .nY = */ 0x0,
            /* .nZ = */ -0x68
        },
        {
            /* .nX = */ -0x1,
            /* .nY = */ 0x0,
            /* .nZ = */ -0x58
        },
        {
            /* .nX = */ 0x1,
            /* .nY = */ 0x0,
            /* .nZ = */ -0x48
        },
        {
            /* .nX = */ 0x3,
            /* .nY = */ 0x0,
            /* .nZ = */ -0x38
        },
        {
            /* .nX = */ 0x5,
            /* .nY = */ 0x0,
            /* .nZ = */ -0x28
        }
    },
    {
        {
            /* .nX = */ 0x0,
            /* .nY = */ 0x5,
            /* .nZ = */ -0x28
        },
        {
            /* .nX = */ 0x0,
            /* .nY = */ 0x3,
            /* .nZ = */ -0x38
        },
        {
            /* .nX = */ 0x0,
            /* .nY = */ 0x1,
            /* .nZ = */ -0x48
        },
        {
            /* .nX = */ 0x1,
            /* .nY = */ 0x0,
            /* .nZ = */ -0x48
        },
        {
            /* .nX = */ 0x3,
            /* .nY = */ 0x0,
            /* .nZ = */ -0x38
        },
        {
            /* .nX = */ 0x5,
            /* .nY = */ 0x0,
            /* .nZ = */ -0x28
        }
    },
    {
        {
            /* .nX = */ -0x5,
            /* .nY = */ 0x0,
            /* .nZ = */ -0x78
        },
        {
            /* .nX = */ -0x3,
            /* .nY = */ 0x0,
            /* .nZ = */ -0x68
        },
        {
            /* .nX = */ -0x1,
            /* .nY = */ 0x0,
            /* .nZ = */ -0x58
        },
        {
            /* .nX = */ 0x0,
            /* .nY = */ -0x1,
            /* .nZ = */ -0x58
        },
        {
            /* .nX = */ 0x0,
            /* .nY = */ -0x3,
            /* .nZ = */ -0x68
        },
        {
            /* .nX = */ 0x0,
            /* .nY = */ -0x5,
            /* .nZ = */ -0x78
        }
    },
    {
        {
            /* .nX = */ 0x0,
            /* .nY = */ 0x5,
            /* .nZ = */ -0x28
        },
        {
            /* .nX = */ 0x0,
            /* .nY = */ 0x3,
            /* .nZ = */ -0x38
        },
        {
            /* .nX = */ 0x0,
            /* .nY = */ 0x1,
            /* .nZ = */ -0x48
        },
        {
            /* .nX = */ 0x1,
            /* .nY = */ 0x0,
            /* .nZ = */ -0x48
        },
        {
            /* .nX = */ 0x3,
            /* .nY = */ 0x0,
            /* .nZ = */ -0x38
        },
        {
            /* .nX = */ 0x5,
            /* .nY = */ 0x0,
            /* .nZ = */ -0x28
        }
    },
    {
        {
            /* .nX = */ 0x5,
            /* .nY = */ 0xa,
            /* .nZ = */ 0x28
        },
        {
            /* .nX = */ 0x5,
            /* .nY = */ 0x8,
            /* .nZ = */ 0x18
        },
        {
            /* .nX = */ 0x5,
            /* .nY = */ 0x6,
            /* .nZ = */ 0x8
        },
        {
            /* .nX = */ 0x5,
            /* .nY = */ 0x4,
            /* .nZ = */ -0x8
        },
        {
            /* .nX = */ 0x5,
            /* .nY = */ 0x2,
            /* .nZ = */ -0x18
        },
        {
            /* .nX = */ 0x5,
            /* .nY = */ 0x0,
            /* .nZ = */ -0x28
        }
    },
    {
        {
            /* .nX = */ 0x0,
            /* .nY = */ 0x5,
            /* .nZ = */ -0x28
        },
        {
            /* .nX = */ 0x2,
            /* .nY = */ 0x5,
            /* .nZ = */ -0x18
        },
        {
            /* .nX = */ 0x4,
            /* .nY = */ 0x5,
            /* .nZ = */ -0x8
        },
        {
            /* .nX = */ 0x6,
            /* .nY = */ 0x5,
            /* .nZ = */ 0x8
        },
        {
            /* .nX = */ 0x8,
            /* .nY = */ 0x5,
            /* .nZ = */ 0x18
        },
        {
            /* .nX = */ 0xa,
            /* .nY = */ 0x5,
            /* .nZ = */ 0x28
        }
    },
    {
        {
            /* .nX = */ 0x0,
            /* .nY = */ 0x5,
            /* .nZ = */ -0x28
        },
        {
            /* .nX = */ 0x2,
            /* .nY = */ 0x5,
            /* .nZ = */ -0x18
        },
        {
            /* .nX = */ 0x4,
            /* .nY = */ 0x5,
            /* .nZ = */ -0x8
        },
        {
            /* .nX = */ 0x5,
            /* .nY = */ 0x4,
            /* .nZ = */ -0x8
        },
        {
            /* .nX = */ 0x5,
            /* .nY = */ 0x2,
            /* .nZ = */ -0x18
        },
        {
            /* .nX = */ 0x5,
            /* .nY = */ 0x0,
            /* .nZ = */ -0x28
        }
    },
    {
        {
            /* .nX = */ 0x5,
            /* .nY = */ 0xa,
            /* .nZ = */ 0x28
        },
        {
            /* .nX = */ 0x5,
            /* .nY = */ 0x8,
            /* .nZ = */ 0x18
        },
        {
            /* .nX = */ 0x5,
            /* .nY = */ 0x6,
            /* .nZ = */ 0x8
        },
        {
            /* .nX = */ 0x6,
            /* .nY = */ 0x5,
            /* .nZ = */ 0x8
        },
        {
            /* .nX = */ 0x8,
            /* .nY = */ 0x5,
            /* .nZ = */ 0x18
        },
        {
            /* .nX = */ 0xa,
            /* .nY = */ 0x5,
            /* .nZ = */ 0x28
        }
    }
}; D2_GLOBAL_GUARD(D2OGLWallCornerStrc_ARRAY_ARRAY_003ce7fc, "D2OGLWallCornerStrc_ARRAY_ARRAY_003ce7fc");

CD2TexturesVtable CD2TexturesVtable_003e26d8 = {
    /* .~CD2Textures = */ &D2OpenGL::CD2Textures::_CD2Textures,
    /* .~CD2Textures_D0 = */ &D2OpenGL::CD2Textures::_CD2Textures_D0,
    /* .CreateTexture = */ &D2OpenGL::CD2Textures::CreateTexture,
    /* .EndFrame = */ &D2OpenGL::CD2Textures::EndFrame,
    /* .GetFreeMemory = */ &D2OpenGL::CD2Textures::GetFreeMemory,
    /* .UploadTexture = */ (UploadTexture_fn)&D2OpenGL::__cxa_pure_virtual,
    /* .ReleaseTexture = */ (ReleaseTexture_fn)&D2OpenGL::__cxa_pure_virtual,
    /* .BindTexture = */ (BindTexture_fn)&D2OpenGL::__cxa_pure_virtual,
    /* .IsTextureBound = */ (IsTextureBound_fn)&D2OpenGL::__cxa_pure_virtual,
    /* .ConvertPixels = */ (ConvertPixels_fn)&D2OpenGL::__cxa_pure_virtual
}; D2_GLOBAL_GUARD(CD2TexturesVtable_003e26d8, "CD2TexturesVtable_003e26d8");

COGLTexturesVtable COGLTexturesVtable_003e2878 = {
    /* .~COGLTextures = */ &D2OpenGL::COGLTextures::_COGLTextures,
    /* .~COGLTextures_D0 = */ &D2OpenGL::COGLTextures::_COGLTextures_D0,
    /* .CreateTexture = */ &D2OpenGL::CD2Textures::CreateTexture,
    /* .EndFrame = */ &D2OpenGL::CD2Textures::EndFrame,
    /* .GetFreeMemory = */ &D2OpenGL::CD2Textures::GetFreeMemory,
    /* .UploadTexture = */ (UploadTexture_fn)&D2OpenGL::COGLTextures::UploadTexture,
    /* .ReleaseTexture = */ (ReleaseTexture_fn)&D2OpenGL::COGLTextures::ReleaseTexture,
    /* .BindTexture = */ (BindTexture_fn)&D2OpenGL::COGLTextures::BindTexture,
    /* .IsTextureBound = */ (IsTextureBound_fn)&D2OpenGL::COGLTextures::IsTextureBound,
    /* .ConvertPixels = */ (ConvertPixels_fn)&D2OpenGL::COGLTextures::ConvertPixels
}; D2_GLOBAL_GUARD(COGLTexturesVtable_003e2878, "COGLTexturesVtable_003e2878");

COGLAGPTexturesVtable COGLAGPTexturesVtable_003e28b8 = {
    /* .~COGLAGPTextures = */ &D2OpenGL::COGLAGPTextures::_COGLAGPTextures,
    /* .~COGLAGPTextures_D0 = */ &D2OpenGL::COGLAGPTextures::_COGLAGPTextures_D0,
    /* .CreateTexture = */ (CreateTexture_fn)&D2OpenGL::COGLAGPTextures::CreateTexture,
    /* .EndFrame = */ (EndFrame_fn)&D2OpenGL::COGLAGPTextures::EndFrame,
    /* .GetFreeMemory = */ &D2OpenGL::CD2Textures::GetFreeMemory,
    /* .UploadTexture = */ (UploadTexture_fn)&D2OpenGL::COGLAGPTextures::UploadTexture,
    /* .ReleaseTexture = */ (ReleaseTexture_fn)&D2OpenGL::COGLAGPTextures::ReleaseTexture,
    /* .BindTexture = */ (BindTexture_fn)&D2OpenGL::COGLAGPTextures::BindTexture,
    /* .IsTextureBound = */ (IsTextureBound_fn)&D2OpenGL::COGLAGPTextures::IsTextureBound,
    /* .ConvertPixels = */ (ConvertPixels_fn)&D2OpenGL::COGLAGPTextures::ConvertPixels
}; D2_GLOBAL_GUARD(COGLAGPTexturesVtable_003e28b8, "COGLAGPTexturesVtable_003e28b8");













void* PTR_PTR_003961e0 = (void*)&D2OpenGL::PTR_DAT_00397abc; D2_GLOBAL_GUARD(PTR_PTR_003961e0, "PTR_PTR_003961e0");

void* PTR_LAB_003961ec = (void*)&D2OpenGL::MACCURSOR_HideDisplayCursor; D2_GLOBAL_GUARD(PTR_LAB_003961ec, "PTR_LAB_003961ec");

void* PTR_MACCURSOR_ShowDisplayCursor_003961f0 = (void*)&D2OpenGL::MACCURSOR_ShowDisplayCursor; D2_GLOBAL_GUARD(PTR_MACCURSOR_ShowDisplayCursor_003961f0, "PTR_MACCURSOR_ShowDisplayCursor_003961f0");

void* PTR_LAB_003961f4 = (void*)&D2OpenGL::MACCURSOR_InitCursor; D2_GLOBAL_GUARD(PTR_LAB_003961f4, "PTR_LAB_003961f4");

void* PTR____stack_chk_guard_003961fc = (void*)&D2OpenGL::__stack_chk_guard; D2_GLOBAL_GUARD(PTR____stack_chk_guard_003961fc, "PTR____stack_chk_guard_003961fc");

BINKSNDSYSOPEN * PTR_BINK_OpenSoundManager_00396374 = (BINKSNDSYSOPEN*)&D2OpenGL::BinkOpenDirectSound; D2_GLOBAL_GUARD(PTR_BINK_OpenSoundManager_00396374, "PTR_BINK_OpenSoundManager_00396374");

BOOL * PTR_BOOL_00396380 = &BOOL_005c8a68; D2_GLOBAL_GUARD(PTR_BOOL_00396380, "PTR_BOOL_00396380");

D2GfxSettingsStrc * * PTR_PTR_00396384 = &gptGfxOptions; D2_GLOBAL_GUARD(PTR_PTR_00396384, "PTR_PTR_00396384");

BOOL * PTR_BOOL_00396390 = &BOOL_005e9e30; D2_GLOBAL_GUARD(PTR_BOOL_00396390, "PTR_BOOL_00396390");

BOOL * PTR_BOOL_0039639c = &BOOL_005c8a64; D2_GLOBAL_GUARD(PTR_BOOL_0039639c, "PTR_BOOL_0039639c");

BYTE * * * PTR_PTR_003963a0 = &gptPalTables; D2_GLOBAL_GUARD(PTR_PTR_003963a0, "PTR_PTR_003963a0");

int * PTR_INT_003963a4 = &INT_005e9e24; D2_GLOBAL_GUARD(PTR_INT_003963a4, "PTR_INT_003963a4");

int * PTR_INT_003963a8 = &INT_005e9e28; D2_GLOBAL_GUARD(PTR_INT_003963a8, "PTR_INT_003963a8");

int * PTR_INT_003963ac = &INT_005eabe4; D2_GLOBAL_GUARD(PTR_INT_003963ac, "PTR_INT_003963ac");

CD2Textures * * PTR_PTR_003963b0 = &gpTextures; D2_GLOBAL_GUARD(PTR_PTR_003963b0, "PTR_PTR_003963b0");

// =============================================================================
// Initialized scalars
// =============================================================================

uint32_t gdwFloatOneOver256 = 0x3b800000; D2_GLOBAL_GUARD(gdwFloatOneOver256, "DAT_00326eac"); // 1.14d mac: 00326eac
uint32_t gdwFloat80 = 0x42a00000; D2_GLOBAL_GUARD(gdwFloat80, "DAT_0032718c"); // 1.14d mac: 0032718c
uint32_t gdwFloatOne = 0x3f800000; D2_GLOBAL_GUARD(gdwFloatOne, "DAT_00327b60"); // 1.14d mac: 00327b60
uint32_t gdwFloatHalf = 0x3f000000; D2_GLOBAL_GUARD(gdwFloatHalf, "DAT_00327b64"); // 1.14d mac: 00327b64
float gfConst128 = 128; D2_GLOBAL_GUARD(gfConst128, "gfConst128");
uint32_t gdwFloat256 = 0x43800000; D2_GLOBAL_GUARD(gdwFloat256, "DAT_00334b68"); // 1.14d mac: 00334b68
uint32_t gdwFloat10 = 0x41200000; D2_GLOBAL_GUARD(gdwFloat10, "DAT_00334b6c"); // 1.14d mac: 00334b6c
uint32_t gdwFloat160 = 0x43200000; D2_GLOBAL_GUARD(gdwFloat160, "DAT_00334bd0"); // 1.14d mac: 00334bd0
uint32_t gdwFloatMinus160 = -0x3ce00000; D2_GLOBAL_GUARD(gdwFloatMinus160, "DAT_00334bd4"); // 1.14d mac: 00334bd4
uint32_t gdwFloat47 = 0x423c0000; D2_GLOBAL_GUARD(gdwFloat47, "DAT_00334bd8"); // 1.14d mac: 00334bd8
int INT_ARRAY_ARRAY_00334be8_0__1_[2][10] = {}; D2_GLOBAL_GUARD(INT_ARRAY_ARRAY_00334be8_0__1_, "INT_ARRAY_ARRAY_00334be8_0__1_");
int INT_ARRAY_ARRAY_00334be8_1__0_[2][10] = {}; D2_GLOBAL_GUARD(INT_ARRAY_ARRAY_00334be8_1__0_, "INT_ARRAY_ARRAY_00334be8_1__0_");
int INT_ARRAY_ARRAY_00334be8_1__1_[2][10] = {}; D2_GLOBAL_GUARD(INT_ARRAY_ARRAY_00334be8_1__1_, "INT_ARRAY_ARRAY_00334be8_1__1_");
