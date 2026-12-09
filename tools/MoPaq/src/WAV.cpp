#include "pch.h"









struct CKINFO {
    unsigned size;
    unsigned offset;
};

static bool FindChunk(void *handle, unsigned long ckid, CKINFO *pck)
{
    struct {
        unsigned long ckid;
        unsigned size;
    } ckhdr;

    for (;;) {
        DWORD bytesread;
        if (!ReadFile(handle, &ckhdr, sizeof(ckhdr), &bytesread, NULL))
            return false;
        if (ckhdr.ckid == ckid)
            break;
        if (SetFilePointer(handle, ckhdr.size, NULL, FILE_CURRENT) == 0xFFFFFFFF)
            return false;
    }

    pck->size = ckhdr.size;
    pck->offset = SetFilePointer(handle, 0, NULL, FILE_CURRENT);
    return pck->offset != 0xFFFFFFFF;
}









void CheckWav(const char *filename, void *handle, unsigned *start, unsigned *end, bool *stereo)
{


    {
        const char *ext = strrchr(filename, '.');
        if (!ext || _stricmp(ext, ".wav"))
            return;
    }
    DWORD bytesread;


    SetFilePointer(handle, 0, NULL, FILE_BEGIN);
    MMCKINFO mmck;
    if (!ReadFile(handle, &mmck, 12, &bytesread, NULL))
        return;
    if (mmck.ckid != mmioFOURCC('R', 'I', 'F', 'F') || mmck.fccType != mmioFOURCC('W', 'A', 'V', 'E'))
        return;
    CKINFO info;
    if (!FindChunk(handle, mmioFOURCC('f', 'm', 't', ' '), &info))
        return;
    if (info.size < sizeof(PCMWAVEFORMAT))
        return;

    PCMWAVEFORMAT pcm;

    if (!ReadFile(handle, &pcm, sizeof(PCMWAVEFORMAT), &bytesread, NULL))
        return;
    SetFilePointer(handle, info.size - sizeof(PCMWAVEFORMAT), NULL, FILE_CURRENT);


    if (pcm.wf.wFormatTag != WAVE_FORMAT_PCM)
        return;


    if (pcm.wBitsPerSample != 16)
        return;


    if (!FindChunk(handle, mmioFOURCC('d', 'a', 't', 'a'), &info))
        return;



    *start = info.offset;
    *end = info.offset + info.size - 1;
    *stereo = pcm.wf.nChannels == 2;
}
