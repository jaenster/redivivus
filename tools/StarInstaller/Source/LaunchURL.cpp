// LaunchURL.cpp (name ours; no __FILE__ string): 0x10007488-0x100077eb, one function that hands a
// URL to the helper application Internet Config has for its scheme. It is a unit of its own: in the
// LoD 1.07 installer it sits in neither the TextDialog.cpp run nor the StarInstallerOptions.cpp
// run. Its literals agree: the empty Pascal string at 0x10019aec has a TOC entry of its own
// (0x57c) and does not belong to either neighbour's pool, and the "\pHelper\xA5" initializer it
// copies (0x1001d350) has the TOC entry 0x580.
// Pascal strings are written as (const unsigned char *)"\x07..." literals with the length byte
// spelled out.
#include "StarInstaller.h"

// 1.00 Mac: 10007488
// Hands url to the helper application Internet Config has for its scheme. The scheme is what comes
// before the first ':' of the parsed URL; the helper is looked up only to see that one exists.
// Bug kept: with a NULL url or a length <= 0 the instance is never set, and ICStop is called on
// whatever the stack holds when that is nonzero.
// Bug kept: the handle ICParseURL fills is never disposed.
SInt32 LaunchURLWithInternetConfig(const char *url, SInt32 length, URLABORTPROC abortProc, void *abortArg)
{
    // Initializer at 1001d350.
    Str255 helperKey = "\x07Helper\xA5";
    ICInstance instance;
    ComponentInstance component;
    SInt32 version;
    OSType signature;
    Handle parsedURL;
    SInt32 selStart;
    SInt32 selEnd;
    SInt32 size;
    ICAttr attr;
    ICAppSpec helper;
    SInt32 helperSize;
    SInt32 result;

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wsometimes-uninitialized"
#endif
    if (url == NULL || length <= 0) {
        result = 1;
    } else {
        signature = 0x3f3f3f3f;     // '????'
        GetCurrentProcessInfo(NULL, NULL, &signature, NULL);
        if (ICStart(&instance, signature) != noErr) {
            instance = NULL;
            result = 2;
        } else {
            if (ICGetComponentInstance(instance, &component) == noErr)
                version = GetComponentVersion(component);
            else
                version = 0x00020000;
            if ((UInt32)version < 0x00010000) {
                result = 2;
            } else if (ICFindConfigFile(instance, 0, NULL) != noErr) {
                result = 2;
            } else {
                parsedURL = NewHandle(1);
                if (parsedURL == NULL) {
                    result = 4;
                } else {
                    result = 0;
                    selEnd = length;
                    selStart = result;
                    switch (ICParseURL(instance, (const unsigned char *)"", (Ptr)url, length, &selStart, &selEnd,
                                       parsedURL)) {
                    case noErr:
                        size = GetHandleSize(parsedURL);
                        for (selEnd = result; selEnd < size; selEnd++) {
                            if ((*parsedURL)[selEnd] == ':')
                                break;
                        }
                        if (selEnd <= 0 || selEnd >= size) {
                            result = 3;
                            break;
                        }
                        BlockMoveData(*parsedURL, helperKey + helperKey[0] + 1, selEnd);
                        helperSize = sizeof(ICAppSpec);
                        helperKey[0] += (UInt8)selEnd;
                        if (ICGetPref(instance, helperKey, &attr, (Ptr)&helper, &helperSize) != noErr) {
                            result = 3;
                            break;
                        }
                        if (abortProc != NULL && abortProc(abortArg)) {
                            result = 6;
                            break;
                        }
                        result = 0;
                        selEnd = size;
                        selStart = result;
                        switch (ICLaunchURL(instance, (const unsigned char *)"", *parsedURL, size, &selStart,
                                            &selEnd)) {
                        case noErr:
                            break;
                        case memFullErr:
                        case memFragErr:
                            result = 4;
                            break;
                        case -670:      // icTruncatedErr
                        case -668:      // icPrefDataErr
                            result = 2;
                            break;
                        case -666:      // icPrefNotFoundErr
                        case -5004:     // unsure: which manager's error this is
                            result = 3;
                            break;
                        case paramErr:
                        case -673:      // icNoURLErr
                            result = 1;
                            break;
                        default:
                            result = 5;
                            break;
                        }
                        break;
                    case memFullErr:
                    case memFragErr:
                        result = 4;
                        break;
                    case paramErr:
                    case -673:          // icNoURLErr
                        result = 1;
                        break;
                    default:
                        result = 5;
                        break;
                    }
                }
            }
        }
    }
    if (instance != NULL)
        ICStop(instance);
#if defined(__clang__)
#pragma clang diagnostic pop
#endif
    return result;
}
