// Libraries.h - ours, not the libraries' headers.
//
// The third-party code the StarInstaller links statically and that is not reconstructed: it is
// declared here only so its callers compile, with the libraries' documented signatures.
//
// - PKWARE Data Compression Library, implode (0x10010a24..0x10011867). Only caller: ENCRYPT.CPP's
//   Compress (0x10011fb4). Its tables come from resource 'pKtB' 1, not from static data.
// - Internet Config glue, the ICCAPI component layer of the Internet Config SDK
//   (0x10011868..0x10011c23). Only caller: LaunchURLWithInternetConfig (0x10007488).
// - MoreFiles (Apple DTS): FSpGetFullPath (0x1000cb24, FullPath.c) and PBXGetVolInfoSyncGlue
//   (0x10008578, MoreFilesExtras.c).
//
// The MSL C library and the Metrowerks runtime are used through the standard C headers.
#pragma once

#include "MacToolbox.h"

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================================
// PKWARE DCL implode
// ============================================================================================

// Compression types and dictionary sizes (pklib.h).
enum {
    CMP_BINARY = 0,
    CMP_ASCII = 1
};

// Return values (pklib.h). The Mac build also returns 4 when resource 'pKtB' 1 is missing.
enum {
    CMP_NO_ERROR = 0,
    CMP_INVALID_DICTSIZE = 1,
    CMP_INVALID_MODE = 2,
    CMP_BAD_DATA = 3,
    CMP_ABORT = 4
};

// Size of the work buffer implode needs (pklib.h).
#define CMP_BUFFER_SIZE 36312

// The documented pklib callbacks get the size by pointer. This build passes it by value: ENCRYPT.CPP's
// callbacks compare r4 with the bytes left and copy that many (0x10011ee8, 0x10011f60).
typedef unsigned int (*PKWAREREADPROC)(char *buf, unsigned int size, void *param);
typedef void (*PKWAREWRITEPROC)(char *buf, unsigned int size, void *param);

// The documented pklib signature passes type and dsize by pointer. The Mac build takes them by
// value: Compress loads r7 = type and r8 = 0x1000 (dsize) as plain values (0x10012040,
// 0x1001204c), and implode keeps them in r28/r27 without dereferencing them.
unsigned int implode(PKWAREREADPROC read_buf, PKWAREWRITEPROC write_buf, char *work_buf, void *param,
                     unsigned int type, unsigned int dsize);

// ============================================================================================
// Internet Config (ICCAPI glue)
// ============================================================================================

typedef SInt32 ICError;
typedef UInt32 ICAttr;
typedef struct OpaqueICInstance *ICInstance;

#pragma pack(push, 2)
struct ICDirSpec {
/*0x00*/ SInt16 vRefNum;
/*0x02*/ SInt32 dirID;
};                                      // 6
typedef struct ICDirSpec ICDirSpec;
typedef ICDirSpec ICDirSpecArray[4];
typedef ICDirSpecArray *ICDirSpecArrayPtr;

// The helper record Internet Config stores under "Helper\xA5<scheme>".
struct ICAppSpec {
/*0x00*/ OSType fCreator;
/*0x04*/ Str63 name;
};                                      // 0x44
typedef struct ICAppSpec ICAppSpec;
#pragma pack(pop)

// Selector 0: Gestalt('cpnt'), OpenDefaultComponent('PREF','ICAp'), then ICStart.
pascal ICError ICStart(ICInstance *inst, OSType signature);
// Selector 1, then CloseComponent.
pascal ICError ICStop(ICInstance inst);
// Component-only glue: returns the instance itself.
pascal ICError ICGetComponentInstance(ICInstance inst, ComponentInstance *componentInst);
// Selector 2.
pascal ICError ICFindConfigFile(ICInstance inst, SInt16 count, ICDirSpecArrayPtr folders);
// Selector 6.
pascal ICError ICGetPref(ICInstance inst, ConstStr255Param key, ICAttr *attr, Ptr buf, SInt32 *size);
// Selector 16.
pascal ICError ICParseURL(ICInstance inst, ConstStr255Param hint, Ptr data, SInt32 len, SInt32 *selStart,
                          SInt32 *selEnd, Handle url);
// Selector 17.
pascal ICError ICLaunchURL(ICInstance inst, ConstStr255Param hint, Ptr data, SInt32 len, SInt32 *selStart,
                           SInt32 *selEnd);

// ============================================================================================
// MoreFiles
// ============================================================================================

// FullPath.c: the full pathname of a file or folder, in a new handle (not NUL-terminated).
pascal OSErr FSpGetFullPath(const FSSpec *spec, short *fullPathLength, Handle *fullPath);

// MoreFilesExtras.c: PBXGetVolInfoSync when the trap is implemented, else _FSDispatch 0x12.
pascal OSErr PBXGetVolInfoSyncGlue(XVolumeParamPtr paramBlock);

#ifdef __cplusplus
}
#endif
