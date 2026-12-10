// MacToolbox.h - ours, not Apple's header.
//
// Written by hand from Apple's public API documentation (Inside Macintosh and the documented
// Toolbox API: names, prototypes, structure layouts, constants). It declares only what the
// reconstructed StarInstaller (the Diablo II classic Mac OS installer, Metrowerks CodeWarrior,
// PowerPC, 2000) uses from InterfaceLib and the other system fragments it imports.
//
// How the layer is meant to be read:
// - Every Toolbox structure is laid out with 68k alignment, as CodeWarrior's `options align=mac68k`
//   lays it out on PowerPC: 2-byte packing via #pragma pack(push, 2). Field offsets are annotated
//   for the 32-bit PowerPC target and are what a structural check compares with the binary.
// - Integer widths are fixed (SInt16/SInt32 etc. from <stdint.h>); `long` is never used for a
//   32-bit field, so the header also compiles on 64-bit hosts (where pointer fields grow and the
//   annotated offsets no longer hold - that is expected, only the 32-bit target is laid out).
// - `pascal` is defined empty: on PowerPC the Toolbox uses the ordinary C calling convention.
//   It is kept in prototypes as documentation.
// - UPP types are UniversalProcPtr (pointer to a RoutineDescriptor), as on a CFM PowerPC build;
//   the installer builds its descriptors itself with NewRoutineDescriptor.
// - `qd` is not declared here: the installer imports it from the Storm fragment (MacStorm.h).
// - Anything not certain from the documentation is marked `// unsure:`.
#pragma once

#include <stdint.h>
#include <stddef.h>

#ifndef pascal
#define pascal
#endif

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================================
// Types
// ============================================================================================

typedef int8_t SInt8;
typedef uint8_t UInt8;
typedef int16_t SInt16;
typedef uint16_t UInt16;
typedef int32_t SInt32;
typedef uint32_t UInt32;
typedef int64_t SInt64;
typedef uint64_t UInt64;

typedef SInt8 SignedByte;
typedef UInt8 Byte;
typedef unsigned char Boolean;
typedef SInt16 OSErr;
typedef SInt32 OSStatus;
typedef UInt32 OSType;
typedef OSType ResType;
typedef UInt32 FourCharCode;
typedef SInt32 Fixed;
typedef SInt32 Fract;
typedef SInt32 Size;
typedef char *Ptr;
typedef Ptr *Handle;
typedef SInt32 (*ProcPtr)(void);
typedef ProcPtr *ProcHandle;
typedef SInt16 ScriptCode;
typedef UInt8 Style;
typedef SInt16 CharParameter;
typedef SInt16 QDErr;

typedef unsigned char Str255[256];
typedef unsigned char Str63[64];
typedef unsigned char Str32[33];
typedef unsigned char Str31[32];
typedef unsigned char Str27[28];
typedef unsigned char Str15[16];
typedef unsigned char *StringPtr;
typedef StringPtr *StringHandle;
typedef const unsigned char *ConstStringPtr;
typedef const unsigned char *ConstStr255Param;
typedef const unsigned char *ConstStr63Param;
typedef const unsigned char *ConstStr31Param;

#ifndef NULL
#define NULL 0
#endif
#ifndef nil
#define nil 0
#endif

enum { noErr = 0 };
enum { kNilOptions = 0 };

#pragma pack(push, 2)

struct Point {
/*0x00*/ SInt16 v;
/*0x02*/ SInt16 h;
};                                      // 4
typedef struct Point Point;
typedef Point *PointPtr;

struct Rect {
/*0x00*/ SInt16 top;
/*0x02*/ SInt16 left;
/*0x04*/ SInt16 bottom;
/*0x06*/ SInt16 right;
};                                      // 8
typedef struct Rect Rect;
typedef Rect *RectPtr;

// Packed BCD-free version record ('vers' resource head, SndSoundManagerVersion result).
struct NumVersion {
/*0x00*/ UInt8 majorRev;
/*0x01*/ UInt8 minorAndBugRev;
/*0x02*/ UInt8 stage;
/*0x03*/ UInt8 nonRelRev;
};                                      // 4
typedef struct NumVersion NumVersion;

struct QElem {
/*0x00*/ struct QElem *qLink;
/*0x04*/ SInt16 qType;
/*0x06*/ SInt16 qData[1];
};
typedef struct QElem QElem;
typedef QElem *QElemPtr;

struct QHdr {
/*0x00*/ SInt16 qFlags;
/*0x02*/ QElemPtr qHead;
/*0x06*/ QElemPtr qTail;
};                                      // 10
typedef struct QHdr QHdr;
typedef QHdr *QHdrPtr;

#pragma pack(pop)

// ============================================================================================
// Mixed Mode
// ============================================================================================

typedef UInt32 ProcInfoType;
typedef SInt8 ISAType;
typedef SInt8 RTAType;
typedef UInt16 RoutineFlagsType;
typedef UInt8 RDFlagsType;
typedef UInt16 CallingConventionType;

#pragma pack(push, 2)

struct RoutineRecord {
/*0x00*/ ProcInfoType procInfo;
/*0x04*/ SInt8 reserved1;
/*0x05*/ ISAType ISA;
/*0x06*/ RoutineFlagsType routineFlags;
/*0x08*/ ProcPtr procDescriptor;
/*0x0c*/ UInt32 reserved2;
/*0x10*/ UInt32 selector;
};                                      // 20
typedef struct RoutineRecord RoutineRecord;

struct RoutineDescriptor {
/*0x00*/ UInt16 goMixedModeTrap;
/*0x02*/ SInt8 version;
/*0x03*/ RDFlagsType routineDescriptorFlags;
/*0x04*/ UInt32 reserved1;
/*0x08*/ UInt8 reserved2;
/*0x09*/ UInt8 selectorInfo;
/*0x0a*/ SInt16 routineCount;
/*0x0c*/ RoutineRecord routineRecords[1];
};                                      // 32
typedef struct RoutineDescriptor RoutineDescriptor;
typedef RoutineDescriptor *UniversalProcPtr;
typedef UniversalProcPtr *UniversalProcHandle;

#pragma pack(pop)

enum {
    kM68kISA = 0,
    kPowerPCISA = 1
};

enum {
    kOld68kRTA = 0 << 4,
    kPowerPCRTA = 0 << 4,
    kCFM68kRTA = 1 << 4
};

enum {
    _MixedModeMagic = 0xAAFE,
    kRoutineDescriptorVersion = 7
};

enum {
    kSelectorsAreNotIndexable = 0x00,
    kSelectorsAreIndexable = 0x01
};

enum {
    kPascalStackBased = 0,
    kCStackBased = 1,
    kRegisterBased = 2,
    kThinkCStackBased = 5,
    kD0DispatchedPascalStackBased = 8,
    kD0DispatchedCStackBased = 9,
    kD1DispatchedPascalStackBased = 12,
    kStackDispatchedPascalStackBased = 14,
    kSpecialCase = 15
};

enum {
    kNoByteCode = 0,
    kOneByteCode = 1,
    kTwoByteCode = 2,
    kFourByteCode = 3
};

enum {
    kCallingConventionWidth = 4,
    kCallingConventionPhase = 0,
    kCallingConventionMask = 0xF,
    kResultSizeWidth = 2,
    kResultSizePhase = 4,
    kResultSizeMask = 0x30,
    kStackParameterWidth = 2,
    kStackParameterPhase = 6,
    kStackParameterMask = (SInt32)0xFFFFFFC0,
    kRegisterResultLocationWidth = 5,
    kRegisterResultLocationPhase = 6,
    kRegisterParameterWidth = 5,
    kRegisterParameterPhase = 11,
    kRegisterParameterMask = 0x7FFFF800,
    kRegisterParameterSizePhase = 0,
    kRegisterParameterSizeWidth = 2,
    kRegisterParameterWhichPhase = 2,
    kRegisterParameterWhichWidth = 3
};

// 68k register numbers as Mixed Mode encodes them. unsure: the A/D interleave is from memory of
// the documented table.
enum {
    kRegisterD0 = 0,
    kRegisterD1 = 1,
    kRegisterD2 = 2,
    kRegisterD3 = 3,
    kRegisterA0 = 4,
    kRegisterA1 = 5,
    kRegisterA2 = 6,
    kRegisterA3 = 7,
    kRegisterD4 = 8,
    kRegisterD5 = 9,
    kRegisterD6 = 10,
    kRegisterD7 = 11,
    kRegisterA4 = 12,
    kRegisterA5 = 13,
    kRegisterA6 = 14,
    kCCRegisterCBit = 16,
    kCCRegisterVBit = 17,
    kCCRegisterZBit = 18,
    kCCRegisterNBit = 19,
    kCCRegisterXBit = 20
};

// Our own spelling of the documented procInfo-building macros.
#define SIZE_CODE(size) \
    (((size) == 4) ? kFourByteCode : (((size) == 2) ? kTwoByteCode : (((size) == 1) ? kOneByteCode : 0)))
#define RESULT_SIZE(sizeCode) ((ProcInfoType)(sizeCode) << kResultSizePhase)
#define STACK_ROUTINE_PARAMETER(whichParam, sizeCode) \
    ((ProcInfoType)(sizeCode) << (kStackParameterPhase + (((whichParam) - 1) * kStackParameterWidth)))
// unsure: register-based encoding below follows the documented phases/widths above.
#define REGISTER_RESULT_LOCATION(whichReg) ((ProcInfoType)(whichReg) << kRegisterResultLocationPhase)
#define REGISTER_ROUTINE_PARAMETER(whichParam, whichReg, sizeCode) \
    ((((ProcInfoType)(sizeCode) << kRegisterParameterSizePhase) | \
      ((ProcInfoType)(whichReg) << kRegisterParameterWhichPhase)) \
     << (kRegisterParameterPhase + (((whichParam) - 1) * kRegisterParameterWidth)))

enum {
    uppModalFilterProcInfo = kPascalStackBased | RESULT_SIZE(SIZE_CODE(sizeof(Boolean))) |
                             STACK_ROUTINE_PARAMETER(1, SIZE_CODE(4)) |
                             STACK_ROUTINE_PARAMETER(2, SIZE_CODE(4)) |
                             STACK_ROUTINE_PARAMETER(3, SIZE_CODE(4)),
    uppControlActionProcInfo = kPascalStackBased | STACK_ROUTINE_PARAMETER(1, SIZE_CODE(4)) |
                               STACK_ROUTINE_PARAMETER(2, SIZE_CODE(2)),
    uppAEEventHandlerProcInfo = kPascalStackBased | RESULT_SIZE(SIZE_CODE(2)) |
                                STACK_ROUTINE_PARAMETER(1, SIZE_CODE(4)) |
                                STACK_ROUTINE_PARAMETER(2, SIZE_CODE(4)) |
                                STACK_ROUTINE_PARAMETER(3, SIZE_CODE(4)),
    uppDlgHookYDProcInfo = kPascalStackBased | RESULT_SIZE(SIZE_CODE(2)) |
                           STACK_ROUTINE_PARAMETER(1, SIZE_CODE(2)) |
                           STACK_ROUTINE_PARAMETER(2, SIZE_CODE(4)) |
                           STACK_ROUTINE_PARAMETER(3, SIZE_CODE(4)),
    uppModalFilterYDProcInfo = kPascalStackBased | RESULT_SIZE(SIZE_CODE(sizeof(Boolean))) |
                               STACK_ROUTINE_PARAMETER(1, SIZE_CODE(4)) |
                               STACK_ROUTINE_PARAMETER(2, SIZE_CODE(4)) |
                               STACK_ROUTINE_PARAMETER(3, SIZE_CODE(4)) |
                               STACK_ROUTINE_PARAMETER(4, SIZE_CODE(4)),
    uppThreadEntryProcInfo = kPascalStackBased | RESULT_SIZE(SIZE_CODE(4)) |
                             STACK_ROUTINE_PARAMETER(1, SIZE_CODE(4)),
    uppUserItemProcInfo = kPascalStackBased | STACK_ROUTINE_PARAMETER(1, SIZE_CODE(4)) |
                          STACK_ROUTINE_PARAMETER(2, SIZE_CODE(2))
};

pascal UniversalProcPtr NewRoutineDescriptor(ProcPtr theProc, ProcInfoType theProcInfo, ISAType theISA);
pascal void DisposeRoutineDescriptor(UniversalProcPtr theUPP);
SInt32 CallUniversalProc(UniversalProcPtr theProcPtr, ProcInfoType procInfo, ...);
SInt32 CallOSTrapUniversalProc(UniversalProcPtr theProc, ProcInfoType procInfo, ...);

// Code Fragment Manager: what a weak import resolves to when its library is missing.
#define kUnresolvedCFragSymbolAddress 0

// UPP types. On a CFM PowerPC build each is a UniversalProcPtr.
typedef UniversalProcPtr ModalFilterUPP;
typedef UniversalProcPtr ModalFilterYDUPP;
typedef UniversalProcPtr ControlActionUPP;
typedef UniversalProcPtr DlgHookYDUPP;
typedef UniversalProcPtr FileFilterYDUPP;
typedef UniversalProcPtr ActivateYDUPP;
typedef UniversalProcPtr UserItemUPP;
typedef UniversalProcPtr AEEventHandlerUPP;
typedef UniversalProcPtr AEIdleUPP;
typedef UniversalProcPtr AEFilterUPP;
typedef UniversalProcPtr ThreadEntryUPP;
typedef UniversalProcPtr SndCallBackUPP;
typedef UniversalProcPtr IOCompletionUPP;
typedef UniversalProcPtr WordBreakUPP;
typedef UniversalProcPtr TEClickLoopUPP;
typedef UniversalProcPtr HighHookUPP;
typedef UniversalProcPtr CaretHookUPP;
typedef UniversalProcPtr ComponentRoutineUPP;

// ============================================================================================
// Trap Manager
// ============================================================================================

typedef SInt8 TrapType;
enum {
    kOSTrapType = 0,
    kToolboxTrapType = 1
};

pascal UniversalProcPtr NGetTrapAddress(UInt16 trapNum, TrapType tTyp);

// ============================================================================================
// Memory Manager
// ============================================================================================

enum {
    memFullErr = -108,
    nilHandleErr = -109,
    memWZErr = -111,
    memPurErr = -112,
    memLockedErr = -117
};

pascal void MaxApplZone(void);
pascal void MoreMasters(void);
pascal Handle NewHandle(Size byteCount);
pascal Handle NewHandleClear(Size byteCount);
pascal Ptr NewPtr(Size byteCount);
pascal void DisposePtr(Ptr p);
pascal void DisposeHandle(Handle h);
pascal Size GetHandleSize(Handle h);
pascal Size InlineGetHandleSize(Handle h);     // InterfaceLib export, same contract as GetHandleSize
pascal void SetHandleSize(Handle h, Size newSize);
pascal void HLock(Handle h);
pascal void HUnlock(Handle h);
pascal SInt8 HGetState(Handle h);
pascal void HSetState(Handle h, SInt8 flags);
pascal OSErr MemError(void);
pascal void BlockMove(const void *srcPtr, void *destPtr, Size byteCount);
pascal void BlockMoveData(const void *srcPtr, void *destPtr, Size byteCount);
pascal OSErr PtrToHand(const void *srcPtr, Handle *dstHndl, SInt32 size);
pascal OSErr HandToHand(Handle *theHndl);

// ============================================================================================
// Low-memory accessors
// ============================================================================================

pascal UInt8 LMGetResLoad(void);
pascal void LMSetResLoad(UInt8 value);
pascal SInt16 LMGetSysEvtMask(void);
pascal void LMSetSysEvtMask(SInt16 value);

// ============================================================================================
// QuickDraw and QDOffscreen
// ============================================================================================

#pragma pack(push, 2)

struct Pattern {
/*0x00*/ UInt8 pat[8];
};                                      // 8
typedef struct Pattern Pattern;
typedef const Pattern *ConstPatternParam;

typedef SInt16 Bits16[16];

struct Cursor {
/*0x00*/ Bits16 data;
/*0x20*/ Bits16 mask;
/*0x40*/ Point hotSpot;
};                                      // 68
typedef struct Cursor Cursor;
typedef Cursor *CursPtr;
typedef CursPtr *CursHandle;

struct BitMap {
/*0x00*/ Ptr baseAddr;
/*0x04*/ SInt16 rowBytes;
/*0x06*/ Rect bounds;
};                                      // 14
typedef struct BitMap BitMap;
typedef BitMap *BitMapPtr;
typedef BitMapPtr *BitMapHandle;

struct MacRegion {
/*0x00*/ UInt16 rgnSize;
/*0x02*/ Rect rgnBBox;
};                                      // 10 (+ variable data)
typedef struct MacRegion MacRegion;
typedef MacRegion Region;
typedef MacRegion *RgnPtr;
typedef RgnPtr *RgnHandle;

struct RGBColor {
/*0x00*/ UInt16 red;
/*0x02*/ UInt16 green;
/*0x04*/ UInt16 blue;
};                                      // 6
typedef struct RGBColor RGBColor;
typedef RGBColor *RGBColorPtr;

struct ColorSpec {
/*0x00*/ SInt16 value;
/*0x02*/ RGBColor rgb;
};                                      // 8
typedef struct ColorSpec ColorSpec;

struct ColorTable {
/*0x00*/ SInt32 ctSeed;
/*0x04*/ SInt16 ctFlags;
/*0x06*/ SInt16 ctSize;
/*0x08*/ ColorSpec ctTable[1];
};                                      // 16
typedef struct ColorTable ColorTable;
typedef ColorTable *CTabPtr;
typedef CTabPtr *CTabHandle;

struct PixMap {
/*0x00*/ Ptr baseAddr;
/*0x04*/ SInt16 rowBytes;
/*0x06*/ Rect bounds;
/*0x0e*/ SInt16 pmVersion;
/*0x10*/ SInt16 packType;
/*0x12*/ SInt32 packSize;
/*0x16*/ Fixed hRes;
/*0x1a*/ Fixed vRes;
/*0x1e*/ SInt16 pixelType;
/*0x20*/ SInt16 pixelSize;
/*0x22*/ SInt16 cmpCount;
/*0x24*/ SInt16 cmpSize;
/*0x26*/ SInt32 planeBytes;
/*0x2a*/ CTabHandle pmTable;
/*0x2e*/ SInt32 pmReserved;
};                                      // 50
typedef struct PixMap PixMap;
typedef PixMap *PixMapPtr;
typedef PixMapPtr *PixMapHandle;

struct PixPat {
/*0x00*/ SInt16 patType;
/*0x02*/ PixMapHandle patMap;
/*0x06*/ Handle patData;
/*0x0a*/ Handle patXData;
/*0x0e*/ SInt16 patXValid;
/*0x10*/ Handle patXMap;
/*0x14*/ Pattern pat1Data;
};                                      // 28
typedef struct PixPat PixPat;
typedef PixPat *PixPatPtr;
typedef PixPatPtr *PixPatHandle;

typedef struct QDProcs QDProcs;         // opaque: the installer never touches the bottlenecks
typedef QDProcs *QDProcsPtr;
typedef struct CQDProcs CQDProcs;
typedef CQDProcs *CQDProcsPtr;

struct GrafPort {
/*0x00*/ SInt16 device;
/*0x02*/ BitMap portBits;
/*0x10*/ Rect portRect;
/*0x18*/ RgnHandle visRgn;
/*0x1c*/ RgnHandle clipRgn;
/*0x20*/ Pattern bkPat;
/*0x28*/ Pattern fillPat;
/*0x30*/ Point pnLoc;
/*0x34*/ Point pnSize;
/*0x38*/ SInt16 pnMode;
/*0x3a*/ Pattern pnPat;
/*0x42*/ SInt16 pnVis;
/*0x44*/ SInt16 txFont;
/*0x46*/ Style txFace;
/*0x47*/ UInt8 filler;
/*0x48*/ SInt16 txMode;
/*0x4a*/ SInt16 txSize;
/*0x4c*/ Fixed spExtra;
/*0x50*/ SInt32 fgColor;
/*0x54*/ SInt32 bkColor;
/*0x58*/ SInt16 colrBit;
/*0x5a*/ SInt16 patStretch;
/*0x5c*/ Handle picSave;
/*0x60*/ Handle rgnSave;
/*0x64*/ Handle polySave;
/*0x68*/ QDProcsPtr grafProcs;
};                                      // 108
typedef struct GrafPort GrafPort;
typedef GrafPort *GrafPtr;

struct CGrafPort {
/*0x00*/ SInt16 device;
/*0x02*/ PixMapHandle portPixMap;
/*0x06*/ SInt16 portVersion;
/*0x08*/ Handle grafVars;
/*0x0c*/ SInt16 chExtra;
/*0x0e*/ SInt16 pnLocHFrac;
/*0x10*/ Rect portRect;
/*0x18*/ RgnHandle visRgn;
/*0x1c*/ RgnHandle clipRgn;
/*0x20*/ PixPatHandle bkPixPat;
/*0x24*/ RGBColor rgbFgColor;
/*0x2a*/ RGBColor rgbBkColor;
/*0x30*/ Point pnLoc;
/*0x34*/ Point pnSize;
/*0x38*/ SInt16 pnMode;
/*0x3a*/ PixPatHandle pnPixPat;
/*0x3e*/ PixPatHandle fillPixPat;
/*0x42*/ SInt16 pnVis;
/*0x44*/ SInt16 txFont;
/*0x46*/ Style txFace;
/*0x47*/ UInt8 filler;
/*0x48*/ SInt16 txMode;
/*0x4a*/ SInt16 txSize;
/*0x4c*/ Fixed spExtra;
/*0x50*/ SInt32 fgColor;
/*0x54*/ SInt32 bkColor;
/*0x58*/ SInt16 colrBit;
/*0x5a*/ SInt16 patStretch;
/*0x5c*/ Handle picSave;
/*0x60*/ Handle rgnSave;
/*0x64*/ Handle polySave;
/*0x68*/ CQDProcsPtr grafProcs;
};                                      // 108
typedef struct CGrafPort CGrafPort;
typedef CGrafPort *CGrafPtr;
typedef CGrafPtr GWorldPtr;

typedef struct ITab ITab;
typedef ITab *ITabPtr;
typedef ITabPtr *ITabHandle;
typedef struct SProcRec SProcRec;
typedef SProcRec *SProcPtr;
typedef SProcPtr *SProcHndl;
typedef struct CProcRec CProcRec;
typedef CProcRec *CProcPtr;
typedef CProcPtr *CProcHndl;

struct GDevice {
/*0x00*/ SInt16 gdRefNum;
/*0x02*/ SInt16 gdID;
/*0x04*/ SInt16 gdType;
/*0x06*/ ITabHandle gdITable;
/*0x0a*/ SInt16 gdResPref;
/*0x0c*/ SProcHndl gdSearchProc;
/*0x10*/ CProcHndl gdCompProc;
/*0x14*/ SInt16 gdFlags;
/*0x16*/ PixMapHandle gdPMap;
/*0x1a*/ SInt32 gdRefCon;
/*0x1e*/ struct GDevice **gdNextGD;
/*0x22*/ Rect gdRect;
/*0x2a*/ SInt32 gdMode;
/*0x2e*/ SInt16 gdCCBytes;
/*0x30*/ SInt16 gdCCDepth;
/*0x32*/ Handle gdCCXData;
/*0x36*/ Handle gdCCXMask;
/*0x3a*/ SInt32 gdReserved;
};                                      // 62
typedef struct GDevice GDevice;
typedef GDevice *GDPtr;
typedef GDPtr *GDHandle;

// The QuickDraw globals record of a PowerPC application. Not imported from InterfaceLib here:
// the installer takes `qd` from Storm (see MacStorm.h).
struct QDGlobals {
/*0x00*/ char privates[76];
/*0x4c*/ SInt32 randSeed;
/*0x50*/ BitMap screenBits;
/*0x5e*/ Cursor arrow;
/*0xa2*/ Pattern dkGray;
/*0xaa*/ Pattern ltGray;
/*0xb2*/ Pattern gray;
/*0xba*/ Pattern black;
/*0xc2*/ Pattern white;
/*0xca*/ GrafPtr thePort;
};                                      // 206
typedef struct QDGlobals QDGlobals;
typedef QDGlobals *QDGlobalsPtr;

#pragma pack(pop)

typedef UInt32 GWorldFlags;

enum {
    // transfer modes
    srcCopy = 0,
    srcOr = 1,
    srcXor = 2,
    srcBic = 3,
    notSrcCopy = 4,
    notSrcOr = 5,
    notSrcXor = 6,
    notSrcBic = 7,
    patCopy = 8,
    patOr = 9,
    patXor = 10,
    patBic = 11,
    blend = 32,
    addPin = 33,
    addOver = 34,
    subPin = 35,
    transparent = 36,
    addMax = 37,
    adMax = 37,
    subOver = 38,
    adMin = 39,
    ditherCopy = 64,
    hilite = 50
};

enum {
    // the eight old-style QuickDraw colors (ForeColor/BackColor)
    blackColor = 33,
    whiteColor = 30,
    redColor = 205,
    greenColor = 341,
    blueColor = 409,
    cyanColor = 273,
    magentaColor = 137,
    yellowColor = 69
};

enum {
    // Style bits
    normal = 0,
    bold = 1,
    italic = 2,
    underline = 4,
    outline = 8,
    shadow = 0x10,
    condense = 0x20,
    extend = 0x40
};

enum {
    // GWorldFlags
    pixPurge = 1L << 0,
    noNewDevice = 1L << 1,
    useTempMem = 1L << 2,
    keepLocal = 1L << 3,
    pixelsPurgeable = 1L << 6,
    pixelsLocked = 1L << 7,
    mapPix = 1L << 16,
    newDepth = 1L << 17,
    alignPix = 1L << 18,
    newRowBytes = 1L << 19,
    reallocPix = 1L << 20,
    clipPix = 1L << 28,
    stretchPix = 1L << 29,
    ditherPix = 1L << 30,
    gwFlagErr = (SInt32)(1UL << 31)
};

enum {
    // cursor IDs
    iBeamCursor = 1,
    crossCursor = 2,
    plusCursor = 3,
    watchCursor = 4
};

pascal void GetPort(GrafPtr *port);
pascal void SetPort(GrafPtr port);
pascal void InsetRect(Rect *r, SInt16 dh, SInt16 dv);
pascal Boolean PtInRect(Point pt, const Rect *r);
pascal void FrameRect(const Rect *r);
pascal void ForeColor(SInt32 color);
pascal void BackColor(SInt32 color);
pascal void CopyBits(const BitMap *srcBits, const BitMap *dstBits, const Rect *srcRect,
                     const Rect *dstRect, SInt16 mode, RgnHandle maskRgn);
pascal void GlobalToLocal(Point *pt);
// globalPtr is &qd.thePort.
pascal void InitGraf(void *globalPtr);
pascal void InitCursor(void);
pascal void SetCursor(const Cursor *crsr);
pascal CursHandle GetCursor(SInt16 cursorID);
pascal SInt32 GetCTSeed(void);
pascal Fixed FixRatio(SInt16 numer, SInt16 denom);
pascal RgnHandle GetGrayRgn(void);

pascal QDErr NewGWorld(GWorldPtr *offscreenGWorld, SInt16 pixelDepth, const Rect *boundsRect,
                       CTabHandle cTable, GDHandle aGDevice, GWorldFlags flags);
pascal void DisposeGWorld(GWorldPtr offscreenGWorld);
pascal void SetGWorld(CGrafPtr port, GDHandle gdh);
pascal void GetGWorld(CGrafPtr *port, GDHandle *gdh);
pascal PixMapHandle GetGWorldPixMap(GWorldPtr offscreenGWorld);
pascal Boolean LockPixels(PixMapHandle pm);
pascal Ptr GetPixBaseAddr(PixMapHandle pm);

// ============================================================================================
// Fonts
// ============================================================================================

enum {
    systemFont = 0,
    applFont = 1,
    kFontIDNewYork = 2,
    kFontIDGeneva = 3,
    kFontIDMonaco = 4,
    kFontIDTimes = 20,
    kFontIDHelvetica = 21,
    kFontIDCourier = 22
};

pascal void InitFonts(void);

// ============================================================================================
// Windows
// ============================================================================================

typedef struct ControlRecord ControlRecord;
typedef ControlRecord *ControlPtr;
typedef ControlPtr *ControlHandle;
typedef ControlHandle ControlRef;

typedef struct Picture Picture;
typedef Picture *PicPtr;
typedef PicPtr *PicHandle;

typedef GrafPtr WindowPtr;
typedef WindowPtr WindowRef;

#pragma pack(push, 2)

struct WindowRecord {
/*0x00*/ GrafPort port;
/*0x6c*/ SInt16 windowKind;
/*0x6e*/ Boolean visible;
/*0x6f*/ Boolean hilited;
/*0x70*/ Boolean goAwayFlag;
/*0x71*/ Boolean spareFlag;
/*0x72*/ RgnHandle strucRgn;
/*0x76*/ RgnHandle contRgn;
/*0x7a*/ RgnHandle updateRgn;
/*0x7e*/ Handle windowDefProc;
/*0x82*/ Handle dataHandle;
/*0x86*/ StringHandle titleHandle;
/*0x8a*/ SInt16 titleWidth;
/*0x8c*/ ControlHandle controlList;
/*0x90*/ struct WindowRecord *nextWindow;
/*0x94*/ PicHandle windowPic;
/*0x98*/ SInt32 refCon;
};                                      // 156
typedef struct WindowRecord WindowRecord;
typedef WindowRecord *WindowPeek;

#pragma pack(pop)

enum {
    // FindWindow part codes
    inDesk = 0,
    inNoWindow = 0,
    inMenuBar = 1,
    inSysWindow = 2,
    inContent = 3,
    inDrag = 4,
    inGrow = 5,
    inGoAway = 6,
    inZoomIn = 7,
    inZoomOut = 8,
    inCollapseBox = 11
};

enum {
    // window kinds
    kDialogWindowKind = 2,
    kApplicationWindowKind = 8,
    dialogKind = 2,
    userKind = 8
};

enum {
    // window definition IDs
    documentProc = 0,
    dBoxProc = 1,
    plainDBox = 2,
    altDBoxProc = 3,
    noGrowDocProc = 4,
    movableDBoxProc = 5,
    zoomDocProc = 8,
    zoomNoGrow = 12,
    rDocProc = 16
};

pascal void InitWindows(void);
pascal WindowPtr GetNewCWindow(SInt16 windowID, void *wStorage, WindowPtr behind);
pascal void DisposeWindow(WindowPtr window);
pascal void ShowWindow(WindowPtr window);
pascal void HiliteWindow(WindowPtr window, Boolean fHilite);
pascal void DragWindow(WindowPtr window, Point startPt, const Rect *boundsRect);
pascal SInt16 FindWindow(Point thePoint, WindowPtr *window);
pascal WindowPtr FrontWindow(void);
pascal void BeginUpdate(WindowPtr window);
pascal void EndUpdate(WindowPtr window);
pascal SInt32 GetWRefCon(WindowPtr window);

// ============================================================================================
// Controls and Appearance
// ============================================================================================

typedef SInt16 ControlPartCode;

#pragma pack(push, 2)

struct ControlRecord {
/*0x00*/ ControlHandle nextControl;
/*0x04*/ WindowPtr contrlOwner;
/*0x08*/ Rect contrlRect;
/*0x10*/ UInt8 contrlVis;
/*0x11*/ UInt8 contrlHilite;
/*0x12*/ SInt16 contrlValue;
/*0x14*/ SInt16 contrlMin;
/*0x16*/ SInt16 contrlMax;
/*0x18*/ Handle contrlDefProc;
/*0x1c*/ Handle contrlData;
/*0x20*/ ControlActionUPP contrlAction;
/*0x24*/ SInt32 contrlRfCon;
/*0x28*/ Str255 contrlTitle;
};                                      // 296

#pragma pack(pop)

enum {
    // part codes
    kControlNoPart = 0,
    kControlIndicatorPart = 129,
    kControlDisabledPart = 254,
    kControlInactivePart = 255,
    kControlEntireControl = 0,
    kControlLabelPart = 1,
    kControlMenuPart = 2,
    kControlTrianglePart = 4,
    kControlEditTextPart = 5,
    kControlPicturePart = 6,
    kControlIconPart = 7,
    kControlClockPart = 8,
    kControlListBoxPart = 24,
    kControlListBoxDoubleClickPart = 25,
    kControlImageWellPart = 26,
    kControlRadioGroupPart = 27,
    kControlButtonPart = 10,
    kControlCheckBoxPart = 11,
    kControlRadioButtonPart = 11,
    kControlUpButtonPart = 20,
    kControlDownButtonPart = 21,
    kControlPageUpPart = 22,
    kControlPageDownPart = 23,
    inButton = 10,
    inCheckBox = 11,
    inUpButton = 20,
    inDownButton = 21,
    inPageUp = 22,
    inPageDown = 23,
    inThumb = 129
};

enum {
    // control definition IDs
    pushButProc = 0,
    checkBoxProc = 1,
    radioButProc = 2,
    scrollBarProc = 16,
    popupMenuProc = 1008,
    kControlProgressBarProc = 80,
    kControlStaticTextProc = 288,
    kControlEditTextProc = 272,
    kControlUserPaneProc = 256
};

enum {
    // control data tags (four-char codes)
    kControlEditTextTextTag = 0x74657874,           // 'text'
    kControlEditTextKeyFilterTag = 0x666C7472,      // 'fltr'
    kControlEditTextSelectionTag = 0x73656C65,      // 'sele'
    kControlEditTextPasswordTag = 0x70617373,       // 'pass'
    kControlEditTextTEHandleTag = 0x74652020,       // 'te  '
    kControlStaticTextTextTag = 0x74657874,         // 'text'
    kControlStaticTextStyleTag = 0x666F6E74,        // 'font'
    kControlFontStyleTag = 0x666F6E74,              // 'font'
    kControlKeyFilterTag = 0x666C7472,              // 'fltr'
    kControlProgressBarIndeterminateTag = 0x696E6465, // 'inde'
    kControlPushButtonDefaultTag = 0x646C6674,      // 'dflt'
    kControlUserPaneDrawProcTag = 0x64726177        // 'draw'
};

#pragma pack(push, 2)

struct ControlEditTextSelectionRec {
/*0x00*/ SInt16 selStart;
/*0x02*/ SInt16 selEnd;
};                                      // 4
typedef struct ControlEditTextSelectionRec ControlEditTextSelectionRec;

#pragma pack(pop)

enum {
    appearanceBadBrushIndexErr = -30560,
    errDataNotSupported = -30531,
    errControlsAlreadyExist = -30584,
    errInvalidPartCode = -30588
};

pascal OSStatus RegisterAppearanceClient(void);
pascal OSErr DeactivateControl(ControlHandle inControl);
pascal OSErr SetControlData(ControlHandle inControl, ControlPartCode inPart, ResType inTagName,
                            Size inSize, Ptr inData);
pascal OSErr GetRootControl(WindowPtr inWindow, ControlHandle *outControl);
pascal SInt32 GetControlReference(ControlHandle theControl);
pascal void SetControlReference(ControlHandle theControl, SInt32 data);
pascal void GetControlTitle(ControlHandle theControl, Str255 title);
pascal void Draw1Control(ControlHandle theControl);
pascal void SetControlMaximum(ControlHandle theControl, SInt16 newMaximum);
pascal void SetControlMinimum(ControlHandle theControl, SInt16 newMinimum);
pascal void SetControlValue(ControlHandle theControl, SInt16 newValue);
pascal SInt16 GetControlValue(ControlHandle theControl);
pascal ControlPartCode FindControl(Point testPoint, WindowPtr theWindow, ControlHandle *theControl);
pascal ControlPartCode TrackControl(ControlHandle theControl, Point startPoint, ControlActionUPP actionProc);
pascal void HiliteControl(ControlHandle theControl, ControlPartCode hiliteState);

// The routine behind ControlActionUPP.
typedef pascal void (*ControlActionProcPtr)(ControlHandle theControl, ControlPartCode partCode);

// ============================================================================================
// Menus
// ============================================================================================

#pragma pack(push, 2)

struct MenuInfo {
/*0x00*/ SInt16 menuID;
/*0x02*/ SInt16 menuWidth;
/*0x04*/ SInt16 menuHeight;
/*0x06*/ Handle menuProc;
/*0x0a*/ SInt32 enableFlags;
/*0x0e*/ Str255 menuData;
};                                      // 270
typedef struct MenuInfo MenuInfo;
typedef MenuInfo *MenuPtr;
typedef MenuPtr *MenuHandle;
typedef MenuHandle MenuRef;

#pragma pack(pop)

enum {
    noMark = 0,
    kMenuNoModifiers = 0
};

pascal void InitMenus(void);
pascal void DisableItem(MenuHandle theMenu, SInt16 item);
pascal void EnableItem(MenuHandle theMenu, SInt16 item);
pascal void DrawMenuBar(void);
pascal SInt32 MenuSelect(Point startPt);
pascal SInt32 MenuKey(CharParameter ch);
pascal void AppendResMenu(MenuHandle theMenu, ResType theType);
pascal void GetMenuItemText(MenuHandle theMenu, SInt16 item, Str255 itemString);
pascal MenuHandle GetMenuHandle(SInt16 menuID);
pascal void SetMenuBar(Handle menuList);
pascal Handle GetNewMBar(SInt16 menuBarID);
pascal void HiliteMenu(SInt16 menuID);
pascal SInt16 CountMItems(MenuHandle theMenu);
pascal SInt16 OpenDeskAcc(ConstStr255Param deskAccName);

// ============================================================================================
// TextEdit
// ============================================================================================

#pragma pack(push, 2)

struct TERec {
/*0x00*/ Rect destRect;
/*0x08*/ Rect viewRect;
/*0x10*/ Rect selRect;
/*0x18*/ SInt16 lineHeight;
/*0x1a*/ SInt16 fontAscent;
/*0x1c*/ Point selPoint;
/*0x20*/ SInt16 selStart;
/*0x22*/ SInt16 selEnd;
/*0x24*/ SInt16 active;
/*0x26*/ WordBreakUPP wordBreak;
/*0x2a*/ TEClickLoopUPP clickLoop;
/*0x2e*/ SInt32 clickTime;
/*0x32*/ SInt16 clickLoc;
/*0x34*/ SInt32 caretTime;
/*0x38*/ SInt16 caretState;
/*0x3a*/ SInt16 just;
/*0x3c*/ SInt16 teLength;
/*0x3e*/ Handle hText;
/*0x42*/ SInt32 hDispatchRec;
/*0x46*/ SInt16 clikStuff;
/*0x48*/ SInt16 crOnly;
/*0x4a*/ SInt16 txFont;
/*0x4c*/ Style txFace;
/*0x4d*/ UInt8 filler;
/*0x4e*/ SInt16 txMode;
/*0x50*/ SInt16 txSize;
/*0x52*/ GrafPtr inPort;
/*0x56*/ HighHookUPP highHook;
/*0x5a*/ CaretHookUPP caretHook;
/*0x5e*/ SInt16 nLines;
/*0x60*/ SInt16 lineStarts[16001];
};                                      // 32098
typedef struct TERec TERec;
typedef TERec *TEPtr;
typedef TEPtr *TEHandle;

struct TextStyle {
/*0x00*/ SInt16 tsFont;
/*0x02*/ Style tsFace;
/*0x03*/ UInt8 filler;
/*0x04*/ SInt16 tsSize;
/*0x06*/ RGBColor tsColor;
};                                      // 12
typedef struct TextStyle TextStyle;
typedef TextStyle *TextStylePtr;
typedef TextStylePtr *TextStyleHandle;

struct ScrpSTElement {
/*0x00*/ SInt32 scrpStartChar;
/*0x04*/ SInt16 scrpHeight;
/*0x06*/ SInt16 scrpAscent;
/*0x08*/ SInt16 scrpFont;
/*0x0a*/ Style scrpFace;
/*0x0b*/ UInt8 filler;
/*0x0c*/ SInt16 scrpSize;
/*0x0e*/ RGBColor scrpColor;
};                                      // 20
typedef struct ScrpSTElement ScrpSTElement;

struct StScrpRec {
/*0x00*/ SInt16 scrpNStyles;
/*0x02*/ ScrpSTElement scrpStyleTab[1];
};                                      // 22
typedef struct StScrpRec StScrpRec;
typedef StScrpRec *StScrpPtr;
typedef StScrpPtr *StScrpHandle;

#pragma pack(pop)

enum {
    teFlushDefault = 0,
    teCenter = 1,
    teFlushRight = -1,
    teFlushLeft = -2,
    teJustLeft = 0,
    teJustCenter = 1,
    teJustRight = -1
};

pascal void TEInit(void);
pascal void TEInsert(const void *text, SInt32 length, TEHandle hTE);
pascal TEHandle TENew(const Rect *destRect, const Rect *viewRect);
pascal TEHandle TEStyleNew(const Rect *destRect, const Rect *viewRect);
pascal SInt32 TEGetHeight(SInt32 endLine, SInt32 startLine, TEHandle hTE);
pascal void TEActivate(TEHandle hTE);
pascal void TEDeactivate(TEHandle hTE);
pascal void TEUpdate(const void *rUpdate, TEHandle hTE);
pascal OSErr TEToScrap(void);
pascal OSErr TEFromScrap(void);
pascal void TEScroll(SInt16 dh, SInt16 dv, TEHandle hTE);
pascal void TEDispose(TEHandle hTE);
pascal void TEStyleInsert(const void *text, SInt32 length, StScrpHandle hST, TEHandle hTE);
pascal void TEDelete(TEHandle hTE);

// ============================================================================================
// Events
// ============================================================================================

typedef UInt16 EventKind;
typedef UInt16 EventMask;
typedef UInt16 EventModifiers;

#pragma pack(push, 2)

struct EventRecord {
/*0x00*/ EventKind what;
/*0x02*/ UInt32 message;
/*0x06*/ UInt32 when;
/*0x0a*/ Point where;
/*0x0e*/ EventModifiers modifiers;
};                                      // 16
typedef struct EventRecord EventRecord;

#pragma pack(pop)

enum {
    nullEvent = 0,
    mouseDown = 1,
    mouseUp = 2,
    keyDown = 3,
    keyUp = 4,
    autoKey = 5,
    updateEvt = 6,
    diskEvt = 7,
    activateEvt = 8,
    osEvt = 15,
    kHighLevelEvent = 23
};

enum {
    mDownMask = 1 << mouseDown,
    mUpMask = 1 << mouseUp,
    keyDownMask = 1 << keyDown,
    keyUpMask = 1 << keyUp,
    autoKeyMask = 1 << autoKey,
    updateMask = 1 << updateEvt,
    diskMask = 1 << diskEvt,
    activMask = 1 << activateEvt,
    highLevelEventMask = 0x0400,
    osMask = 1 << osEvt,
    everyEvent = 0xFFFF
};

enum {
    charCodeMask = 0x000000FF,
    keyCodeMask = 0x0000FF00,
    adbAddrMask = 0x00FF0000,
    osEvtMessageMask = (SInt32)0xFF000000
};

enum {
    // osEvt message codes (high byte of message)
    mouseMovedMessage = 0x00FA,
    suspendResumeMessage = 0x0001,
    resumeFlag = 1,
    convertClipboardFlag = 2
};

enum {
    // modifiers
    activeFlag = 1 << 0,
    btnState = 1 << 7,
    cmdKey = 1 << 8,
    shiftKey = 1 << 9,
    alphaLock = 1 << 10,
    optionKey = 1 << 11,
    controlKey = 1 << 12,
    rightShiftKey = 1 << 13,
    rightOptionKey = 1 << 14,
    rightControlKey = 1 << 15
};

enum {
    kNullCharCode = 0,
    kHomeCharCode = 1,
    kEnterCharCode = 3,
    kEndCharCode = 4,
    kHelpCharCode = 5,
    kBellCharCode = 7,
    kBackspaceCharCode = 8,
    kTabCharCode = 9,
    kLineFeedCharCode = 10,
    kPageUpCharCode = 11,
    kPageDownCharCode = 12,
    kReturnCharCode = 13,
    kFunctionKeyCharCode = 16,
    kEscapeCharCode = 27,
    kLeftArrowCharCode = 28,
    kRightArrowCharCode = 29,
    kUpArrowCharCode = 30,
    kDownArrowCharCode = 31,
    kSpaceCharCode = 32,
    kDeleteCharCode = 127
};

pascal Boolean WaitNextEvent(EventMask eventMask, EventRecord *theEvent, UInt32 sleep, RgnHandle mouseRgn);
pascal void SetEventMask(EventMask value);
pascal UInt32 TickCount(void);
pascal void Delay(SInt32 numTicks, UInt32 *finalTicks);
pascal void GetMouse(Point *mouseLoc);
pascal Boolean Button(void);
pascal void SysBeep(SInt16 duration);
pascal void ExitToShell(void);
pascal void SystemClick(const EventRecord *theEvent, WindowPtr theWindow);

// ============================================================================================
// Dialogs
// ============================================================================================

typedef WindowPtr DialogPtr;
typedef DialogPtr DialogRef;
typedef SInt16 DialogItemIndex;
typedef SInt16 DialogItemType;
typedef SInt16 AlertType;

#pragma pack(push, 2)

struct DialogRecord {
/*0x00*/ WindowRecord window;
/*0x9c*/ Handle items;
/*0xa0*/ TEHandle textH;
/*0xa4*/ SInt16 editField;
/*0xa6*/ SInt16 editOpen;
/*0xa8*/ SInt16 aDefItem;
};                                      // 170
typedef struct DialogRecord DialogRecord;
typedef DialogRecord *DialogPeek;

struct AlertStdAlertParamRec {
/*0x00*/ Boolean movable;
/*0x01*/ Boolean helpButton;
/*0x02*/ ModalFilterUPP filterProc;
/*0x06*/ ConstStringPtr defaultText;
/*0x0a*/ ConstStringPtr cancelText;
/*0x0e*/ ConstStringPtr otherText;
/*0x12*/ SInt16 defaultButton;
/*0x14*/ SInt16 cancelButton;
/*0x16*/ UInt16 position;
};                                      // 24
typedef struct AlertStdAlertParamRec AlertStdAlertParamRec;
typedef AlertStdAlertParamRec *AlertStdAlertParamPtr;

#pragma pack(pop)

enum {
    // dialog item kinds
    ctrlItem = 4,
    btnCtrl = 0,
    chkCtrl = 1,
    radCtrl = 2,
    resCtrl = 3,
    statText = 8,
    editText = 16,
    iconItem = 32,
    picItem = 64,
    userItem = 0,
    itemDisable = 128,
    kButtonDialogItem = 4,
    kCheckBoxDialogItem = 5,
    kRadioButtonDialogItem = 6,
    kResourceControlDialogItem = 7,
    kStaticTextDialogItem = 8,
    kEditTextDialogItem = 16,
    kIconDialogItem = 32,
    kPictureDialogItem = 64,
    kUserDialogItem = 0,
    kItemDisableBit = 128
};

enum {
    ok = 1,
    cancel = 2,
    kStdOkItemIndex = 1,
    kStdCancelItemIndex = 2
};

enum {
    // StandardAlert
    kAlertStopAlert = 0,
    kAlertNoteAlert = 1,
    kAlertCautionAlert = 2,
    kAlertPlainAlert = 3,
    kAlertStdAlertOKButton = 1,
    kAlertStdAlertCancelButton = 2,
    kAlertStdAlertOtherButton = 3,
    kAlertStdAlertHelpButton = 4,
    kWindowDefaultPosition = 0x0000,
    kWindowCenterMainScreen = 0x280A,
    kWindowAlertPositionMainScreen = 0x300A,
    kWindowAlertPositionParentWindowScreen = 0xB00A,
    kWindowStaggerMainScreen = 0x380A
};

// StandardAlert's "use the localized default button text" sentinels.
#define kAlertDefaultOKText ((ConstStringPtr)(intptr_t)-1)
#define kAlertDefaultCancelText ((ConstStringPtr)(intptr_t)-1)
#define kAlertDefaultOtherText ((ConstStringPtr)(intptr_t)-1)

enum {
    stopIcon = 0,
    noteIcon = 1,
    cautionIcon = 2
};

pascal OSErr StandardAlert(AlertType inAlertType, ConstStr255Param inError, ConstStr255Param inExplanation,
                           const AlertStdAlertParamRec *inAlertParam, SInt16 *outItemHit);
pascal OSErr GetDialogItemAsControl(DialogPtr inDialog, SInt16 inItemNo, ControlHandle *outControl);
pascal void UpdateDialog(DialogPtr theDialog, RgnHandle updateRgn);
pascal Boolean DialogSelect(const EventRecord *theEvent, DialogPtr *theDialog, DialogItemIndex *itemHit);
pascal void DrawDialog(DialogPtr theDialog);
pascal Boolean IsDialogEvent(const EventRecord *theEvent);
pascal OSErr SetDialogTracksCursor(DialogPtr theDialog, Boolean tracks);
pascal void GetDialogItem(DialogPtr theDialog, DialogItemIndex itemNo, DialogItemType *itemType,
                          Handle *item, Rect *box);
pascal void SetDialogItem(DialogPtr theDialog, DialogItemIndex itemNo, DialogItemType itemType,
                          Handle item, const Rect *box);
pascal void DialogCut(DialogPtr theDialog);
pascal void DialogCopy(DialogPtr theDialog);
pascal void DialogPaste(DialogPtr theDialog);
pascal void DialogDelete(DialogPtr theDialog);
pascal OSErr SetDialogDefaultItem(DialogPtr theDialog, DialogItemIndex newItem);
pascal OSErr SetDialogCancelItem(DialogPtr theDialog, DialogItemIndex newItem);
pascal void GetDialogItemText(Handle item, Str255 text);
pascal void SetDialogItemText(Handle item, ConstStr255Param text);
pascal DialogPtr GetNewDialog(SInt16 dialogID, void *dStorage, WindowPtr behind);
pascal void DisposeDialog(DialogPtr theDialog);
pascal void SelectDialogItemText(DialogPtr theDialog, DialogItemIndex itemNo, SInt16 strtSel, SInt16 endSel);
pascal void HideDialogItem(DialogPtr theDialog, DialogItemIndex itemNo);
pascal DialogItemIndex FindDialogItem(DialogPtr theDialog, Point thePt);
pascal void ParamText(ConstStr255Param param0, ConstStr255Param param1, ConstStr255Param param2,
                      ConstStr255Param param3);
pascal Boolean StdFilterProc(DialogPtr theDialog, EventRecord *event, DialogItemIndex *itemHit);
pascal void ModalDialog(ModalFilterUPP modalFilter, DialogItemIndex *itemHit);
pascal void InitDialogs(void *ignored);

// The routines behind ModalFilterUPP, ModalFilterYDUPP and UserItemUPP. On a CFM build a ProcPtr
// is the routine's transition vector; NewRoutineDescriptor makes the UPP from it, and code that
// keeps the pointer itself calls it directly.
typedef pascal Boolean (*ModalFilterProcPtr)(DialogPtr theDialog, EventRecord *theEvent, DialogItemIndex *itemHit);
typedef pascal Boolean (*ModalFilterYDProcPtr)(DialogPtr theDialog, EventRecord *theEvent, SInt16 *itemHit,
                                               void *yourDataPtr);
typedef pascal void (*UserItemProcPtr)(DialogPtr theDialog, DialogItemIndex itemNo);

// ============================================================================================
// Scrap
// ============================================================================================

pascal SInt32 ZeroScrap(void);
pascal SInt32 PutScrap(SInt32 length, ResType theType, const void *source);
pascal SInt32 GetScrap(Handle destination, ResType theType, SInt32 *offset);

// ============================================================================================
// Files: FSSpec, the HFS parameter blocks, the Desktop Database
// ============================================================================================

#pragma pack(push, 2)

struct FSSpec {
/*0x00*/ SInt16 vRefNum;
/*0x02*/ SInt32 parID;
/*0x06*/ Str63 name;
};                                      // 70
typedef struct FSSpec FSSpec;
typedef FSSpec *FSSpecPtr;
typedef FSSpecPtr *FSSpecHandle;

struct FInfo {
/*0x00*/ OSType fdType;
/*0x04*/ OSType fdCreator;
/*0x08*/ UInt16 fdFlags;
/*0x0a*/ Point fdLocation;
/*0x0e*/ SInt16 fdFldr;
};                                      // 16
typedef struct FInfo FInfo;

struct FXInfo {
/*0x00*/ SInt16 fdIconID;
/*0x02*/ SInt16 fdReserved[3];
/*0x08*/ SInt8 fdScript;
/*0x09*/ SInt8 fdXFlags;
/*0x0a*/ SInt16 fdComment;
/*0x0c*/ SInt32 fdPutAway;
};                                      // 16
typedef struct FXInfo FXInfo;

struct DInfo {
/*0x00*/ Rect frRect;
/*0x08*/ UInt16 frFlags;
/*0x0a*/ Point frLocation;
/*0x0e*/ SInt16 frView;
};                                      // 16
typedef struct DInfo DInfo;

struct DXInfo {
/*0x00*/ Point frScroll;
/*0x04*/ SInt32 frOpenChain;
/*0x08*/ SInt8 frScript;
/*0x09*/ SInt8 frXFlags;
/*0x0a*/ SInt16 frComment;
/*0x0c*/ SInt32 frPutAway;
};                                      // 16
typedef struct DXInfo DXInfo;

// The header every File Manager parameter block starts with (24 bytes).
#define MAC_PARAM_BLOCK_HEADER \
    QElemPtr qLink;                 /*0x00*/ \
    SInt16 qType;                   /*0x04*/ \
    SInt16 ioTrap;                  /*0x06*/ \
    Ptr ioCmdAddr;                  /*0x08*/ \
    IOCompletionUPP ioCompletion;   /*0x0c*/ \
    OSErr ioResult;                 /*0x10*/ \
    StringPtr ioNamePtr;            /*0x12*/ \
    SInt16 ioVRefNum;               /*0x16*/

struct IOParam {
    MAC_PARAM_BLOCK_HEADER
/*0x18*/ SInt16 ioRefNum;
/*0x1a*/ SInt8 ioVersNum;
/*0x1b*/ SInt8 ioPermssn;
/*0x1c*/ Ptr ioMisc;
/*0x20*/ Ptr ioBuffer;
/*0x24*/ SInt32 ioReqCount;
/*0x28*/ SInt32 ioActCount;
/*0x2c*/ SInt16 ioPosMode;
/*0x2e*/ SInt32 ioPosOffset;
};                                      // 50
typedef struct IOParam IOParam;

struct FileParam {
    MAC_PARAM_BLOCK_HEADER
/*0x18*/ SInt16 ioFRefNum;
/*0x1a*/ SInt8 ioFVersNum;
/*0x1b*/ SInt8 filler1;
/*0x1c*/ SInt16 ioFDirIndex;
/*0x1e*/ SInt8 ioFlAttrib;
/*0x1f*/ SInt8 ioFlVersNum;
/*0x20*/ FInfo ioFlFndrInfo;
/*0x30*/ UInt32 ioFlNum;
/*0x34*/ UInt16 ioFlStBlk;
/*0x36*/ SInt32 ioFlLgLen;
/*0x3a*/ SInt32 ioFlPyLen;
/*0x3e*/ UInt16 ioFlRStBlk;
/*0x40*/ SInt32 ioFlRLgLen;
/*0x44*/ SInt32 ioFlRPyLen;
/*0x48*/ UInt32 ioFlCrDat;
/*0x4c*/ UInt32 ioFlMdDat;
};                                      // 80
typedef struct FileParam FileParam;

struct VolumeParam {
    MAC_PARAM_BLOCK_HEADER
/*0x18*/ SInt32 filler2;
/*0x1c*/ SInt16 ioVolIndex;
/*0x1e*/ UInt32 ioVCrDate;
/*0x22*/ UInt32 ioVLsBkUp;
/*0x26*/ UInt16 ioVAtrb;
/*0x28*/ UInt16 ioVNmFls;
/*0x2a*/ UInt16 ioVDirSt;
/*0x2c*/ SInt16 ioVBlLn;
/*0x2e*/ UInt16 ioVNmAlBlks;
/*0x30*/ SInt32 ioVAlBlkSiz;
/*0x34*/ SInt32 ioVClpSiz;
/*0x38*/ UInt16 ioAlBlSt;
/*0x3a*/ UInt32 ioVNxtFNum;
/*0x3e*/ UInt16 ioVFrBlk;
};                                      // 64
typedef struct VolumeParam VolumeParam;

struct CntrlParam {
    MAC_PARAM_BLOCK_HEADER
/*0x18*/ SInt16 ioCRefNum;
/*0x1a*/ SInt16 csCode;
/*0x1c*/ SInt16 csParam[11];
};                                      // 50
typedef struct CntrlParam CntrlParam;

// A CntrlParam as the Driver Gestalt status call (csCode kDriverGestaltCode) reads it.
struct DriverGestaltParam {
    MAC_PARAM_BLOCK_HEADER
/*0x18*/ SInt16 ioCRefNum;
/*0x1a*/ SInt16 csCode;
/*0x1c*/ OSType driverGestaltSelector;
/*0x20*/ UInt32 driverGestaltResponse;  // DriverGestaltInfo; for kdgDeviceType, the device type
/*0x24*/ UInt32 driverGestaltResponse1;
/*0x28*/ UInt32 driverGestaltResponse2;
/*0x2c*/ UInt32 driverGestaltResponse3;
/*0x30*/ UInt16 driverGestaltfiller;
};                                      // 50
typedef struct DriverGestaltParam DriverGestaltParam;

union ParamBlockRec {
    IOParam ioParam;
    FileParam fileParam;
    VolumeParam volumeParam;
    CntrlParam cntrlParam;
};                                      // 80
typedef union ParamBlockRec ParamBlockRec;
typedef ParamBlockRec *ParmBlkPtr;

struct HIOParam {
    MAC_PARAM_BLOCK_HEADER
/*0x18*/ SInt16 ioRefNum;
/*0x1a*/ SInt8 ioVersNum;
/*0x1b*/ SInt8 ioPermssn;
/*0x1c*/ Ptr ioMisc;
/*0x20*/ Ptr ioBuffer;
/*0x24*/ SInt32 ioReqCount;
/*0x28*/ SInt32 ioActCount;
/*0x2c*/ SInt16 ioPosMode;
/*0x2e*/ SInt32 ioPosOffset;
};                                      // 50
typedef struct HIOParam HIOParam;

struct HFileParam {
    MAC_PARAM_BLOCK_HEADER
/*0x18*/ SInt16 ioFRefNum;
/*0x1a*/ SInt8 ioFVersNum;
/*0x1b*/ SInt8 filler1;
/*0x1c*/ SInt16 ioFDirIndex;
/*0x1e*/ SInt8 ioFlAttrib;
/*0x1f*/ SInt8 ioFlVersNum;
/*0x20*/ FInfo ioFlFndrInfo;
/*0x30*/ SInt32 ioDirID;
/*0x34*/ UInt16 ioFlStBlk;
/*0x36*/ SInt32 ioFlLgLen;
/*0x3a*/ SInt32 ioFlPyLen;
/*0x3e*/ UInt16 ioFlRStBlk;
/*0x40*/ SInt32 ioFlRLgLen;
/*0x44*/ SInt32 ioFlRPyLen;
/*0x48*/ UInt32 ioFlCrDat;
/*0x4c*/ UInt32 ioFlMdDat;
};                                      // 80
typedef struct HFileParam HFileParam;

struct HVolumeParam {
    MAC_PARAM_BLOCK_HEADER
/*0x18*/ SInt32 filler2;
/*0x1c*/ SInt16 ioVolIndex;
/*0x1e*/ UInt32 ioVCrDate;
/*0x22*/ UInt32 ioVLsMod;
/*0x26*/ SInt16 ioVAtrb;
/*0x28*/ UInt16 ioVNmFls;
/*0x2a*/ UInt16 ioVBitMap;
/*0x2c*/ UInt16 ioAllocPtr;
/*0x2e*/ UInt16 ioVNmAlBlks;
/*0x30*/ UInt32 ioVAlBlkSiz;
/*0x34*/ UInt32 ioVClpSiz;
/*0x38*/ UInt16 ioAlBlSt;
/*0x3a*/ UInt32 ioVNxtCNID;
/*0x3e*/ UInt16 ioVFrBlk;
/*0x40*/ UInt16 ioVSigWord;
/*0x42*/ SInt16 ioVDrvInfo;
/*0x44*/ SInt16 ioVDRefNum;
/*0x46*/ SInt16 ioVFSID;
/*0x48*/ UInt32 ioVBkUp;
/*0x4c*/ SInt16 ioVSeqNum;
/*0x4e*/ UInt32 ioVWrCnt;
/*0x52*/ UInt32 ioVFilCnt;
/*0x56*/ UInt32 ioVDirCnt;
/*0x5a*/ SInt32 ioVFndrInfo[8];
};                                      // 122
typedef struct HVolumeParam HVolumeParam;

union HParamBlockRec {
    HIOParam ioParam;
    HFileParam fileParam;
    HVolumeParam volumeParam;
};                                      // 122
typedef union HParamBlockRec HParamBlockRec;
typedef HParamBlockRec *HParmBlkPtr;

struct XVolumeParam {
    MAC_PARAM_BLOCK_HEADER
/*0x18*/ UInt32 ioXVersion;
/*0x1c*/ SInt16 ioVolIndex;
/*0x1e*/ UInt32 ioVCrDate;
/*0x22*/ UInt32 ioVLsMod;
/*0x26*/ SInt16 ioVAtrb;
/*0x28*/ UInt16 ioVNmFls;
/*0x2a*/ UInt16 ioVBitMap;
/*0x2c*/ UInt16 ioAllocPtr;
/*0x2e*/ UInt16 ioVNmAlBlks;
/*0x30*/ UInt32 ioVAlBlkSiz;
/*0x34*/ UInt32 ioVClpSiz;
/*0x38*/ UInt16 ioAlBlSt;
/*0x3a*/ UInt32 ioVNxtCNID;
/*0x3e*/ UInt16 ioVFrBlk;
/*0x40*/ UInt16 ioVSigWord;
/*0x42*/ SInt16 ioVDrvInfo;
/*0x44*/ SInt16 ioVDRefNum;
/*0x46*/ SInt16 ioVFSID;
/*0x48*/ UInt32 ioVBkUp;
/*0x4c*/ SInt16 ioVSeqNum;
/*0x4e*/ UInt32 ioVWrCnt;
/*0x52*/ UInt32 ioVFilCnt;
/*0x56*/ UInt32 ioVDirCnt;
/*0x5a*/ SInt32 ioVFndrInfo[8];
/*0x7a*/ UInt64 ioVTotalBytes;
/*0x82*/ UInt64 ioVFreeBytes;
};                                      // 138
typedef struct XVolumeParam XVolumeParam;
typedef XVolumeParam *XVolumeParamPtr;

struct HFileInfo {
    MAC_PARAM_BLOCK_HEADER
/*0x18*/ SInt16 ioFRefNum;
/*0x1a*/ SInt8 ioFVersNum;
/*0x1b*/ SInt8 filler1;
/*0x1c*/ SInt16 ioFDirIndex;
/*0x1e*/ SInt8 ioFlAttrib;
/*0x1f*/ SInt8 ioACUser;
/*0x20*/ FInfo ioFlFndrInfo;
/*0x30*/ SInt32 ioDirID;
/*0x34*/ UInt16 ioFlStBlk;
/*0x36*/ SInt32 ioFlLgLen;
/*0x3a*/ SInt32 ioFlPyLen;
/*0x3e*/ UInt16 ioFlRStBlk;
/*0x40*/ SInt32 ioFlRLgLen;
/*0x44*/ SInt32 ioFlRPyLen;
/*0x48*/ UInt32 ioFlCrDat;
/*0x4c*/ UInt32 ioFlMdDat;
/*0x50*/ UInt32 ioFlBkDat;
/*0x54*/ FXInfo ioFlXFndrInfo;
/*0x64*/ SInt32 ioFlParID;
/*0x68*/ SInt32 ioFlClpSiz;
};                                      // 108
typedef struct HFileInfo HFileInfo;

struct DirInfo {
    MAC_PARAM_BLOCK_HEADER
/*0x18*/ SInt16 ioFRefNum;
/*0x1a*/ SInt8 ioFVersNum;
/*0x1b*/ SInt8 filler1;
/*0x1c*/ SInt16 ioFDirIndex;
/*0x1e*/ SInt8 ioFlAttrib;
/*0x1f*/ SInt8 ioACUser;
/*0x20*/ DInfo ioDrUsrWds;
/*0x30*/ SInt32 ioDrDirID;
/*0x34*/ UInt16 ioDrNmFls;
/*0x36*/ SInt16 filler3[9];
/*0x48*/ UInt32 ioDrCrDat;
/*0x4c*/ UInt32 ioDrMdDat;
/*0x50*/ UInt32 ioDrBkDat;
/*0x54*/ DXInfo ioDrFndrInfo;
/*0x64*/ SInt32 ioDrParID;
};                                      // 104
typedef struct DirInfo DirInfo;

union CInfoPBRec {
    HFileInfo hFileInfo;
    DirInfo dirInfo;
};                                      // 108
typedef union CInfoPBRec CInfoPBRec;
typedef CInfoPBRec *CInfoPBPtr;

struct DTPBRec {
    MAC_PARAM_BLOCK_HEADER
/*0x18*/ SInt16 ioDTRefNum;
/*0x1a*/ SInt16 ioIndex;
/*0x1c*/ SInt32 ioTagInfo;
/*0x20*/ Ptr ioDTBuffer;
/*0x24*/ SInt32 ioDTReqCount;
/*0x28*/ SInt32 ioDTActCount;
/*0x2c*/ SInt8 ioFiller1;
/*0x2d*/ UInt8 ioIconType;
/*0x2e*/ SInt16 ioFiller2;
/*0x30*/ SInt32 ioDirID;
/*0x34*/ OSType ioFileCreator;
/*0x38*/ OSType ioFileType;
/*0x3c*/ SInt32 ioFiller3;
/*0x40*/ SInt32 ioDTLgLen;
/*0x44*/ SInt32 ioDTPyLen;
/*0x48*/ SInt16 ioFiller4[14];
/*0x64*/ SInt32 ioAPPLParID;
};                                      // 104
typedef struct DTPBRec DTPBRec;
typedef DTPBRec *DTPBPtr;

#undef MAC_PARAM_BLOCK_HEADER

// Device Manager driver control entry (GetDCtlEntry).
struct DCtlEntry {
/*0x00*/ Ptr dCtlDriver;
/*0x04*/ SInt16 dCtlFlags;
/*0x06*/ QHdr dCtlQHdr;
/*0x10*/ SInt32 dCtlPosition;
/*0x14*/ Handle dCtlStorage;
/*0x18*/ SInt16 dCtlRefNum;
/*0x1a*/ SInt32 dCtlCurTicks;
/*0x1e*/ GrafPtr dCtlWindow;
/*0x22*/ SInt16 dCtlDelay;
/*0x24*/ SInt16 dCtlEMask;
/*0x26*/ SInt16 dCtlMenu;
};                                      // 40
typedef struct DCtlEntry DCtlEntry;
typedef DCtlEntry *DCtlPtr;
typedef DCtlPtr *DCtlHandle;

#pragma pack(pop)

enum {
    // permissions
    fsCurPerm = 0,
    fsRdPerm = 1,
    fsWrPerm = 2,
    fsRdWrPerm = 3,
    fsRdWrShPerm = 4,
    fsRdDenyPerm = 16,
    fsWrDenyPerm = 32
};

enum {
    // positioning modes
    fsAtMark = 0,
    fsFromStart = 1,
    fsFromLEOF = 2,
    fsFromMark = 3,
    rdVerify = 64
};

enum {
    // Finder flags (FInfo.fdFlags)
    kIsOnDesk = 0x0001,
    kColor = 0x000E,
    kIsShared = 0x0040,
    kHasNoINITs = 0x0080,
    kHasBeenInited = 0x0100,
    kHasCustomIcon = 0x0400,
    kIsStationery = 0x0800,
    kNameLocked = 0x1000,
    kHasBundle = 0x2000,
    kIsInvisible = 0x4000,
    kIsAlias = 0x8000
};

enum {
    // ioFlAttrib bits
    kioFlAttribLockedBit = 0,
    kioFlAttribLockedMask = 0x01,
    kioFlAttribResOpenBit = 2,
    kioFlAttribResOpenMask = 0x04,
    kioFlAttribDataOpenBit = 3,
    kioFlAttribDataOpenMask = 0x08,
    kioFlAttribDirBit = 4,
    kioFlAttribDirMask = 0x10,
    ioDirFlg = 4,
    ioDirMask = 0x10,
    kioFlAttribFileOpenBit = 7,
    kioFlAttribFileOpenMask = 0x80
};

enum {
    fsRtParID = 1,
    fsRtDirID = 2
};

enum {
    kDesktopIcon = -8,          // unsure: not used by the PB calls the installer makes
    kLargeIcon = 1,
    kLarge4BitIcon = 2,
    kLarge8BitIcon = 3,
    kSmallIcon = 4,
    kSmall4BitIcon = 5,
    kSmall8BitIcon = 6
};

enum {
    // File Manager and general errors
    qErr = -1,
    paramErr = -50,
    dirFulErr = -33,
    dskFulErr = -34,
    nsvErr = -35,
    ioErr = -36,
    bdNamErr = -37,
    fnOpnErr = -38,
    eofErr = -39,
    posErr = -40,
    mFulErr = -41,
    tmfoErr = -42,
    fnfErr = -43,
    wPrErr = -44,
    fLckdErr = -45,
    vLckdErr = -46,
    fBsyErr = -47,
    dupFNErr = -48,
    opWrErr = -49,
    rfNumErr = -51,
    gfpErr = -52,
    volOffLinErr = -53,
    permErr = -54,
    volOnLinErr = -55,
    nsDrvErr = -56,
    noMacDskErr = -57,
    extFSErr = -58,
    fsRnErr = -59,
    badMDBErr = -60,
    wrPermErr = -61,
    dirNFErr = -120,
    tmwdoErr = -121,
    badMovErr = -122,
    wrgVolTypErr = -123,
    volGoneErr = -124,
    fidNotFound = -1300,
    fidExists = -1301,
    notAFileErr = -1302,
    diffVolErr = -1303,
    catChangedErr = -1304,
    desktopDamagedErr = -1305,
    sameFileErr = -1306,
    badFidErr = -1307,
    afpAccessDenied = -5000,
    afpObjectTypeErr = -5025,
    unimpErr = -4,
    userCanceledErr = -128,
    afpItemNotFound = -5012
};

pascal OSErr FSClose(SInt16 refNum);
pascal OSErr FSWrite(SInt16 refNum, SInt32 *count, const void *buffPtr);
pascal OSErr SetFPos(SInt16 refNum, SInt16 posMode, SInt32 posOff);
pascal OSErr SetEOF(SInt16 refNum, SInt32 logEOF);
pascal OSErr GetEOF(SInt16 refNum, SInt32 *logEOF);

pascal OSErr FSMakeFSSpec(SInt16 vRefNum, SInt32 dirID, ConstStr255Param fileName, FSSpec *spec);
pascal OSErr FSpOpenDF(const FSSpec *spec, SInt8 permission, SInt16 *refNum);
pascal OSErr FSpOpenRF(const FSSpec *spec, SInt8 permission, SInt16 *refNum);
pascal OSErr FSpCreate(const FSSpec *spec, OSType creator, OSType fileType, ScriptCode scriptTag);
pascal OSErr FSpDirCreate(const FSSpec *spec, ScriptCode scriptTag, SInt32 *createdDirID);
pascal OSErr FSpDelete(const FSSpec *spec);
pascal OSErr FSpGetFInfo(const FSSpec *spec, FInfo *fndrInfo);
pascal OSErr FSpSetFInfo(const FSSpec *spec, const FInfo *fndrInfo);
pascal OSErr FSpCatMove(const FSSpec *source, const FSSpec *dest);

pascal OSErr PBReadSync(ParmBlkPtr paramBlock);
pascal OSErr PBWriteSync(ParmBlkPtr paramBlock);
pascal OSErr PBGetEOFSync(ParmBlkPtr paramBlock);
pascal OSErr PBSetEOFSync(ParmBlkPtr paramBlock);
pascal OSErr PBSetFPosSync(ParmBlkPtr paramBlock);
pascal OSErr PBFlushVolSync(ParmBlkPtr paramBlock);
pascal OSErr PBUnmountVol(ParmBlkPtr paramBlock);
pascal OSErr PBEject(ParmBlkPtr paramBlock);
pascal OSErr PBStatusSync(ParmBlkPtr paramBlock);
pascal OSErr PBGetCatInfoSync(CInfoPBPtr paramBlock);
pascal OSErr PBSetCatInfoSync(CInfoPBPtr paramBlock);
pascal OSErr PBHGetVInfoSync(HParmBlkPtr paramBlock);
pascal OSErr PBXGetVolInfoSync(XVolumeParamPtr paramBlock);
pascal OSErr PBDTGetPath(DTPBPtr paramBlock);
pascal OSErr PBDTGetAPPLSync(DTPBPtr paramBlock);
pascal OSErr PBDTAddIconSync(DTPBPtr paramBlock);

pascal DCtlHandle GetDCtlEntry(SInt16 refNum);

// Driver Gestalt: the dCtlFlags bit of a driver that answers it, the status call, and its
// device-type selector with the CD-ROM answer.
enum {
    kmDriverGestaltEnableMask = 0x0004,
    kDriverGestaltCode = 43,
    kdgDeviceType = 0x64657674,                     // 'devt'
    kdgCDType = 0x6364726D                          // 'cdrm'
};

// ============================================================================================
// Resource Manager
// ============================================================================================

enum {
    resNotFound = -192,
    resFNotFound = -193,
    addResFailed = -194,
    rmvResFailed = -196,
    resAttrErr = -198,
    mapReadErr = -199,
    eLenErr = -92,
    eMultiErr = -91
};

enum {
    resSysHeap = 64,
    resPurgeable = 32,
    resLocked = 16,
    resProtected = 8,
    resPreload = 4,
    resChanged = 2
};

pascal SInt32 GetResourceSizeOnDisk(Handle theResource);
pascal Handle GetResource(ResType theType, SInt16 theID);
pascal Handle Get1Resource(ResType theType, SInt16 theID);
pascal Handle GetNamedResource(ResType theType, ConstStr255Param name);
pascal Handle GetIndResource(ResType theType, SInt16 index);
pascal Handle Get1IndResource(ResType theType, SInt16 index);
pascal void LoadResource(Handle theResource);
pascal void ReleaseResource(Handle theResource);
pascal void DetachResource(Handle theResource);
pascal void AddResource(Handle theData, ResType theType, SInt16 theID, ConstStr255Param name);
pascal void GetResInfo(Handle theResource, SInt16 *theID, ResType *theType, Str255 name);
pascal void SetResLoad(Boolean load);
pascal OSErr ResError(void);
pascal void UseResFile(SInt16 refNum);
pascal SInt16 CurResFile(void);
pascal void CloseResFile(SInt16 refNum);
pascal SInt16 FSpOpenResFile(const FSSpec *spec, SInt8 permission);
pascal void FSpCreateResFile(const FSSpec *spec, OSType creator, OSType fileType, ScriptCode scriptTag);
pascal void GetIndString(Str255 theString, SInt16 strListID, SInt16 index);

// ============================================================================================
// Standard File
// ============================================================================================

#pragma pack(push, 2)

struct StandardFileReply {
/*0x00*/ Boolean sfGood;
/*0x01*/ Boolean sfReplacing;
/*0x02*/ OSType sfType;
/*0x06*/ FSSpec sfFile;
/*0x4c*/ ScriptCode sfScript;
/*0x4e*/ SInt16 sfFlags;
/*0x50*/ Boolean sfIsFolder;
/*0x51*/ Boolean sfIsVolume;
/*0x52*/ SInt32 sfReserved1;
/*0x56*/ SInt16 sfReserved2;
};                                      // 88
typedef struct StandardFileReply StandardFileReply;

#pragma pack(pop)

typedef SInt16 *ActivationOrderListPtr;

enum {
    sfPutDialogID = -6043,
    sfGetDialogID = -6042,
    sfItemOpenButton = 1,
    sfItemCancelButton = 2,
    sfItemBalloonHelpUser = 3,
    sfItemVolumeUser = 4,
    sfItemEjectButton = 5,
    sfItemDesktopButton = 6,
    sfItemFileListUser = 7,
    sfItemPopUpMenuUser = 8,
    sfItemDividerLinePict = 9,
    sfItemFileNameTextEdit = 10,
    sfItemPromptStaticText = 11,
    sfItemNewFolderUser = 12,
    sfHookFirstCall = -1,
    sfHookCharOffset = 0x1000,
    sfHookNullEvent = 100,
    sfHookRebuildList = 101,
    sfHookFolderPopUp = 102,
    sfHookOpenFolder = 103,
    sfHookLastCall = -2,
    sfHookChangeSelection = 110,
    sfMainDialogRefCon = 0x73746466,                // 'stdf'
    sfNewFolderDialogRefCon = 0x6E666472,           // 'nfdr'
    sfReplaceDialogRefCon = 0x72706C63,             // 'rplc'
    sfStatWarnDialogRefCon = 0x73746174,            // 'stat'
    sfErrorDialogRefCon = 0x65727220                // 'err '
};

pascal void CustomPutFile(ConstStr255Param prompt, ConstStr255Param defaultName, StandardFileReply *reply,
                          SInt16 dlgID, Point where, DlgHookYDUPP dlgHook, ModalFilterYDUPP filterProc,
                          ActivationOrderListPtr activeList, ActivateYDUPP activate, void *yourDataPtr);

// The routine behind DlgHookYDUPP.
typedef pascal SInt16 (*DlgHookYDProcPtr)(SInt16 item, DialogPtr theDialog, void *yourDataPtr);

// ============================================================================================
// Alias Manager
// ============================================================================================

#pragma pack(push, 2)

struct AliasRecord {
/*0x00*/ OSType userType;
/*0x04*/ UInt16 aliasSize;
};                                      // 6 (+ private data)
typedef struct AliasRecord AliasRecord;
typedef AliasRecord *AliasPtr;
typedef AliasPtr *AliasHandle;

#pragma pack(pop)

enum {
    rAliasType = 0x616C6973,                        // 'alis'
    // The file types of alias files to folders and applications.
    kContainerFolderAliasType = 0x66647270,         // 'fdrp'
    kApplicationAliasType = 0x61647270              // 'adrp'
};

pascal OSErr NewAlias(const FSSpec *fromFile, const FSSpec *target, AliasHandle *alias);
pascal OSErr NewAliasMinimal(const FSSpec *target, AliasHandle *alias);
pascal OSErr ResolveAlias(const FSSpec *fromFile, AliasHandle alias, FSSpec *target, Boolean *wasChanged);

// ============================================================================================
// Folder Manager
// ============================================================================================

enum {
    kOnSystemDisk = -32768,
    kCreateFolder = 1,
    kDontCreateFolder = 0
};

enum {
    kSystemFolderType = 0x6D616373,                 // 'macs'
    kDesktopFolderType = 0x6465736B,                // 'desk'
    kTrashFolderType = 0x74727368,                  // 'trsh'
    kWhereToEmptyTrashFolderType = 0x656D7074,      // 'empt'
    kPrintMonitorDocsFolderType = 0x70726E74,       // 'prnt'
    kStartupFolderType = 0x73747274,                // 'strt'
    kShutdownFolderType = 0x73686466,               // 'shdf'
    kAppleMenuFolderType = 0x616D6E75,              // 'amnu'
    kControlPanelFolderType = 0x6374726C,           // 'ctrl'
    kExtensionFolderType = 0x6578746E,              // 'extn'
    kFontsFolderType = 0x666F6E74,                  // 'font'
    kPreferencesFolderType = 0x70726566,            // 'pref'
    kTemporaryFolderType = 0x74656D70,              // 'temp'
    kApplicationSupportFolderType = 0x61737570,     // 'asup'
    kSharedLibrariesFolderType = (SInt32)0xC46C6962, // 0xC4 (MacRoman florin) "lib" unsure: first byte
    kApplicationsFolderType = 0x61707073,           // 'apps'
    kDocumentsFolderType = 0x646F6373,              // 'docs'
    kSystemDesktopFolderType = 0x7364736B,          // 'sdsk'
    kChewableItemsFolderType = 0x666C6E74,          // 'flnt' ("Cleanup At Startup")
    kVolumeRootFolderType = 0x726F6F74,             // 'root'
    kInstallerLogsFolderType = 0x696C6766           // 'ilgf'
};

pascal OSErr FindFolder(SInt16 vRefNum, OSType folderType, Boolean createFolder, SInt16 *foundVRefNum,
                        SInt32 *foundDirID);

// ============================================================================================
// Process Manager
// ============================================================================================

#pragma pack(push, 2)

struct ProcessSerialNumber {
/*0x00*/ UInt32 highLongOfPSN;
/*0x04*/ UInt32 lowLongOfPSN;
};                                      // 8
typedef struct ProcessSerialNumber ProcessSerialNumber;
typedef ProcessSerialNumber *ProcessSerialNumberPtr;

struct ProcessInfoRec {
/*0x00*/ UInt32 processInfoLength;
/*0x04*/ StringPtr processName;
/*0x08*/ ProcessSerialNumber processNumber;
/*0x10*/ UInt32 processType;
/*0x14*/ OSType processSignature;
/*0x18*/ UInt32 processMode;
/*0x1c*/ Ptr processLocation;
/*0x20*/ UInt32 processSize;
/*0x24*/ UInt32 processFreeMem;
/*0x28*/ ProcessSerialNumber processLauncher;
/*0x30*/ UInt32 processLaunchDate;
/*0x34*/ UInt32 processActiveTime;
/*0x38*/ FSSpecPtr processAppSpec;
};                                      // 60
typedef struct ProcessInfoRec ProcessInfoRec;
typedef ProcessInfoRec *ProcessInfoRecPtr;

struct AppParameters;
typedef struct AppParameters *AppParametersPtr;

typedef UInt16 LaunchFlags;

struct LaunchParamBlockRec {
/*0x00*/ UInt32 reserved1;
/*0x04*/ UInt16 reserved2;
/*0x06*/ UInt16 launchBlockID;
/*0x08*/ UInt32 launchEPBLength;
/*0x0c*/ UInt16 launchFileFlags;
/*0x0e*/ LaunchFlags launchControlFlags;
/*0x10*/ FSSpecPtr launchAppSpec;
/*0x14*/ ProcessSerialNumber launchProcessSN;
/*0x1c*/ UInt32 launchPreferredSize;
/*0x20*/ UInt32 launchMinimumSize;
/*0x24*/ UInt32 launchAvailableSize;
/*0x28*/ AppParametersPtr launchAppParameters;
};                                      // 44
typedef struct LaunchParamBlockRec LaunchParamBlockRec;
typedef LaunchParamBlockRec *LaunchPBPtr;

#pragma pack(pop)

enum {
    kNoProcess = 0,
    kSystemProcess = 1,
    kCurrentProcess = 2
};

enum {
    extendedBlock = 0x4C43,                         // 'LC'
    extendedBlockLen = sizeof(LaunchParamBlockRec) - 12,
    launchContinue = 0x4000,
    launchNoFileFlags = 0x0800,
    launchUseMinimum = 0x0400,
    launchDontSwitch = 0x0200,
    launchAllow24Bit = 0x0100,
    launchInhibitDaemon = 0x0080
};

enum {
    procNotFound = -600,
    memFragErr = -601,
    appModeErr = -602,
    protocolErr = -603,
    hardwareConfigErr = -604,
    appMemFullErr = -605,
    appIsDaemon = -606
};

pascal OSErr GetCurrentProcess(ProcessSerialNumber *PSN);
pascal OSErr GetFrontProcess(ProcessSerialNumber *PSN);
pascal OSErr SetFrontProcess(const ProcessSerialNumber *PSN);
pascal OSErr GetNextProcess(ProcessSerialNumber *PSN);
pascal OSErr GetProcessInformation(const ProcessSerialNumber *PSN, ProcessInfoRec *info);
pascal OSErr SameProcess(const ProcessSerialNumber *PSN1, const ProcessSerialNumber *PSN2, Boolean *result);
pascal OSErr LaunchApplication(LaunchPBPtr LaunchParams);

// ============================================================================================
// Apple Event Manager
// ============================================================================================

typedef FourCharCode DescType;
typedef FourCharCode AEKeyword;
typedef FourCharCode AEEventClass;
typedef FourCharCode AEEventID;
typedef SInt16 AEReturnID;
typedef SInt32 AETransactionID;
typedef SInt32 AESendMode;
typedef SInt16 AESendPriority;

#pragma pack(push, 2)

struct AEDesc {
/*0x00*/ DescType descriptorType;
/*0x04*/ Handle dataHandle;
};                                      // 8
typedef struct AEDesc AEDesc;
typedef AEDesc *AEDescPtr;
typedef AEDesc AEAddressDesc;
typedef AEDesc AEDescList;
typedef AEDescList AERecord;
typedef AERecord AppleEvent;
typedef AppleEvent *AppleEventPtr;

#pragma pack(pop)

typedef pascal OSErr (*AEEventHandlerProcPtr)(const AppleEvent *theAppleEvent, AppleEvent *reply,
                                               SInt32 handlerRefcon);

enum {
    kCoreEventClass = 0x61657674,                   // 'aevt'
    kAEOpenApplication = 0x6F617070,                // 'oapp'
    kAEOpenDocuments = 0x6F646F63,                  // 'odoc'
    kAEPrintDocuments = 0x70646F63,                 // 'pdoc'
    kAEQuitApplication = 0x71756974,                // 'quit'
    kAEAnswer = 0x616E7372,                         // 'ansr'
    kAEApplicationDied = 0x6F626974,                // 'obit'
    kAEFinderEvents = 0x464E4452,                   // 'FNDR'
    kAEOpenSelection = 0x736F7065,                  // 'sope'
    kAEClose = 0x636C6F73,                          // 'clos'
    kAERestart = 0x72657374,                        // 'rest'
    kAEShowClipboard = 0x7368636C,                  // 'shcl'
    kAESync = 0x6673796E                            // 'fsyn' unsure
};

enum {
    keyDirectObject = 0x2D2D2D2D,                   // '----'
    keyErrorNumber = 0x6572726E,                    // 'errn'
    keyErrorString = 0x65727273,                    // 'errs'
    keyProcessSerialNumber = 0x70736E20,            // 'psn '
    keyAEPosition = 0x6B706F73,                     // 'kpos'
    keyMissedKeywordAttr = 0x6D697373,              // 'miss'
    keySelection = 0x6673656C                       // 'fsel'
};

enum {
    typeWildCard = 0x2A2A2A2A,                      // '****'
    typeAlias = 0x616C6973,                         // 'alis'
    typeFSS = 0x66737320,                           // 'fss '
    typeAEList = 0x6C697374,                        // 'list'
    typeAERecord = 0x7265636F,                      // 'reco'
    typeAppleEvent = 0x61657674,                    // 'aevt'
    typeApplSignature = 0x7369676E,                 // 'sign'
    typeProcessSerialNumber = 0x70736E20,           // 'psn '
    typeTargetID = 0x74617267,                      // 'targ'
    typeChar = 0x54455854,                          // 'TEXT'
    typeLongInteger = 0x6C6F6E67,                   // 'long'
    typeShortInteger = 0x73686F72,                  // 'shor'
    typeBoolean = 0x626F6F6C,                       // 'bool'
    typeType = 0x74797065,                          // 'type'
    typeNull = 0x6E756C6C,                          // 'null'
    typeFinderWindow = 0x6677696E                   // 'fwin' unsure: name
};

enum {
    kAutoGenerateReturnID = -1,
    kAnyTransactionID = 0
};

enum {
    kAENoReply = 0x00000001,
    kAEQueueReply = 0x00000002,
    kAEWaitReply = 0x00000003,
    kAEDontReconnect = 0x00000080,
    kAEWantReceipt = 0x00000200,
    kAENeverInteract = 0x00000010,
    kAECanInteract = 0x00000020,
    kAEAlwaysInteract = 0x00000030,
    kAECanSwitchLayer = 0x00000040,
    kAEDontRecord = 0x00001000,
    kAEDontExecute = 0x00002000,
    kAEProcessNonReplyEvents = 0x00008000
};

enum {
    kAENormalPriority = 0x00000000,
    kAEHighPriority = 0x00000001
};

enum {
    kAEDefaultTimeout = -1,
    kNoTimeOut = -2
};

enum {
    errAECoercionFail = -1700,
    errAEDescNotFound = -1701,
    errAECorruptData = -1702,
    errAEWrongDataType = -1703,
    errAENotAEDesc = -1704,
    errAEBadListItem = -1705,
    errAENewerVersion = -1706,
    errAENotAppleEvent = -1707,
    errAEEventNotHandled = -1708,
    errAEReplyNotValid = -1709,
    errAEUnknownSendMode = -1710,
    errAEWaitCanceled = -1711,
    errAETimeout = -1712,
    errAENoUserInteraction = -1713,
    errAENotASpecialFunction = -1714,
    errAEParamMissed = -1715,
    errAEUnknownAddressType = -1716,
    errAEHandlerNotFound = -1717,
    errAEReplyNotArrived = -1718,
    errAEIllegalIndex = -1719,
    connectionInvalid = -609
};

pascal OSErr AECreateDesc(DescType typeCode, const void *dataPtr, Size dataSize, AEDesc *result);
pascal OSErr AEDisposeDesc(AEDesc *theAEDesc);
pascal OSErr AECreateList(const void *factoringPtr, Size factoredSize, Boolean isRecord, AEDescList *resultList);
pascal OSErr AEPutPtr(AEDescList *theAEDescList, SInt32 index, DescType typeCode, const void *dataPtr,
                      Size dataSize);
pascal OSErr AEPutParamPtr(AppleEvent *theAppleEvent, AEKeyword theAEKeyword, DescType typeCode,
                           const void *dataPtr, Size dataSize);
pascal OSErr AEPutParamDesc(AppleEvent *theAppleEvent, AEKeyword theAEKeyword, const AEDesc *theAEDesc);
pascal OSErr AECreateAppleEvent(AEEventClass theAEEventClass, AEEventID theAEEventID,
                                const AEAddressDesc *target, AEReturnID returnID,
                                AETransactionID transactionID, AppleEvent *result);
pascal OSErr AESend(const AppleEvent *theAppleEvent, AppleEvent *reply, AESendMode sendMode,
                    AESendPriority sendPriority, SInt32 timeOutInTicks, AEIdleUPP idleProc,
                    AEFilterUPP filterProc);
pascal OSErr AEProcessAppleEvent(const EventRecord *theEventRecord);
pascal OSErr AEInstallEventHandler(AEEventClass theAEEventClass, AEEventID theAEEventID,
                                   AEEventHandlerUPP handler, SInt32 handlerRefcon, Boolean isSysHandler);

// ============================================================================================
// Sound Manager
// ============================================================================================

#pragma pack(push, 2)

struct SndCommand {
/*0x00*/ UInt16 cmd;
/*0x02*/ SInt16 param1;
/*0x04*/ SInt32 param2;
};                                      // 8
typedef struct SndCommand SndCommand;

enum { stdQLength = 128 };

struct SndChannel {
/*0x00*/ struct SndChannel *nextChan;
/*0x04*/ Ptr firstMod;
/*0x08*/ SndCallBackUPP callBack;
/*0x0c*/ SInt32 userInfo;
/*0x10*/ SInt32 wait;
/*0x14*/ SndCommand cmdInProgress;
/*0x1c*/ SInt16 flags;
/*0x1e*/ SInt16 qLength;
/*0x20*/ SInt16 qHead;
/*0x22*/ SInt16 qTail;
/*0x24*/ SndCommand queue[stdQLength];
};                                      // 1060
typedef struct SndChannel SndChannel;
typedef SndChannel *SndChannelPtr;

struct SCStatus {
/*0x00*/ Fixed scStartTime;
/*0x04*/ Fixed scEndTime;
/*0x08*/ Fixed scCurrentTime;
/*0x0c*/ Boolean scChannelBusy;
/*0x0d*/ Boolean scChannelDisposed;
/*0x0e*/ Boolean scChannelPaused;
/*0x0f*/ Boolean scUnused;
/*0x10*/ UInt32 scChannelAttributes;
/*0x14*/ SInt32 scCPULoad;
};                                      // 24
typedef struct SCStatus SCStatus;
typedef SCStatus *SCStatusPtr;

// The compressed sound header (encode cmpSH), 0x42 bytes.
struct CmpSoundHeader {
/*0x00*/ Ptr samplePtr;
/*0x04*/ UInt32 numChannels;
/*0x08*/ Fixed sampleRate;
/*0x0c*/ UInt32 loopStart;
/*0x10*/ UInt32 loopEnd;
/*0x14*/ UInt8 encode;
/*0x15*/ UInt8 baseFrequency;
/*0x16*/ UInt32 numFrames;
/*0x1a*/ UInt16 AIFFSampleRate[5];      // extended80
/*0x24*/ Ptr markerChunk;
/*0x28*/ OSType format;
/*0x2c*/ UInt32 futureUse2;
/*0x30*/ void *stateVars;
/*0x34*/ void *leftOverSamples;
/*0x38*/ SInt16 compressionID;
/*0x3a*/ UInt16 packetSize;
/*0x3c*/ UInt16 snthID;
/*0x3e*/ UInt16 sampleSize;
/*0x40*/ UInt8 sampleArea[1];
};                                      // 0x42
typedef struct CmpSoundHeader CmpSoundHeader;
typedef CmpSoundHeader *CmpSoundHeaderPtr;

struct SndListResource;
typedef struct SndListResource SndListResource;
typedef SndListResource *SndListPtr;
typedef SndListPtr *SndListHandle;

#pragma pack(pop)

enum {
    nullCmd = 0,
    initCmd = 1,
    freeCmd = 2,
    quietCmd = 3,
    flushCmd = 4,
    reInitCmd = 5,
    waitCmd = 10,
    pauseCmd = 11,
    resumeCmd = 12,
    callBackCmd = 13,
    syncCmd = 14,
    availableCmd = 24,
    versionCmd = 25,
    totalLoadCmd = 26,
    loadCmd = 27,
    freqDurationCmd = 40,
    restCmd = 41,
    freqCmd = 42,
    ampCmd = 43,
    timbreCmd = 44,
    getAmpCmd = 45,
    volumeCmd = 46,
    getVolumeCmd = 47,
    waveTableCmd = 60,
    phaseCmd = 61,
    soundCmd = 80,
    bufferCmd = 81,
    rateCmd = 82,
    continueCmd = 83,
    doubleBufferCmd = 84,
    getRateCmd = 85,
    rateMultiplierCmd = 86,
    getRateMultiplierCmd = 87,
    sizeCmd = 90,
    convertCmd = 91,
    dataOffsetFlag = 0x8000
};

enum {
    // Sound header encodings.
    stdSH = 0x00,
    extSH = 0xFF,
    cmpSH = 0xFE,
    kMiddleC = 60,
    // Sample formats.
    k16BitLittleEndianFormat = 0x736F7774,          // 'sowt'
    k8BitOffsetBinaryFormat = 0x72617720            // 'raw '
};

enum {
    squareWaveSynth = 1,
    waveTableSynth = 3,
    sampledSynth = 5,
    initChanLeft = 0x0002,
    initChanRight = 0x0003,
    initMono = 0x0080,
    initStereo = 0x00C0,
    initNoInterp = 0x0004,
    initNoDrop = 0x0008
};

enum {
    notEnoughHardwareErr = -201,
    queueFull = -203,
    resProblem = -204,
    badChannel = -205,
    badFormat = -206,
    notEnoughBufferSpace = -207,
    channelBusy = -209,
    buffersTooSmall = -210,
    channelNotBusy = -211,
    noMoreRealTime = -212,
    siBadSoundInDevice = -221
};

pascal OSErr SndNewChannel(SndChannelPtr *chan, SInt16 synth, SInt32 init, SndCallBackUPP userRoutine);
pascal OSErr SndDoCommand(SndChannelPtr chan, const SndCommand *cmd, Boolean noWait);
pascal OSErr SndDoImmediate(SndChannelPtr chan, const SndCommand *cmd);
pascal OSErr SndChannelStatus(SndChannelPtr chan, SInt16 theLength, SCStatusPtr theStatus);
pascal NumVersion SndSoundManagerVersion(void);

// ============================================================================================
// Component Manager
// ============================================================================================

struct ComponentRecord {
    SInt32 data[1];
};
typedef struct ComponentRecord ComponentRecord;
typedef ComponentRecord *Component;

struct ComponentInstanceRecord {
    SInt32 data[1];
};
typedef struct ComponentInstanceRecord ComponentInstanceRecord;
typedef ComponentInstanceRecord *ComponentInstance;
typedef SInt32 ComponentResult;

enum {
    badComponentInstance = (SInt32)0x80008001,
    badComponentSelector = (SInt32)0x80008002,
    invalidComponentID = -3000,
    validInstancesExist = -3001,
    componentNotCaptured = -3002,
    componentDontRegister = -3003,
    unresolvedComponentDLLErr = -3004
};

pascal ComponentInstance OpenDefaultComponent(OSType componentType, OSType componentSubType);
pascal OSErr CloseComponent(ComponentInstance aComponentInstance);
pascal SInt32 GetComponentVersion(ComponentInstance aComponentInstance);
// The routine descriptor of the Component Manager's call dispatcher, exported by InterfaceLib as
// data and called through CallUniversalProc by the ComponentCall glue.
// unsure: exported as data, not as a function.
extern UniversalProcPtr CallComponentUPP;

// ============================================================================================
// Gestalt
// ============================================================================================

enum {
    gestaltSystemVersion = 0x73797376,             // 'sysv'
    gestaltAppearanceAttr = 0x61707072,            // 'appr'
    gestaltAppearanceExists = 0,
    gestaltAppearanceCompatMode = 1,
    gestaltAppearanceVersion = 0x61707676,         // 'apvr'
    gestaltPhysicalRAMSize = 0x72616D20,           // 'ram '
    gestaltLogicalRAMSize = 0x6C72616D,            // 'lram'
    gestaltQuickTime = 0x7174696D,                 // 'qtim'
    gestaltQuickTimeVersion = 0x7174696D,          // 'qtim'
    gestaltSysArchitecture = 0x73797361,           // 'sysa'
    gestalt68k = 1,
    gestaltPowerPC = 2,
    gestaltProcessorType = 0x70726F63,             // 'proc'
    gestaltNativeCPUtype = 0x63707574,             // 'cput'
    gestaltMachineType = 0x6D616368,               // 'mach'
    gestaltQuickdrawVersion = 0x71642020,          // 'qd  '
    gestalt32BitQD = 0x0200,
    gestaltOriginalQD = 0x0000,
    gestaltQuickdrawFeatures = 0x71647277,         // 'qdrw'
    gestaltHasColor = 0,
    gestaltHasDeepGWorlds = 1,
    gestaltDisplayMgrAttr = 0x64706C79,            // 'dply'
    gestaltDisplayMgrPresent = 0,
    gestaltDisplayMgrVers = 0x64706C76,            // 'dplv'
    gestaltThreadMgrAttr = 0x74686473,             // 'thds'
    gestaltThreadMgrPresent = 0,
    gestaltThreadsLibraryPresent = 2,
    gestaltUSBAttr = 0x75736220,                   // 'usb '
    gestaltUSBPresent = 0,
    gestaltSoundAttr = 0x736E6420,                 // 'snd '
    gestaltFSAttr = 0x66732020,                    // 'fs  '
    gestaltHasFSSpecCalls = 1,
    gestaltFSSupports2TBVols = 5,
    gestaltFindFolderAttr = 0x666F6C64,            // 'fold'
    gestaltFindFolderPresent = 0,
    gestaltAliasMgrAttr = 0x616C6973,              // 'alis'
    gestaltAliasMgrPresent = 0,
    gestaltAppleEventsAttr = 0x65766E74,           // 'evnt'
    gestaltAppleEventsPresent = 0,
    gestaltHelpMgrAttr = 0x68656C70,               // 'help'
    gestaltHelpMgrPresent = 0,
    gestaltStandardFileAttr = 0x73746466,          // 'stdf'
    gestaltStandardFile58 = 0,
    gestaltDTMgrAttr = 0x6474616D,                 // 'dtam' unsure: no documented attr list here
    gestaltCFMAttr = 0x63667267,                   // 'cfrg'
    gestaltCFMPresent = 0,
    gestaltVMAttr = 0x766D2020,                    // 'vm  '
    gestaltVMPresent = 0,
    gestaltOSAttr = 0x6F732020,                    // 'os  '
    gestaltLaunchControl = 3,
    gestaltTempMemSupport = 4
};

enum {
    gestaltUnknownErr = -5550,
    gestaltUndefSelectorErr = -5551,
    gestaltDupSelectorErr = -5552,
    gestaltLocationErr = -5553
};

pascal OSErr Gestalt(OSType selector, SInt32 *response);

// ============================================================================================
// Disk Initialization
// ============================================================================================

pascal void DILoad(void);
pascal void DIUnload(void);
pascal SInt16 DIBadMount(Point where, UInt32 evtMessage);

// ============================================================================================
// Help Manager
// ============================================================================================

enum {
    hmBalloonAborted = -853,
    hmSameAsLastBalloon = -854,
    hmHelpDisabled = -850,
    hmNoBalloonUp = -862,
    hmHelpManagerNotInited = -855
};

pascal Boolean HMGetBalloons(void);
pascal OSErr HMSetBalloons(Boolean flag);
pascal Boolean HMIsBalloon(void);
pascal OSErr HMRemoveBalloon(void);

// ============================================================================================
// Thread Manager
// ============================================================================================

typedef UInt32 ThreadID;
typedef UInt32 ThreadStyle;
typedef UInt32 ThreadOptions;
typedef pascal void *(*ThreadEntryProcPtr)(void *threadParam);

enum {
    kNoThreadID = 0,
    kCurrentThreadID = 1,
    kApplicationThreadID = 2
};

enum {
    kCooperativeThread = 1L << 0,
    kPreemptiveThread = 1L << 1
};

enum {
    kNewSuspend = 1 << 0,
    kUsePremadeThread = 1 << 1,
    kCreateIfNeeded = 1 << 2,
    kFPUNotNeeded = 1 << 3,
    kExactMatchThread = 1 << 4
};

enum {
    threadTooManyReqsErr = -617,
    threadNotFoundErr = -618,
    threadProtocolErr = -619
};

pascal OSErr NewThread(ThreadStyle threadStyle, ThreadEntryUPP threadEntry, void *threadParam, Size stackSize,
                       ThreadOptions options, void **threadResult, ThreadID *threadMade);

// ============================================================================================
// Display Manager
// ============================================================================================

#pragma pack(push, 2)

struct VDSwitchInfoRec {
/*0x00*/ UInt16 csMode;
/*0x02*/ UInt32 csData;
/*0x06*/ UInt16 csPage;
/*0x08*/ Ptr csBaseAddr;
/*0x0c*/ UInt32 csReserved;
};                                      // 16
typedef struct VDSwitchInfoRec VDSwitchInfoRec;
typedef VDSwitchInfoRec *VDSwitchInfoPtr;

#pragma pack(pop)

pascal OSErr DMGetDisplayMode(GDHandle theDevice, VDSwitchInfoPtr switchInfo);

// ============================================================================================
// Date and Time, International Utilities
// ============================================================================================

#pragma pack(push, 2)

struct DateTimeRec {
/*0x00*/ SInt16 year;
/*0x02*/ SInt16 month;
/*0x04*/ SInt16 day;
/*0x06*/ SInt16 hour;
/*0x08*/ SInt16 minute;
/*0x0a*/ SInt16 second;
/*0x0c*/ SInt16 dayOfWeek;
};                                      // 14
typedef struct DateTimeRec DateTimeRec;

#pragma pack(pop)

typedef SInt8 DateForm;
enum {
    shortDate = 0,
    longDate = 1,
    abbrevDate = 2
};

pascal void GetDateTime(UInt32 *secs);
pascal void DateToSeconds(const DateTimeRec *d, UInt32 *secs);
pascal void IUDateString(SInt32 dateTime, DateForm longFlag, Str255 result);
pascal void IUTimeString(SInt32 dateTime, Boolean wantSeconds, Str255 result);

// ============================================================================================
// Text utilities
// ============================================================================================

// Script Manager: the system script, as a ScriptCode argument.
enum { smSystemScript = -1 };

pascal SInt32 Munger(Handle h, SInt32 offset, const void *ptr1, SInt32 len1, const void *ptr2, SInt32 len2);
pascal Boolean EqualString(ConstStr255Param str1, ConstStr255Param str2, Boolean caseSensitive,
                           Boolean diacSensitive);
StringPtr c2pstr(char *aStr);
char *p2cstr(StringPtr aStr);

// ============================================================================================
// MathLib (PowerPC numerics: decimal conversion)
// ============================================================================================

enum { SIGDIGLEN = 36 };                // PowerPC MathLib; 68k SANE used 20
enum {
    FLOATDECIMAL = 0,
    FIXEDDECIMAL = 1
};

#pragma pack(push, 2)

struct decimal {
/*0x00*/ char sgn;
/*0x01*/ char unused;
/*0x02*/ SInt16 exp;
    struct {
/*0x04*/ unsigned char length;
/*0x05*/ unsigned char text[SIGDIGLEN];
/*0x29*/ unsigned char unused;
    } sig;
};                                      // 42
typedef struct decimal decimal;

struct decform {
/*0x00*/ char style;
/*0x01*/ char unused;
/*0x02*/ SInt16 digits;
};                                      // 4
typedef struct decform decform;

#pragma pack(pop)

// double_t is double on PowerPC.
void num2dec(const decform *f, double x, decimal *d);

// ============================================================================================
// Debugger
// ============================================================================================

pascal void DebugStr(ConstStr255Param debuggerMsg);

#ifdef __cplusplus
}
#endif
