// The licensed DLLs the engine calls (RAD's Bink and Smacker, the Intel JPEG Library), as stubs for the
// client's test: the game links their import libraries, and a test program that needed binkw32.dll,
// smackw32.dll and ijl11.dll beside it would not start. No case plays a video or writes a picture;
// every call says there is none.
#include <stdint.h>

extern "C" {

void * __stdcall SmackOpen(const char *, uint32_t, uint32_t)
{
    return nullptr;
}
void __stdcall SmackClose(void *) {}
int32_t __stdcall SmackDoFrame(void *)
{
    return 0;
}
void __stdcall SmackNextFrame(void *) {}
int32_t __stdcall SmackWait(void *)
{
    return 0;
}
void __stdcall SmackToBuffer(void *, uint32_t, uint32_t, uint32_t, uint32_t, void *, uint32_t) {}

void * __stdcall BinkOpen(void *, uint32_t)
{
    return nullptr;
}
void __stdcall BinkClose(void *) {}
int32_t __stdcall BinkDoFrame(void *)
{
    return 0;
}
void __stdcall BinkNextFrame(void *) {}
int32_t __stdcall BinkWait(void *)
{
    return 0;
}
int32_t __stdcall BinkCopyToBuffer(void *, void *, int32_t, uint32_t, uint32_t, uint32_t, uint32_t)
{
    return 0;
}
int32_t __stdcall BinkSetSoundSystem(void *(__stdcall *)(uint32_t), uint32_t)
{
    return 0;
}
void * __stdcall BinkOpenDirectSound(uint32_t)
{
    return nullptr;
}
uint32_t __stdcall BinkDDSurfaceType(void *)
{
    return 0;
}

// IJL_OK is 0; anything below it is an error.
int32_t __stdcall ijlInit(void *)
{
    return -1;
}
int32_t __stdcall ijlFree(void *)
{
    return 0;
}
int32_t __stdcall ijlWrite(void *, int32_t)
{
    return -1;
}

} // extern "C"
