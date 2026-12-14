// The DirectDraw renderer's video playback: Smacker cutscenes and Bink movies. The original
// compiled it as an object of its own after ddDebugFont: CloseSmacker and DecodeSmacker pass
// `.\Src\ddSmack.cpp` (006de20c) to the allocator, its strings follow ddDebugFont's in .rdata,
// and its data is a .bss block of its own (008815b0..008816d7) after ddDebugFont's. The tile
// entry points at its head (00512f90..00513325) are part of the same run of code and have no
// data of their own.

#include "Source/D2DDraw/DDrawInterfaces.h"
#include "Source/D2DDraw/Renderer/DirectDraw.h"
#include "Source/D2CMP/D2CMP.h"
#include "Source/D2Client/D2GfxSettingsStrc.h"
#include "Source/D2Client/Engine/Gfx.h"
#include "Source/D2Client/Game/Draw.h"
#include "Source/D2DDraw/Src/ddSprite.h"
#include "Source/D2Direct3D/Renderer/Direct3D.h"
#include "Source/D2Gdi/D2Gdi.h"
#include "Source/D2Multi/Src/ChatDlg.h"
#include "Source/D2Sound/D2Sound.h"
#include "Source/Fog/Fog.h"
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2gfx/D2gfx.public.h"
#include "Source/D2Headers/d2_platform.h"
#include "Source/D2Client/UI/Help.data.h"
#include "Source/D2DDraw/Renderer/DirectDraw.data.h"

static_assert(sizeof(void*) != 4 || sizeof(DDSURFACEDESC) == 0x6c, "DDSURFACEDESC: dwSize and the clear after it must be the 0x6c bytes 1.14d uses");

#define DEFAULT_SECURITY_COOKIE 0xBB40E64E

#ifndef D2_FREE_AT
#define D2_FREE_AT(p, szFile, nLine) Fog::Memory::FreeClientMemory((p), (szFile), (nLine), 0)
#endif

#ifndef D2_ALLOC_AT
#define D2_ALLOC_AT(size, szFile, nLine) Fog::Memory::AllocClientMemory((size), (szFile), (nLine), 0)
#endif

uint8_t gaSmackerPaletteRemap[256] = {0}; D2_GLOBAL_GUARD(gaSmackerPaletteRemap, "gaSmackerPaletteRemap");
static void * gpSmackerImageBuffer = 0; D2_STATIC_GUARD(gpSmackerImageBuffer, "gpSmackerImageBuffer");
uint32_t gbSmackerPaletteDirty = 0; D2_GLOBAL_GUARD(gbSmackerPaletteDirty, "gbSmackerPaletteDirty");
static uint32_t gnBinkDDrawYOffset = 0; D2_STATIC_GUARD(gnBinkDDrawYOffset, "gnBinkDDrawYOffset");
static uint32_t gnBinkDDrawXOffset = 0; D2_STATIC_GUARD(gnBinkDDrawXOffset, "gnBinkDDrawXOffset");
static BINK * gpBinkVideoDirectDraw = 0; D2_STATIC_GUARD(gpBinkVideoDirectDraw, "gpBinkVideoDirectDraw");
static uint32_t gnBinkDDrawSurfaceType = 0; D2_STATIC_GUARD(gnBinkDDrawSurfaceType, "gnBinkDDrawSurfaceType");
static uint32_t g_bBinkDDrawVideoQuitRequested = 0; D2_STATIC_GUARD(g_bBinkDDrawVideoQuitRequested, "g_bBinkDDrawVideoQuitRequested");

namespace D2DDraw { namespace Renderer { namespace DirectDraw {

BOOL __fastcall DrawShadowTile(D2TileLibraryEntryStrc * pTile, int32_t nPosX, int32_t nPosY, int32_t nDrawMode, int32_t nScreenPanels) {
    BOOL bAnyDrawn = 0;
    if (D2CMP::SRC::SpriteCache::AllocEntry(pTile, 1, 0)) {
      int nClipLeft = -0x20;
      int nClipRight = RENDERER_nWindowWidth;
      const int nClipBottom = RENDERER_nWindowHeight + 0x20;
      switch (nScreenPanels) {
        case 1:
          nClipRight -= RENDERER_nWindowWidth / 2;
          break;
        case 2:
          nClipLeft = RENDERER_nWindowWidth / 2 - 0x20;
          break;
      }

      for (int i = 0; i < pTile->nSubTiles; i++) {
        D2GroundSubTileStrc* pSubTile = &pTile->pSubTiles[i];
        const int nSubtileX = pSubTile->nOffsetX + nPosX;
        const int nSubtileY = pTile->pSubTiles[i].nOffsetY + nPosY;
        if (nSubtileX >= nClipLeft && nSubtileX < nClipRight && nSubtileY >= -0x20 && nSubtileY < nClipBottom) {
          bAnyDrawn = 1;
          if (AreBlendedShadowsEnabled()) {
            D2GfxRendereInitFunctionsStrc->nfpDrawBlendedVisTile(pTile->pSubTiles[i].pPixelData, nSubtileX, nSubtileY, 0xc0);
          } else {
            D2GfxRendereInitFunctionsStrc->nfpDrawVisTile(pTile->pSubTiles[i].pPixelData, nSubtileX, nSubtileY);
          }
        }
      }
    }

    return bAnyDrawn;
}

BOOL __fastcall DrawTransWallTile(D2TileLibraryEntryStrc * pTile, int32_t nPosX, int32_t nPosY, D2GfxLightStrc * pLight, int32_t nScreenPanels, int32_t nAlpha) {
    BOOL bAnyDrawn = 0;
    if (D2CMP::SRC::SpriteCache::AllocEntry(pTile, 1, 0)) {
      int nClipLeft = -0x20;
      int nClipRight = RENDERER_nWindowWidth;
      const int nClipBottom = RENDERER_nWindowHeight + 0x20;
      switch (nScreenPanels) {
        case 1:
          nClipRight -= RENDERER_nWindowWidth / 2;
          break;
        case 2:
          nClipLeft = RENDERER_nWindowWidth / 2 - 0x20;
          break;
      }

      for (int i = 0; i < pTile->nSubTiles; i++) {
        const int nSubtileX = pTile->pSubTiles[i].nOffsetX + nPosX;
        const int nSubtileY = pTile->pSubTiles[i].nOffsetY + nPosY;
        if (nSubtileX >= nClipLeft && nSubtileX < nClipRight && nSubtileY >= -0x20 && nSubtileY < nClipBottom) {
          const int nLightIndex = pTile->pSubTiles[i].nOffsetX >> 5;
          D2GroundSubTileStrc* pSubTile = i + pTile->pSubTiles; // steer-ok: placement kept from the matching body
          int32_t aCornerLight[4];
          bAnyDrawn = 1;
          aCornerLight[0] = pLight[nLightIndex].nIntensity;
          aCornerLight[3] = pLight[nLightIndex].nIntensity;
          aCornerLight[1] = pLight[nLightIndex + 1].nIntensity;
          aCornerLight[2] = pLight[nLightIndex + 1].nIntensity;
          D2GfxRendereInitFunctionsStrc->nfpDrawRoofTile(pSubTile->pPixelData, nSubtileX, nSubtileY, aCornerLight, (uint8_t)nAlpha);
        }
      }
    }

    return bAnyDrawn;
}

BOOL __fastcall DrawWallTile(D2TileLibraryEntryStrc * pTile, int32_t nPosX, int32_t nPosY, D2GfxLightStrc * pLight, int32_t nScreenPanels) {
    BOOL bAnyDrawn = 0;
    if (D2CMP::SRC::SpriteCache::AllocEntry(pTile, 1, 0)) {
      int nClipLeft = -0x20;
      int nClipRight = RENDERER_nWindowWidth;
      const int nClipBottom = RENDERER_nWindowHeight + 0x20;
      switch (nScreenPanels) {
        case 1:
          nClipRight -= RENDERER_nWindowWidth / 2;
          break;
        case 2:
          nClipLeft = RENDERER_nWindowWidth / 2 - 0x20;
          break;
      }

      for (int i = 0; i < pTile->nSubTiles; i++) {
        const int nSubtileX = pTile->pSubTiles[i].nOffsetX + nPosX;
        const int nSubtileY = pTile->pSubTiles[i].nOffsetY + nPosY;
        if (nSubtileX >= nClipLeft && nSubtileX < nClipRight && nSubtileY >= -0x20 && nSubtileY < nClipBottom) {
          const int nLightIndex = pTile->pSubTiles[i].nOffsetX >> 5;
          D2GroundSubTileStrc* pSubTile = i + pTile->pSubTiles; // steer-ok: placement kept from the matching body
          int32_t aCornerLight[4];
          aCornerLight[3] = aCornerLight[0] = pLight[nLightIndex].nIntensity;
          aCornerLight[2] = aCornerLight[1] = pLight[nLightIndex + 1].nIntensity;
          bAnyDrawn = 1;
          D2GfxRendereInitFunctionsStrc->nfpDrawWallTile(pSubTile->pPixelData, nSubtileX, nSubtileY, aCornerLight);
        }
      }
    }

    return bAnyDrawn;
}

void __fastcall DrawGroundTile(D2TileLibraryEntryStrc * pTile, D2GfxLightExStrc * pLight, int32_t nPosX, int32_t nPosY, int32_t nWorldXpos, int32_t nWorldYpos, BYTE nAlpha, int32_t nScreenPanels, void * pTileData) {
    if (D2CMP::SRC::SpriteCache::AllocEntry(pTile, 1, 0)) {
      nPosX -= 0x50;
      switch (nScreenPanels) {
        case 1:
          nPosX -= RENDERER_nWindowWidth / 4;
          break;
        case 2:
          nPosX += RENDERER_nWindowWidth / 4;
          break;
      }

      D2GfxRendereInitFunctionsStrc->nfpDrawGroundTile(pTile, nPosX, nPosY, pLight);
    }
}

// @sourcefile .\Src\ddSmack.cpp
void __fastcall CloseSmacker(D2SmackerContextStrc * pContext) {
    if (gpSmackerImageBuffer) {
      D2_FREE_AT(gpSmackerImageBuffer, ".\\Src\\ddSmack.cpp", 0xf0);
      gpSmackerImageBuffer = 0;
    }
    if (!(pContext->eMode == 's' && pContext->hSmack)) {
      return;
    }

    SmackClose(pContext->hSmack);
    pContext->hSmack = 0;
}

// DirectDraw renderer internal helpers for sprite visibility testing, clip rect computation, debug font rendering, shadow quality query, pixel/line drawing primitives, and smacker video frame blitting.
static void __stdcall sBlitSmackerFrame(D2SmackerContextStrc * pDestRect, int32_t nWidth, int32_t nHeight)
{
    uint8_t* pPixelSrc;
    int32_t nPixelCount;
    int32_t nRowsLeft = nHeight;
    if (!gpSmackerImageBuffer) {
      return;
    }

    uint8_t* nDestOffset = gpRenderBackBufferBits + (pDestRect->nY - nHeight) * RENDERER_nWindowWidth + pDestRect->nX;
    uint8_t* pCurrentSrc = (uint8_t*)gpSmackerImageBuffer;
    while (nRowsLeft) {
      nRowsLeft--;
      pPixelSrc = pCurrentSrc;
      if (nWidth) {
        nPixelCount = nWidth;
        do {
          nPixelCount--;
          pPixelSrc[(intptr_t)nDestOffset - (intptr_t)pCurrentSrc] = gaSmackerPaletteRemap[*pPixelSrc];
          pPixelSrc++;
        } while (nPixelCount);
      }

      nDestOffset += RENDERER_nWindowWidth;
      pCurrentSrc += nWidth;
    }
}

// @sourcefile .\Src\ddSmack.cpp
void __fastcall DecodeSmacker(char * szSmacker, D2SmackerContextStrc * pBuffer, int32_t nVersion) {
    void* nResult;
    void* pImageBuffer;
    uint32_t bLoaded;
    uint8_t aPaletteRgb[1024];
    uint32_t nImageHeight;
    uint32_t nBitDepth;
    uint32_t nImageWidth;
    DWORD nFileSize;
    int bDecoded;
    int nColorIdx;
    void* pVersion;
    pBuffer->eMode = (char)nVersion;
    if ((char)nVersion != 'p') {
      if ((char)nVersion != 's') {
        return;
      }
      if (pBuffer->hSmack) {
        return;
      }

      nResult = (void*)SmackOpen(szSmacker, 0xfe000, -1);
      pBuffer->hSmack = nResult;
      if (nResult) {
        pImageBuffer = D2_ALLOC_AT((int)((Smack*)nResult)->Width * (int)((Smack*)nResult)->Height, ".\\Src\\ddSmack.cpp", 0x42);
        gpSmackerImageBuffer = pImageBuffer;
        memset(pImageBuffer, 0, (int)((Smack*)nResult)->Width * (int)((Smack*)nResult)->Height);
        SmackToBuffer(pBuffer->hSmack, 0, 0, ((Smack*)nResult)->Width, ((Smack*)nResult)->Height, pImageBuffer, 0);
        gbSmackerPaletteDirty = 0;
        return;
      }
    } else {
      uint8_t byPaletteIndex;
      gpSmackerImageBuffer = D2_ALLOC_AT(0x6db0, ".\\Src\\ddSmack.cpp", 0x53);
      memset(gpSmackerImageBuffer, 0, 0x6db0);
      pVersion = 0;
      nFileSize = 0;
      bLoaded = Storm::Source::SFile::SFileLoadFileEx(nullptr, szSmacker, &pVersion, &nFileSize, 0, 3, (LPOVERLAPPED)0x0);
      if (bLoaded && pVersion) {
        bDecoded = Storm::Source::SBMP::SBmpDecodeImage(2, pVersion, nFileSize, aPaletteRgb, (uint8_t*)gpSmackerImageBuffer, 0x6db0, &nImageHeight, &nImageWidth, &nBitDepth);
        Storm::Source::SMem::SMemFree(pVersion, ".\\Src\\ddSmack.cpp", 0x78, 0);
        if (bDecoded && nImageHeight == 0x1d4 && nImageWidth == 0x3c && nBitDepth == 8) {
          nColorIdx = 0;
          do {
            byPaletteIndex = D2CMP::Draw::FindNearestPaletteIndex((LPPALETTEENTRY)gaDirectDrawDitherPaletteRemap, 0x100, (uint32_t)aPaletteRgb[nColorIdx * 4], (uint32_t)aPaletteRgb[nColorIdx * 4 + 1], (uint32_t)aPaletteRgb[nColorIdx * 4 + 2]);
            gaSmackerPaletteRemap[nColorIdx] = byPaletteIndex;
            nColorIdx++;
          } while (nColorIdx < 0x100);

          return;
        }
      }
    }
    if (gpSmackerImageBuffer) {
      D2_FREE_AT(gpSmackerImageBuffer, ".\\Src\\ddSmack.cpp", 0xf0);
      gpSmackerImageBuffer = 0;
    }
    if (!(pBuffer->eMode == 's' && pBuffer->hSmack)) {
      return;
    }

    SmackClose(pBuffer->hSmack);
    pBuffer->hSmack = 0;
}

void __fastcall PlayerSmacker(D2SmackerContextStrc * pContext) {
    uint8_t byPaletteIndex;
    int nWaitResult;
    uint8_t* pPaletteEntry;
    void* nSmackHandle;
    if (pContext->eMode != 'p') {
      if (pContext->eMode == 's' && (nSmackHandle = pContext->hSmack , nSmackHandle != 0)) {
        nWaitResult = SmackWait(nSmackHandle);
        if (!nWaitResult) {
          if (!gnGlideWindowHandle) {
            return;
          }
          if (((Smack*)nSmackHandle)->NewPalette) {
            nWaitResult = 0;
            pPaletteEntry = ((Smack*)nSmackHandle)->Palette + 1;
            do {
              byPaletteIndex = D2CMP::Draw::FindNearestPaletteIndex((LPPALETTEENTRY)gaDirectDrawDitherPaletteRemap, 0x100, (uint32_t)pPaletteEntry[-1], (uint32_t)*pPaletteEntry, (uint32_t)pPaletteEntry[1]);
              gaSmackerPaletteRemap[nWaitResult] = byPaletteIndex;
              nWaitResult++;
              pPaletteEntry += 3;
            } while (nWaitResult < 0x100);

            gbSmackerPaletteDirty = 1;
          }

          SmackDoFrame(nSmackHandle);
          if ((int)((Smack*)nSmackHandle)->FrameNum == (int)((Smack*)nSmackHandle)->Frames) {
            DirectDraw::CloseSmacker(pContext);
          } else {
            SmackNextFrame(nSmackHandle);
          }
        }
        if (!gnRenderState && gbSmackerPaletteDirty) {
          sBlitSmackerFrame(pContext, (int32_t)((Smack*)nSmackHandle)->Width, (int32_t)((Smack*)nSmackHandle)->Height);
        }
      }
    } else {
      if (!gnRenderState) {
        sBlitSmackerFrame(pContext, 0x1d4, 0x3c);
        return;
      }
    }
}

void __stdcall BinkDrawVideoFrame() {
    DDSURFACEDESC nDDSurfDescSize;
    if (!gnGlideWindowHandle) {
      return;
    }

    BinkDoFrame(gpBinkVideoDirectDraw);
    if (!RENDERER_SelectedRendererCore) {
      Fog::Src::ErrorManager::UnrecoverableInternalErrorHalt("", Fog::Src::ErrorManager::GetInstructionPointer(), 0x42);
      exit(-1);
    }

    /* LPCRITICAL_SECTION lpCriticalSection for EnterCriticalSection */ EnterCriticalSection(&RENDERER_SelectedRendererCore->sLock);
    nDDSurfDescSize.dwSize = sizeof(nDDSurfDescSize);
    memset(&nDDSurfDescSize.dwFlags, 0, sizeof(nDDSurfDescSize) - sizeof(nDDSurfDescSize.dwSize));
    HRESULT hLockResult = gpDDrawPrimarySurface->Lock(nullptr, &nDDSurfDescSize, 0x21, (HANDLE)0x0);
    if (!hLockResult) {
      BinkCopyToBuffer(gpBinkVideoDirectDraw, nDDSurfDescSize.lpSurface, nDDSurfDescSize.lPitch, gpBinkVideoDirectDraw->Height, gnBinkDDrawXOffset, gnBinkDDrawYOffset, gnBinkDDrawSurfaceType);
      gpDDrawPrimarySurface->Unlock((LPVOID)0x0);
    }

    /* LPCRITICAL_SECTION lpCriticalSection for LeaveCriticalSection */ LeaveCriticalSection(&RENDERER_SelectedRendererCore->sLock);
    if (gpBinkVideoDirectDraw->FrameNum == gpBinkVideoDirectDraw->Frames) {
      g_bBinkDDrawVideoQuitRequested = 1;
      return;
    }

    BinkNextFrame(gpBinkVideoDirectDraw);
}

void __fastcall BinkPlayVideoFile(char * szFileName, int32_t nParam, fnBinkFrameCallback pfnFrameCallback) {
    // Static local variables (originally global data)
    static uint32_t gbBinkDDrawVideoExitRequested; D2_STATIC_GUARD_BSS(gbBinkDDrawVideoExitRequested, "D2DDraw::Renderer::DirectDraw::BinkPlayVideoFile::gbBinkDDrawVideoExitRequested");
    static unsigned int gdwBinkVideoLastClickTick; D2_STATIC_GUARD_BSS(gdwBinkVideoLastClickTick, "D2DDraw::Renderer::DirectDraw::BinkPlayVideoFile::gdwBinkVideoLastClickTick");

    uint32_t nOpenFlags;
    tagMSG msgPeek;
    HANDLE pFileHandle;
    int bClickedToSkip;
    bClickedToSkip = 0;
    g_bBinkDDrawVideoQuitRequested = 0;
    if (!(!gpBinkVideoDirectDraw && !gnRenderState)) {
      return;
    }

    gnBinkDDrawSurfaceType = BinkDDSurfaceType(gpDDrawPrimarySurface);
    BinkSetSoundSystem(BinkOpenDirectSound, 0);
    uint32_t nFileOpenMode;
    nFileOpenMode = 4;
    BOOL bDirectCommand;
    bDirectCommand = Fog::Source::SFile::GetUseDirectCommand();
    if (bDirectCommand) {
      nFileOpenMode = 5;
    }

    Storm::Source::SFile::SFileOpenFileEx(nullptr, szFileName, nFileOpenMode, &pFileHandle);
    if (pFileHandle) {
      DWORD dwEndTick;
      nOpenFlags = 0x800000;
      switch (nParam) {
        case 1:
          {
            nOpenFlags = 0x30800000;
            break;
          }
        case 2:
          {
            nOpenFlags = 0x10800000;
            break;
          }
        case 3:
          {
            nOpenFlags = 0x40800000;
            break;
          }
      }

      gpBinkVideoDirectDraw = (BINK*)BinkOpen(pFileHandle, nOpenFlags);
      if (!gpBinkVideoDirectDraw) {
        /* HANDLE hObject for CloseHandle */ CloseHandle(pFileHandle);
      } else {
        gnBinkDDrawXOffset = RENDERER_nWindowWidth - gpBinkVideoDirectDraw->Width >> 1;
        if (gnBinkDDrawXOffset & 3) {
          gnBinkDDrawXOffset = (gnBinkDDrawXOffset | 3) + 1;
        }

        gnBinkDDrawYOffset = RENDERER_nWindowHeight - gpBinkVideoDirectDraw->Height >> 1;
        dwEndTick = GetTickCount() + 500;
        while ((!g_bBinkDDrawVideoQuitRequested || GetTickCount() < dwEndTick) && !gnRenderState) {
          if (pfnFrameCallback) {
            (*pfnFrameCallback)();
          }
          if (bClickedToSkip) {
            break;
          }

          /* UINT wRemoveMsg for PeekMessageA */ /* UINT wMsgFilterMax for PeekMessageA */ /* UINT wMsgFilterMin for PeekMessageA */ /* HWND hWnd for PeekMessageA */ /* LPMSG lpMsg for PeekMessageA */ if (PeekMessageA(&msgPeek, (HWND)0x0, 0, 0, 1)) {
            switch (msgPeek.message) {
              case 0x12:
                g_bBinkDDrawVideoQuitRequested = 1;
                gbBinkDDrawVideoExitRequested = 1;
                break;
              case 0x102:
              case 0x201:
              case 0x204:
              case 0x207:
                bClickedToSkip = 1;
                gdwBinkVideoLastClickTick = GetTickCount();
                break;
            }

            /* MSG * lpMsg for TranslateMessage */ TranslateMessage(&msgPeek);
            /* MSG * lpMsg for DispatchMessageA */ DispatchMessageA(&msgPeek);
          } else {
            if (!BinkWait(gpBinkVideoDirectDraw)) {
              BinkDrawVideoFrame();
            } else {
              /* DWORD dwMilliseconds for Sleep */ Sleep(1);
            }
          }
        }

        if (gpBinkVideoDirectDraw) {
          D2Sound::Src::D2SoundSmp::SetGlobalVolume(0);
          BinkClose(gpBinkVideoDirectDraw);
          /* HANDLE hObject for CloseHandle */ CloseHandle(pFileHandle);
          D2Sound::Src::D2SoundSmp::SetGlobalVolume(0xff);
          gpBinkVideoDirectDraw = 0;
        }
        if (!gbBinkDDrawVideoExitRequested) {
          return;
        }

        exit(-1);
      }
    }
    if (!gpBinkVideoDirectDraw) {
      return;
    }

    BinkClose(gpBinkVideoDirectDraw);
    gpBinkVideoDirectDraw = 0;
}

}}} // namespace D2DDraw::Renderer::DirectDraw