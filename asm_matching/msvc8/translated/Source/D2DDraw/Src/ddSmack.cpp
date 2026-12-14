// The DirectDraw renderer's video playback: Smacker cutscenes and Bink movies. The original
// compiled it as an object of its own after ddDebugFont: CloseSmacker and DecodeSmacker pass
// `.\Src\ddSmack.cpp` (006de20c) to the allocator, its strings follow ddDebugFont's in .rdata,
// and its data is a .bss block of its own (008815b0..008816d7) after ddDebugFont's.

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

namespace D2DDraw { namespace Renderer { namespace DirectDraw {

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

}}} // namespace D2DDraw::Renderer::DirectDraw