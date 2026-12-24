// oglSdl.cpp - the D2OpenGL renderer's display, window, context and swap on Win32Posix and SDL3:
// the Win32Posix build's (D2_BACKEND_POSIX) bodies of the OpenGLMac* functions that oglMac.cpp
// keeps for the Carbon build and for the Win32/WGL restoration.
//
// Ours, not reconstructed: no Mac build has an SDL renderer. The 1.14d Mac renderer looks its
// resolution up in a display mode table the Mac shell fills through SetOption 2 and 3
// (unknown_display.cpp), switches the display to it, captures the displays and opens a full
// screen AGL context, or its own Carbon window when windowed. None of that has a place here:
// the Mac shell is not part of this build, so that table stays empty (which is why the Carbon
// path, reached from here, asked for a 0x0 mode and failed), and the game window is D2gfx's,
// sized by D2gfx for the resolution (D2GfxCreateWindow, ResizeWindow).
//
// Windowed (-w, SetOption 8 non-zero) the game window is a plain SDL window at 640x480 or
// 800x600. Full screen (the default) the resolution is recorded as the display mode, as the
// Windows renderers set it: Win32Posix never switches the hardware, it shows the game's popup,
// which now covers that reported screen, as an SDL desktop-fullscreen window, and the client
// keeps the game's size. Either way the GL context is an SDL one on the game window (OpenGL 2.1
// in the compatibility profile, the renderer being fixed-function), and a frame is presented
// with SDL_GL_SwapWindow.
//
// The renderer draws 640x480 or 800x600 under its own gluOrtho2D, into a framebuffer object
// of that size, so the frame is the game's pixels whatever the window. At the swap that
// frame is scaled into where Win32Posix puts the client in the window's drawable
// (Win32Posix_GetViewport: centred, high-DPI pixels, letterboxed), as Win32Posix's scaling
// setting asks (Win32Posix_GetScaleMode): sharp blits it nearest-neighbour into a second
// framebuffer of the largest whole multiple that fits and that one linear into the viewport;
// integer blits it nearest-neighbour into the viewport, a whole multiple then; smooth blits it
// linear. A GL with no framebuffer objects draws straight into the viewport instead, linear
// as the renderer's own texture filters leave it. Either way the rectangle follows the window
// when it is resized or goes full screen.
//
// The renderer textures through the fixed-function pipeline (GL_TEXTURE_2D or
// GL_TEXTURE_RECTANGLE, GL_MODULATE, the alpha test). Some GLs cannot: virgl, the virtio GPU
// of a Linux guest under Parallels on Apple silicon, drops every draw whose shader takes a
// texture coordinate through the fixed-function varyings (gl_TexCoord), which is every
// fixed-function textured draw, so the frame stays black; a shader with its own varyings
// draws. Under such a GL a GLSL 1.20 program stands in for that pipeline: it takes the same
// vertex, colour and texture coordinate, and does what the renderer asks of it - the
// projection, the texture of the target enabled modulated by the colour, the alpha test.
// The renderer's glEnable, glDisable and glAlphaFunc (MacSdkOnWin32.h) keep it in step. It
// is used on virgl, or as D2_OPENGL_SHADER asks (1 always, 0 never).
//
// Win32Posix build only.
#if !defined(_WIN32) && D2_BACKEND_POSIX

#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

#include "Source/D2Headers/d2_platform.h"
#include "Source/D2OpenGL/Src/MacSdkOnWin32.h"
#include "Source/D2OpenGL/Src/globals.h"
#include "Source/D2OpenGL/Src/oglMac.h"
#include "Source/D2OpenGL/Src/oglSdl.h"
#include "Source/D2gfx/Src/D2GFX.h"
#include "Source/Fog/Src/LogManager.h"

namespace D2OpenGL::oglMac {

namespace {

using Fog::Src::LogManager::LogFileWriteStringToFile;

// ChangeDisplaySettingsA's flag and the DEVMODEA fields set (winuser.h, wingdi.h).
enum : DWORD {
    kCdsFullscreen = 0x00000004,
    kDmPelsWidth = 0x00080000,
    kDmPelsHeight = 0x00100000,
};

// The framebuffer-object names (glext.h, ARB_framebuffer_object and its EXT forms).
enum : GLenum {
    kGlFramebuffer = 0x8D40,
    kGlReadFramebuffer = 0x8CA8,
    kGlDrawFramebuffer = 0x8CA9,
    kGlRenderbuffer = 0x8D41,
    kGlColorAttachment0 = 0x8CE0,
    kGlFramebufferComplete = 0x8CD5,
    kGlRgba8 = 0x8058,
};

// The framebuffer-object entry points, from SDL_GL_GetProcAddress once a context is current.
struct SdlGlFbo {
    void (*pfnGenFramebuffers)(GLsizei, GLuint *);
    void (*pfnDeleteFramebuffers)(GLsizei, const GLuint *);
    void (*pfnBindFramebuffer)(GLenum, GLuint);
    GLenum (*pfnCheckFramebufferStatus)(GLenum);
    void (*pfnGenRenderbuffers)(GLsizei, GLuint *);
    void (*pfnDeleteRenderbuffers)(GLsizei, const GLuint *);
    void (*pfnBindRenderbuffer)(GLenum, GLuint);
    void (*pfnRenderbufferStorage)(GLenum, GLenum, GLsizei, GLsizei);
    void (*pfnFramebufferRenderbuffer)(GLenum, GLenum, GLenum, GLuint);
    void (*pfnBlitFramebuffer)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum);
    bool bReady;
};

// A colour-only framebuffer of one size.
struct SdlGlTarget {
    GLuint hFramebuffer;
    GLuint hColor;
    int nWidth, nHeight;
};

SdlGlFbo gtSdlGlFbo;
SdlGlTarget gtSdlGlScene;     // the renderer's frame, at its own size
SdlGlTarget gtSdlGlPrescaled; // sharp: the frame at a whole multiple

SDL_Window * gpSdlGlWindow;   // the game window the context is on
SDL_GLContext ghSdlGlContext;
// The viewport last set, in the drawable's bottom-up pixels: x, y, width, height.
int gaSdlGlViewport[4];

template <typename Fn> void sSdlGlProc(Fn * ppfn, const char * szName, const char * szExtName) {
    SDL_FunctionPointer pfn = SDL_GL_GetProcAddress(szName);
    if (!pfn) {
        pfn = SDL_GL_GetProcAddress(szExtName);
    }
    *ppfn = reinterpret_cast<Fn>(pfn);
}

// The entry points, once for the context; false when the GL has no framebuffer objects.
bool sSdlGlLoadFbo() {
    SdlGlFbo & f = gtSdlGlFbo;
    sSdlGlProc(&f.pfnGenFramebuffers, "glGenFramebuffers", "glGenFramebuffersEXT");
    sSdlGlProc(&f.pfnDeleteFramebuffers, "glDeleteFramebuffers", "glDeleteFramebuffersEXT");
    sSdlGlProc(&f.pfnBindFramebuffer, "glBindFramebuffer", "glBindFramebufferEXT");
    sSdlGlProc(&f.pfnCheckFramebufferStatus, "glCheckFramebufferStatus", "glCheckFramebufferStatusEXT");
    sSdlGlProc(&f.pfnGenRenderbuffers, "glGenRenderbuffers", "glGenRenderbuffersEXT");
    sSdlGlProc(&f.pfnDeleteRenderbuffers, "glDeleteRenderbuffers", "glDeleteRenderbuffersEXT");
    sSdlGlProc(&f.pfnBindRenderbuffer, "glBindRenderbuffer", "glBindRenderbufferEXT");
    sSdlGlProc(&f.pfnRenderbufferStorage, "glRenderbufferStorage", "glRenderbufferStorageEXT");
    sSdlGlProc(&f.pfnFramebufferRenderbuffer, "glFramebufferRenderbuffer", "glFramebufferRenderbufferEXT");
    sSdlGlProc(&f.pfnBlitFramebuffer, "glBlitFramebuffer", "glBlitFramebufferEXT");
    f.bReady = f.pfnGenFramebuffers && f.pfnDeleteFramebuffers && f.pfnBindFramebuffer &&
               f.pfnCheckFramebufferStatus && f.pfnGenRenderbuffers && f.pfnDeleteRenderbuffers &&
               f.pfnBindRenderbuffer && f.pfnRenderbufferStorage && f.pfnFramebufferRenderbuffer &&
               f.pfnBlitFramebuffer;
    return f.bReady;
}

void sSdlGlFreeTarget(SdlGlTarget & t) {
    if (t.hFramebuffer) {
        gtSdlGlFbo.pfnDeleteFramebuffers(1, &t.hFramebuffer);
    }
    if (t.hColor) {
        gtSdlGlFbo.pfnDeleteRenderbuffers(1, &t.hColor);
    }
    memset(&t, 0, sizeof(t));
}

// The target at nWidth x nHeight, made again when its size changed; false when the GL would
// not make it. Leaves the default framebuffer bound.
bool sSdlGlSizeTarget(SdlGlTarget & t, int nWidth, int nHeight) {
    const SdlGlFbo & f = gtSdlGlFbo;
    if (t.hFramebuffer && t.nWidth == nWidth && t.nHeight == nHeight) {
        return true;
    }
    sSdlGlFreeTarget(t);
    f.pfnGenRenderbuffers(1, &t.hColor);
    f.pfnBindRenderbuffer(kGlRenderbuffer, t.hColor);
    f.pfnRenderbufferStorage(kGlRenderbuffer, kGlRgba8, nWidth, nHeight);
    f.pfnBindRenderbuffer(kGlRenderbuffer, 0);
    f.pfnGenFramebuffers(1, &t.hFramebuffer);
    f.pfnBindFramebuffer(kGlFramebuffer, t.hFramebuffer);
    f.pfnFramebufferRenderbuffer(kGlFramebuffer, kGlColorAttachment0, kGlRenderbuffer, t.hColor);
    GLenum nStatus = f.pfnCheckFramebufferStatus(kGlFramebuffer);
    f.pfnBindFramebuffer(kGlFramebuffer, 0);
    if (nStatus != kGlFramebufferComplete) {
        LogFileWriteStringToFile((char *)"OpenGLSDL: *** a %dx%d framebuffer is incomplete (%04x).", nWidth, nHeight,
                                  (unsigned)nStatus);
        sSdlGlFreeTarget(t);
        return false;
    }
    t.nWidth = nWidth;
    t.nHeight = nHeight;
    return true;
}

// The renderer's framebuffer at its resolution, bound, with the viewport on it; false (and
// the default framebuffer) when there is none.
bool sSdlGlBindScene() {
    if (!gtSdlGlFbo.bReady || !sSdlGlSizeTarget(gtSdlGlScene, gnWindowWidth, gnWindowHeight)) {
        return false;
    }
    gtSdlGlFbo.pfnBindFramebuffer(kGlFramebuffer, gtSdlGlScene.hFramebuffer);
    ::glViewport(0, 0, gnWindowWidth, gnWindowHeight);
    return true;
}

// Where the renderer's client lands in the drawable, in GL's bottom-up rows; the client itself
// (the renderer's size from the origin) while Win32Posix has no answer.
void sSdlGlClientInDrawable(int anViewport[4]) {
    int nX, nY, nWidth, nHeight;
    int nDrawableWidth = 0, nDrawableHeight = 0;
    if (Win32Posix_GetViewport(D2gfx::D2GFX::GetHwnd(), &nX, &nY, &nWidth, &nHeight) && nWidth > 0 && nHeight > 0 &&
        SDL_GetWindowSizeInPixels(gpSdlGlWindow, &nDrawableWidth, &nDrawableHeight) && nDrawableHeight > 0) {
        // The renderer's aspect inside that rectangle, centred.
        int nFitWidth = nWidth;
        int nFitHeight = (int)((int64_t)nWidth * gnWindowHeight / gnWindowWidth);
        if (nFitHeight > nHeight) {
            nFitHeight = nHeight;
            nFitWidth = (int)((int64_t)nHeight * gnWindowWidth / gnWindowHeight);
        }
        nX += (nWidth - nFitWidth) / 2;
        nY += (nHeight - nFitHeight) / 2;
        anViewport[0] = nX;
        anViewport[1] = nDrawableHeight - (nY + nFitHeight);
        anViewport[2] = nFitWidth;
        anViewport[3] = nFitHeight;
        return;
    }
    anViewport[0] = 0;
    anViewport[1] = 0;
    anViewport[2] = gnWindowWidth;
    anViewport[3] = gnWindowHeight;
}

// Follows the client's place in the drawable when that moved (or always): the rectangle the
// frame is scaled into at the swap, and the renderer's framebuffer bound again. Without one
// the viewport itself is that rectangle.
void sSdlGlFollowWindow(BOOL bAlways) {
    int anViewport[4];
    sSdlGlClientInDrawable(anViewport);
    bool bScene = sSdlGlBindScene();
    if (!bAlways && memcmp(anViewport, gaSdlGlViewport, sizeof(anViewport)) == 0) {
        return;
    }
    if (!bScene) {
        ::glViewport(anViewport[0], anViewport[1], anViewport[2], anViewport[3]);
    }
    memcpy(gaSdlGlViewport, anViewport, sizeof(gaSdlGlViewport));
}

// Saves nWidth x nHeight of the bound read framebuffer from (nX, nY) as a BMP of nShotWidth x
// nShotHeight (scaled nearest-neighbour when that differs).
void sSdlGlSaveShot(const char * szShot, int nX, int nY, int nWidth, int nHeight, int nShotWidth, int nShotHeight) {
    SDL_Surface * pFrame = SDL_CreateSurface(nWidth, nHeight, SDL_PIXELFORMAT_ARGB8888);
    SDL_Surface * pShot = nullptr;
    if (pFrame) {
        // GL rows run bottom-up: read each into its top-down place. A row is whole words, so
        // the pack alignment the renderer set does not matter.
        for (int nRow = 0; nRow < nHeight; nRow++) {
            glReadPixels(nX, nY + nHeight - 1 - nRow, nWidth, 1, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV,
                         (uint8_t *)pFrame->pixels + (size_t)nRow * pFrame->pitch);
        }
        pShot = (nWidth == nShotWidth && nHeight == nShotHeight)
                    ? pFrame
                    : SDL_ScaleSurface(pFrame, nShotWidth, nShotHeight, SDL_SCALEMODE_NEAREST);
    }
    if (!pShot || !SDL_SaveBMP(pShot, szShot)) {
        LogFileWriteStringToFile((char *)"OpenGLSDLSwapBuffers: *** screenshot %s failed. (%s)", szShot, SDL_GetError());
    }
    if (pShot && pShot != pFrame) {
        SDL_DestroySurface(pShot);
    }
    if (pFrame) {
        SDL_DestroySurface(pFrame);
    }
}

// A "shot" step of the run's script (D2_POSIX_SCRIPT): the frame the renderer drew, before
// the swap, as a BMP at the renderer's resolution.
void sSdlGlTakeShot() {
    char szShot[1024];
    if (!Win32Posix_TakeShotRequest(szShot, sizeof(szShot))) {
        return;
    }
    if (gtSdlGlScene.hFramebuffer) {
        sSdlGlSaveShot(szShot, 0, 0, gtSdlGlScene.nWidth, gtSdlGlScene.nHeight, gnWindowWidth, gnWindowHeight);
    } else {
        sSdlGlSaveShot(szShot, gaSdlGlViewport[0], gaSdlGlViewport[1], gaSdlGlViewport[2], gaSdlGlViewport[3],
                       gnWindowWidth, gnWindowHeight);
    }
}

// A "wshot" step: the whole drawable as it is about to be shown, at its pixel size.
void sSdlGlTakeWindowShot() {
    char szShot[1024];
    int nWidth = 0, nHeight = 0;
    if (!Win32Posix_TakeWindowShotRequest(szShot, sizeof(szShot)) ||
        !SDL_GetWindowSizeInPixels(gpSdlGlWindow, &nWidth, &nHeight)) {
        return;
    }
    sSdlGlSaveShot(szShot, 0, 0, nWidth, nHeight, nWidth, nHeight);
}

// Scales the renderer's frame into the client's place in the default framebuffer, black
// around it, and leaves the default framebuffer bound for the swap.
void sSdlGlPresentScene() {
    const SdlGlFbo & f = gtSdlGlFbo;
    const int nGameWidth = gtSdlGlScene.nWidth, nGameHeight = gtSdlGlScene.nHeight;
    const int nX = gaSdlGlViewport[0], nY = gaSdlGlViewport[1];
    const int nWidth = gaSdlGlViewport[2], nHeight = gaSdlGlViewport[3];

    f.pfnBindFramebuffer(kGlFramebuffer, 0);
    GLfloat afClear[4];
    glGetFloatv(GL_COLOR_CLEAR_VALUE, afClear);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glClearColor(afClear[0], afClear[1], afClear[2], afClear[3]);

    int nMode = Win32Posix_GetScaleMode();
    int nMultiple = Win32Posix_ScaleMultiple(nGameWidth, nGameHeight, nWidth, nHeight);
    bool bWhole = nWidth == nGameWidth * nMultiple && nHeight == nGameHeight * nMultiple;
    GLuint hSource = gtSdlGlScene.hFramebuffer;
    int nSourceWidth = nGameWidth, nSourceHeight = nGameHeight;
    if (nMode == kWin32PosixScaleSharp && !bWhole && nMultiple > 1 &&
        sSdlGlSizeTarget(gtSdlGlPrescaled, nGameWidth * nMultiple, nGameHeight * nMultiple)) {
        // Sharp: whole blocks first, then the one linear pass to the viewport.
        f.pfnBindFramebuffer(kGlReadFramebuffer, gtSdlGlScene.hFramebuffer);
        f.pfnBindFramebuffer(kGlDrawFramebuffer, gtSdlGlPrescaled.hFramebuffer);
        f.pfnBlitFramebuffer(0, 0, nGameWidth, nGameHeight, 0, 0, gtSdlGlPrescaled.nWidth, gtSdlGlPrescaled.nHeight,
                             GL_COLOR_BUFFER_BIT, GL_NEAREST);
        hSource = gtSdlGlPrescaled.hFramebuffer;
        nSourceWidth = gtSdlGlPrescaled.nWidth;
        nSourceHeight = gtSdlGlPrescaled.nHeight;
    }
    // Integer, or a viewport that is a whole multiple: nearest. Smooth, sharp's second pass,
    // or sharp with no multiple above 1: linear.
    bool bNearest = hSource == gtSdlGlScene.hFramebuffer &&
                    (nMode == kWin32PosixScaleInteger || (nMode == kWin32PosixScaleSharp && bWhole));
    f.pfnBindFramebuffer(kGlReadFramebuffer, hSource);
    f.pfnBindFramebuffer(kGlDrawFramebuffer, 0);
    f.pfnBlitFramebuffer(0, 0, nSourceWidth, nSourceHeight, nX, nY, nX + nWidth, nY + nHeight, GL_COLOR_BUFFER_BIT,
                         bNearest ? GL_NEAREST : GL_LINEAR);
    f.pfnBindFramebuffer(kGlFramebuffer, 0);
}

// The GL names of the fixed-function state the stand-in follows (gl.h, ARB_texture_rectangle)
// and of the shader entry points it uses (GL 2.0).
enum : GLenum {
    kGlTexture2d = 0x0DE1,
    kGlTextureRectangle = 0x84F5,
    kGlAlphaTest = 0x0BC0,
    kGlNever = 0x0200,
    kGlAlways = 0x0207,
    kGlVertexShader = 0x8B31,
    kGlFragmentShader = 0x8B30,
    kGlCompileStatus = 0x8B81,
    kGlLinkStatus = 0x8B82,
};

struct SdlGlShader {
    GLuint (*pfnCreateShader)(GLenum);
    void (*pfnShaderSource)(GLuint, GLsizei, const char * const *, const GLint *);
    void (*pfnCompileShader)(GLuint);
    void (*pfnGetShaderiv)(GLuint, GLenum, GLint *);
    void (*pfnGetShaderInfoLog)(GLuint, GLsizei, GLsizei *, char *);
    void (*pfnDeleteShader)(GLuint);
    GLuint (*pfnCreateProgram)();
    void (*pfnAttachShader)(GLuint, GLuint);
    void (*pfnLinkProgram)(GLuint);
    void (*pfnGetProgramiv)(GLuint, GLenum, GLint *);
    void (*pfnGetProgramInfoLog)(GLuint, GLsizei, GLsizei *, char *);
    void (*pfnDeleteProgram)(GLuint);
    void (*pfnUseProgram)(GLuint);
    GLint (*pfnGetUniformLocation)(GLuint, const char *);
    void (*pfnUniform1i)(GLint, GLint);
    void (*pfnUniform1f)(GLint, GLfloat);
    bool bActive;          // the stand-in is in use on this context
};

// One program per texture target: none, 2D, rectangle (made when first wanted).
enum { kSdlGlUntextured, kSdlGlTextured2d, kSdlGlTexturedRect, kSdlGlPrograms };

struct SdlGlProgram {
    GLuint hProgram;       // 0 until made
    bool bFailed;          // made and failed: that target draws fixed-function
    GLint nAlphaFunc, nAlphaRef;
    // The uniforms as last set, so that only a change is sent.
    GLint nSetFunc;
    GLfloat fSetRef;
};

// The fixed-function state as the renderer set it on this context (GL's defaults at first).
struct SdlGlFixed {
    bool bTexture2d, bTextureRect, bAlphaTest;
    GLenum eAlphaFunc;
    GLfloat fAlphaRef;
};

SdlGlShader gtSdlGlShader;
SdlGlProgram gaSdlGlProgram[kSdlGlPrograms];
SdlGlFixed gtSdlGlFixed = {false, false, false, kGlAlways, 0.0f};
int gnSdlGlBound = -1;     // the program in use, -1 none

const char kszSdlGlVertex[] =
    "#version 120\n"
    "varying vec4 vColor;\n"
    "varying vec2 vTexCoord;\n"
    "void main() {\n"
    "    vColor = gl_Color;\n"
    "    vTexCoord = gl_MultiTexCoord0.xy;\n"
    "    gl_Position = gl_ModelViewProjectionMatrix * gl_Vertex;\n"
    "}\n";

// The texel (when a target is enabled) modulated by the colour, then the alpha test: the
// function as GL numbers it from GL_NEVER, 8 when the test is off.
const char * const kaszSdlGlFragmentHead[kSdlGlPrograms] = {
    "#version 120\n"
    "vec4 sTexel(vec2 vAt) { return vec4(1.0); }\n",
    "#version 120\n"
    "uniform sampler2D uTexture;\n"
    "vec4 sTexel(vec2 vAt) { return texture2D(uTexture, vAt); }\n",
    "#version 120\n"
    "#extension GL_ARB_texture_rectangle : require\n"
    "uniform sampler2DRect uTexture;\n"
    "vec4 sTexel(vec2 vAt) { return texture2DRect(uTexture, vAt); }\n",
};

const char kszSdlGlFragmentBody[] =
    "varying vec4 vColor;\n"
    "varying vec2 vTexCoord;\n"
    "uniform int uAlphaFunc;\n"
    "uniform float uAlphaRef;\n"
    "void main() {\n"
    "    vec4 vOut = sTexel(vTexCoord) * vColor;\n"
    "    float a = vOut.a;\n"
    "    bool bPass = uAlphaFunc == 8 || uAlphaFunc == 7 ||\n"
    "        (uAlphaFunc == 1 && a < uAlphaRef) || (uAlphaFunc == 2 && a == uAlphaRef) ||\n"
    "        (uAlphaFunc == 3 && a <= uAlphaRef) || (uAlphaFunc == 4 && a > uAlphaRef) ||\n"
    "        (uAlphaFunc == 5 && a != uAlphaRef) || (uAlphaFunc == 6 && a >= uAlphaRef);\n"
    "    if (!bPass) discard;\n"
    "    gl_FragColor = vOut;\n"
    "}\n";

// The entry points; false when the GL has no GLSL.
bool sSdlGlLoadShader() {
    SdlGlShader & s = gtSdlGlShader;
    sSdlGlProc(&s.pfnCreateShader, "glCreateShader", "glCreateShaderObjectARB");
    sSdlGlProc(&s.pfnShaderSource, "glShaderSource", "glShaderSourceARB");
    sSdlGlProc(&s.pfnCompileShader, "glCompileShader", "glCompileShaderARB");
    sSdlGlProc(&s.pfnGetShaderiv, "glGetShaderiv", "glGetObjectParameterivARB");
    sSdlGlProc(&s.pfnGetShaderInfoLog, "glGetShaderInfoLog", "glGetInfoLogARB");
    sSdlGlProc(&s.pfnDeleteShader, "glDeleteShader", "glDeleteObjectARB");
    sSdlGlProc(&s.pfnCreateProgram, "glCreateProgram", "glCreateProgramObjectARB");
    sSdlGlProc(&s.pfnAttachShader, "glAttachShader", "glAttachObjectARB");
    sSdlGlProc(&s.pfnLinkProgram, "glLinkProgram", "glLinkProgramARB");
    sSdlGlProc(&s.pfnGetProgramiv, "glGetProgramiv", "glGetObjectParameterivARB");
    sSdlGlProc(&s.pfnGetProgramInfoLog, "glGetProgramInfoLog", "glGetInfoLogARB");
    sSdlGlProc(&s.pfnDeleteProgram, "glDeleteProgram", "glDeleteObjectARB");
    sSdlGlProc(&s.pfnUseProgram, "glUseProgram", "glUseProgramObjectARB");
    sSdlGlProc(&s.pfnGetUniformLocation, "glGetUniformLocation", "glGetUniformLocationARB");
    sSdlGlProc(&s.pfnUniform1i, "glUniform1i", "glUniform1iARB");
    sSdlGlProc(&s.pfnUniform1f, "glUniform1f", "glUniform1fARB");
    return s.pfnCreateShader && s.pfnShaderSource && s.pfnCompileShader && s.pfnGetShaderiv &&
           s.pfnGetShaderInfoLog && s.pfnDeleteShader && s.pfnCreateProgram && s.pfnAttachShader &&
           s.pfnLinkProgram && s.pfnGetProgramiv && s.pfnGetProgramInfoLog && s.pfnDeleteProgram &&
           s.pfnUseProgram && s.pfnGetUniformLocation && s.pfnUniform1i && s.pfnUniform1f;
}

GLuint sSdlGlCompile(GLenum eType, const char * const * aszSource, GLsizei nSources) {
    const SdlGlShader & s = gtSdlGlShader;
    GLuint hShader = s.pfnCreateShader(eType);
    s.pfnShaderSource(hShader, nSources, aszSource, nullptr);
    s.pfnCompileShader(hShader);
    GLint bOk = 0;
    s.pfnGetShaderiv(hShader, kGlCompileStatus, &bOk);
    if (!bOk) {
        char szLog[512] = "";
        s.pfnGetShaderInfoLog(hShader, sizeof(szLog), nullptr, szLog);
        LogFileWriteStringToFile((char *)"OpenGLSDL: *** a fixed-function stand-in shader did not compile. (%s)", szLog);
        s.pfnDeleteShader(hShader);
        return 0;
    }
    return hShader;
}

// The program for one texture target, made when first wanted; false when it would not make.
bool sSdlGlMakeProgram(int nProgram) {
    const SdlGlShader & s = gtSdlGlShader;
    SdlGlProgram & p = gaSdlGlProgram[nProgram];
    if (p.hProgram || p.bFailed) {
        return p.hProgram != 0;
    }
    p.bFailed = true;
    const char * const aszVertex[] = {kszSdlGlVertex};
    const char * const aszFragment[] = {kaszSdlGlFragmentHead[nProgram], kszSdlGlFragmentBody};
    GLuint hVertex = sSdlGlCompile(kGlVertexShader, aszVertex, 1);
    GLuint hFragment = hVertex ? sSdlGlCompile(kGlFragmentShader, aszFragment, 2) : 0;
    if (!hFragment) {
        if (hVertex) {
            s.pfnDeleteShader(hVertex);
        }
        return false;
    }
    GLuint hProgram = s.pfnCreateProgram();
    s.pfnAttachShader(hProgram, hVertex);
    s.pfnAttachShader(hProgram, hFragment);
    s.pfnLinkProgram(hProgram);
    s.pfnDeleteShader(hVertex);
    s.pfnDeleteShader(hFragment);
    GLint bOk = 0;
    s.pfnGetProgramiv(hProgram, kGlLinkStatus, &bOk);
    if (!bOk) {
        char szLog[512] = "";
        s.pfnGetProgramInfoLog(hProgram, sizeof(szLog), nullptr, szLog);
        LogFileWriteStringToFile((char *)"OpenGLSDL: *** a fixed-function stand-in program did not link. (%s)", szLog);
        s.pfnDeleteProgram(hProgram);
        return false;
    }
    s.pfnUseProgram(hProgram);
    GLint nTexture = s.pfnGetUniformLocation(hProgram, "uTexture");
    if (nTexture >= 0) {
        s.pfnUniform1i(nTexture, 0);
    }
    p.hProgram = hProgram;
    p.bFailed = false;
    p.nAlphaFunc = s.pfnGetUniformLocation(hProgram, "uAlphaFunc");
    p.nAlphaRef = s.pfnGetUniformLocation(hProgram, "uAlphaRef");
    p.nSetFunc = -1;
    p.fSetRef = -1.0f;
    gnSdlGlBound = nProgram;
    return true;
}

// Puts the program for the state the renderer set in use, its uniforms in step.
void sSdlGlSyncShader() {
    if (!gtSdlGlShader.bActive) {
        return;
    }
    const SdlGlFixed & t = gtSdlGlFixed;
    // GL's target precedence: a rectangle texture over a 2D one.
    int nProgram = t.bTextureRect ? kSdlGlTexturedRect : t.bTexture2d ? kSdlGlTextured2d : kSdlGlUntextured;
    if (!sSdlGlMakeProgram(nProgram)) {
        if (gnSdlGlBound != -1) {
            gtSdlGlShader.pfnUseProgram(0);
            gnSdlGlBound = -1;
        }
        return;
    }
    SdlGlProgram & p = gaSdlGlProgram[nProgram];
    if (gnSdlGlBound != nProgram) {
        gtSdlGlShader.pfnUseProgram(p.hProgram);
        gnSdlGlBound = nProgram;
    }
    GLint nFunc = t.bAlphaTest ? (GLint)(t.eAlphaFunc - kGlNever) : 8;
    if (nFunc < 0 || nFunc > 8) {
        nFunc = 8;
    }
    if (p.nSetFunc != nFunc) {
        gtSdlGlShader.pfnUniform1i(p.nAlphaFunc, nFunc);
        p.nSetFunc = nFunc;
    }
    if (p.fSetRef != t.fAlphaRef) {
        gtSdlGlShader.pfnUniform1f(p.nAlphaRef, t.fAlphaRef);
        p.fSetRef = t.fAlphaRef;
    }
}

// A context was made: GL's defaults again, and the stand-in in use when this GL needs it.
void sSdlGlStartShader() {
    memset(gaSdlGlProgram, 0, sizeof(gaSdlGlProgram));
    gtSdlGlFixed = {false, false, false, kGlAlways, 0.0f};
    gnSdlGlBound = -1;
    memset(&gtSdlGlShader, 0, sizeof(gtSdlGlShader));

    const char * szRenderer = (const char *)::glGetString(GL_RENDERER);
    const char * szWant = SDL_getenv("D2_OPENGL_SHADER");
    bool bWant = szWant && *szWant ? *szWant != '0' : szRenderer && strstr(szRenderer, "virgl") != nullptr;
    if (!bWant) {
        return;
    }
    if (!sSdlGlLoadShader()) {
        LogFileWriteStringToFile((char *)"OpenGLSDL: *** no GLSL: textures are drawn fixed-function.");
        memset(&gtSdlGlShader, 0, sizeof(gtSdlGlShader));
        return;
    }
    gtSdlGlShader.bActive = true;
    sSdlGlSyncShader();
    LogFileWriteStringToFile((char *)"OpenGLSDL: textures are drawn with a shader in place of the fixed-function pipeline (%s).",
                              szRenderer ? szRenderer : "?");
}

void sSdlGlStopShader() {
    if (gtSdlGlShader.bActive) {
        gtSdlGlShader.pfnUseProgram(0);
        for (SdlGlProgram & p : gaSdlGlProgram) {
            if (p.hProgram) {
                gtSdlGlShader.pfnDeleteProgram(p.hProgram);
            }
        }
    }
    memset(gaSdlGlProgram, 0, sizeof(gaSdlGlProgram));
    memset(&gtSdlGlShader, 0, sizeof(gtSdlGlShader));
    gnSdlGlBound = -1;
}

// Records one capability the stand-in follows; false for any other.
bool sSdlGlSetFixed(GLenum eCap, bool bOn) {
    SdlGlFixed & t = gtSdlGlFixed;
    switch (eCap) {
    case kGlTexture2d:
        t.bTexture2d = bOn;
        return true;
    case kGlTextureRectangle:
        t.bTextureRect = bOn;
        return true;
    case kGlAlphaTest:
        t.bAlphaTest = bOn;
        return true;
    default:
        return false;
    }
}

// Full screen: the resolution (0 640x480, otherwise 800x600) as the reported display mode.
// Win32Posix records it and never switches the hardware; the game's popup of that size then
// covers the reported screen and is shown desktop-fullscreen.
BOOL sSdlGlSetFullscreenMode(int nResolution) {
    DEVMODEA tMode;
    memset(&tMode, 0, sizeof(tMode));
    tMode.dmSize = sizeof(tMode);
    tMode.dmFields = kDmPelsWidth | kDmPelsHeight;
    tMode.dmPelsWidth = nResolution == 0 ? 640 : 800;
    tMode.dmPelsHeight = nResolution == 0 ? 480 : 600;
    LONG nResult = ChangeDisplaySettingsA(&tMode, kCdsFullscreen);
    if (nResult) {
        LogFileWriteStringToFile((char *)"OpenGLSDLSetMode: *** ChangeDisplaySettings (%dx%d) failed. (%d)",
                                  (int)tMode.dmPelsWidth, (int)tMode.dmPelsHeight, (int)nResult);
        return 0;
    }
    return 1;
}

}  // namespace

// Full screen: the desktop's mode reported again, which ends the desktop-fullscreen window.
BOOL OGL_RestoreDisplayMode() {
    if (gbMacFullScreen == 1) {
        ChangeDisplaySettingsA(nullptr, 0);
    }
    return 1;
}

// Full screen: the resolution as the reported mode. Windowed: nothing, D2gfx sized the window.
BOOL OpenGLMacCreateSurface(int nResolution) {
    if (gbMacFullScreen != 1) {
        return 1;
    }
    return sSdlGlSetFullscreenMode(nResolution);
}

// The resolution changed (after D2gfx's SetWindowPos): full screen, the new resolution as the
// reported mode. The Carbon path's failure value is -50 (paramErr).
short OpenGLMacSwapContext(int nResolution, int nColorBits, int nUnused) {
    if (gbMacFullScreen != 1) {
        return 0;
    }
    return sSdlGlSetFullscreenMode(nResolution) ? 0 : -50;
}

// The context on the game window, made current, and the viewport on the client. The colour
// depth is SetOption 5's (16 or 32 bits).
BOOL OpenGLMacOpenWindow(int nResolution) {
    SDL_Window * pWindow = Win32Posix_GetSdlWindow(D2gfx::D2GFX::GetHwnd());
    if (!pWindow) {
        LogFileWriteStringToFile((char *)"OpenGLSDLOpenWindow: *** The game window has no SDL window.");
        return 0;
    }
    if (!(SDL_GetWindowFlags(pWindow) & SDL_WINDOW_OPENGL)) {
        LogFileWriteStringToFile((char *)"OpenGLSDLOpenWindow: *** The game window was not made for OpenGL.");
        return 0;
    }
    OGL_MacCloseWindow();

    const int nChannelBits = gnMacColorBits <= 16 ? 5 : 8;
    SDL_GL_ResetAttributes();
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, nChannelBits);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, nChannelBits == 5 ? 6 : 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, nChannelBits);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_ACCELERATED_VISUAL, 1);
    SDL_GLContext hContext = SDL_GL_CreateContext(pWindow);
    if (!hContext) {
        LogFileWriteStringToFile((char *)"OpenGLSDLOpenWindow: *** SDL_GL_CreateContext failed. (%s)", SDL_GetError());
        return 0;
    }
    if (!SDL_GL_MakeCurrent(pWindow, hContext)) {
        LogFileWriteStringToFile((char *)"OpenGLSDLOpenWindow: *** SDL_GL_MakeCurrent failed. (%s)", SDL_GetError());
        SDL_GL_DestroyContext(hContext);
        return 0;
    }
    gpSdlGlWindow = pWindow;
    ghSdlGlContext = hContext;
    sSdlGlStartShader();
    if (!sSdlGlLoadFbo()) {
        LogFileWriteStringToFile((char *)"OpenGLSDLOpenWindow: no framebuffer objects, drawing into the window.");
    }

    // Win32Posix delivers the mouse in client coordinates: the client's origin is 0, 0.
    ganMacDisplayOrigin[0] = 0;
    ganMacDisplayOrigin[1] = 0;
    sSdlGlFollowWindow(1);
    int nDrawableWidth = 0, nDrawableHeight = 0;
    SDL_GetWindowSizeInPixels(pWindow, &nDrawableWidth, &nDrawableHeight);
    static const char * const kaszScale[] = {"sharp", "integer", "smooth"};
    int nScale = Win32Posix_GetScaleMode();
    LogFileWriteStringToFile((char *)"OpenGLSDLOpenWindow: %dx%d %s, viewport %dx%d at %d,%d of %dx%d, %s%s.",
                              gnWindowWidth, gnWindowHeight,
                              (SDL_GetWindowFlags(pWindow) & SDL_WINDOW_FULLSCREEN) ? "full screen" : "windowed",
                              gaSdlGlViewport[2], gaSdlGlViewport[3], gaSdlGlViewport[0], gaSdlGlViewport[1],
                              nDrawableWidth, nDrawableHeight, nScale >= 0 && nScale <= 2 ? kaszScale[nScale] : "?",
                              gtSdlGlScene.hFramebuffer ? "" : " (no framebuffer: linear)");
    // What OpenGLMacSetRenderer records for an accelerated renderer, and the open resolution.
    gbMacRendererFound = 1;
    gnMacResolutionMode = nResolution;
    return 1;
}

void OGL_MacCloseWindow() {
    if (!ghSdlGlContext) {
        return;
    }
    if (SDL_GL_GetCurrentContext() == ghSdlGlContext) {
        sSdlGlStopShader();
        if (gtSdlGlFbo.bReady) {
            gtSdlGlFbo.pfnBindFramebuffer(kGlFramebuffer, 0);
            sSdlGlFreeTarget(gtSdlGlPrescaled);
            sSdlGlFreeTarget(gtSdlGlScene);
        }
        SDL_GL_MakeCurrent(gpSdlGlWindow, nullptr);
    }
    memset(&gtSdlGlScene, 0, sizeof(gtSdlGlScene));
    memset(&gtSdlGlPrescaled, 0, sizeof(gtSdlGlPrescaled));
    memset(&gtSdlGlFbo, 0, sizeof(gtSdlGlFbo));
    memset(gaSdlGlProgram, 0, sizeof(gaSdlGlProgram));
    memset(&gtSdlGlShader, 0, sizeof(gtSdlGlShader));
    gnSdlGlBound = -1;
    SDL_GL_DestroyContext(ghSdlGlContext);
    ghSdlGlContext = nullptr;
    gpSdlGlWindow = nullptr;
}

void OGL_MacSwapBuffers() {
    if (!ghSdlGlContext) {
        return;
    }
    sSdlGlTakeShot();
    if (gtSdlGlScene.hFramebuffer) {
        sSdlGlPresentScene();
    }
    sSdlGlTakeWindowShot();
    SDL_GL_SwapWindow(gpSdlGlWindow);
    sSdlGlFollowWindow(0);
}

namespace {

// Whether the command line holds szArg as a word of its own, in any case.
bool sSdlGlHasArg(const char * szArg) {
    const char * szLine = GetCommandLineA();
    const size_t nArgLength = strlen(szArg);
    for (const char * p = szLine; p && *p; p++) {
        if ((p == szLine || p[-1] == ' ' || p[-1] == '\t' || p[-1] == '"') && SDL_strncasecmp(p, szArg, nArgLength) == 0 &&
            (p[nArgLength] == '\0' || p[nArgLength] == ' ' || p[nArgLength] == '\t' || p[nArgLength] == '"')) {
            return true;
        }
    }
    return false;
}

// Opens a hidden window with the context OpenGLMacOpenWindow asks for and reads its version. On
// failure szWhy says why, and the return is false.
bool sSdlGlProbe(char * szWhy, size_t nWhy, char * szWhat, size_t nWhat) {
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        SDL_snprintf(szWhy, nWhy, "no video (%s)", SDL_GetError());
        return false;
    }
    bool bOk = false;
    SDL_GL_ResetAttributes();
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_ACCELERATED_VISUAL, 1);
    SDL_Window * pWindow = SDL_CreateWindow("Diablo II", 64, 64, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    if (!pWindow) {
        SDL_snprintf(szWhy, nWhy, "no OpenGL window (%s)", SDL_GetError());
    } else {
        SDL_GLContext hContext = SDL_GL_CreateContext(pWindow);
        if (!hContext) {
            SDL_snprintf(szWhy, nWhy, "no OpenGL 2.1 context (%s)", SDL_GetError());
        } else {
            const char * szVersion = (const char *)::glGetString(GL_VERSION);
            const char * szRenderer = (const char *)::glGetString(GL_RENDERER);
            int nMajor = 0, nMinor = 0;
            if (!szVersion || sscanf(szVersion, "%d.%d", &nMajor, &nMinor) != 2) {
                SDL_snprintf(szWhy, nWhy, "no OpenGL version (%s)", szVersion ? szVersion : "none");
            } else if (nMajor < 2 || (nMajor == 2 && nMinor < 1)) {
                SDL_snprintf(szWhy, nWhy, "OpenGL %s is older than 2.1", szVersion);
            } else {
                SDL_snprintf(szWhat, nWhat, "OpenGL %s, %s", szVersion, szRenderer ? szRenderer : "?");
                bOk = true;
            }
            SDL_GL_MakeCurrent(pWindow, nullptr);
            SDL_GL_DestroyContext(hContext);
        }
        SDL_DestroyWindow(pWindow);
    }
    SDL_GL_ResetAttributes();
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    return bOk;
}

}  // namespace

BOOL OGL_SdlPreferOpenGL(BOOL bAsked) {
    if (bAsked) {
        return 1;
    }
    if (sSdlGlHasArg("-nogl")) {
        LogFileWriteStringToFile((char *)"OpenGLSDL: -nogl: rendering with D2Uni.");
        return 0;
    }
    char szWhy[512] = "";
    char szWhat[256] = "";
    if (!sSdlGlProbe(szWhy, sizeof(szWhy), szWhat, sizeof(szWhat))) {
        LogFileWriteStringToFile((char *)"OpenGLSDL: *** %s: rendering with D2Uni instead.", szWhy);
        fprintf(stderr, "Diablo II: %s: rendering with D2Uni (software) instead.\n", szWhy);
        return 0;
    }
    LogFileWriteStringToFile((char *)"OpenGLSDL: %s: rendering with D2OpenGL (-nogl for D2Uni).", szWhat);
    return 1;
}

}  // namespace D2OpenGL::oglMac

namespace D2OpenGL {

void glEnable(GLenum eCap) {
    ::glEnable(eCap);
    if (oglMac::sSdlGlSetFixed(eCap, true)) {
        oglMac::sSdlGlSyncShader();
    }
}

void glDisable(GLenum eCap) {
    ::glDisable(eCap);
    if (oglMac::sSdlGlSetFixed(eCap, false)) {
        oglMac::sSdlGlSyncShader();
    }
}

void glAlphaFunc(GLenum eFunc, GLclampf fRef) {
    ::glAlphaFunc(eFunc, fRef);
    oglMac::gtSdlGlFixed.eAlphaFunc = eFunc;
    oglMac::gtSdlGlFixed.fAlphaRef = fRef < 0.0f ? 0.0f : fRef > 1.0f ? 1.0f : fRef;
    oglMac::sSdlGlSyncShader();
}

}  // namespace D2OpenGL

#endif  // !defined(_WIN32) && D2_BACKEND_POSIX
