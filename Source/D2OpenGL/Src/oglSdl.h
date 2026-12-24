// oglSdl.h - what the Win32Posix build (D2_BACKEND_POSIX) asks of oglSdl.cpp beyond the
// OpenGLMac* bodies oglMac.h declares. Ours, not reconstructed.
#pragma once

#include "Source/D2Headers/d2_platform.h"

#if !defined(_WIN32) && D2_BACKEND_POSIX

namespace D2OpenGL::oglMac {

// Whether the game opens D2OpenGL (video mode 5) rather than D2Uni (mode 2) where OpenGL is the
// default (Linux). bAsked is -opengl (or OPENGL=1 in the VIDEO section): OpenGL outright. -nogl
// asks for D2Uni. Otherwise a hidden window tries the context OpenGLMacOpenWindow asks for (OpenGL
// 2.1, compatibility profile), and a GL that cannot give one leaves the game on D2Uni.
BOOL OGL_SdlPreferOpenGL(BOOL bAsked);

}  // namespace D2OpenGL::oglMac

#endif  // !defined(_WIN32) && D2_BACKEND_POSIX
