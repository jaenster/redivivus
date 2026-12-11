#pragma once

// The original's own type names, as aliases of the tree's types.
//
// The tree names its types after the community's conventions (D2UnitStrc, D2RoomStrc ...). The
// original source used other names, and some of them survive: in RTTI type descriptors, in the casts
// and sizeof expressions its asserts quote, and in Storm's own signatures. Each alias below maps one
// such name onto the type the evidence lands on. Only names whose mapping is proven or strong are
// here; the evidence is docs/data/original-type-names.tsv in the workspace. Aliases are typedefs:
// they change no type, so a function may be written with either name.
//
// Include it where the names are used; it is deliberately not part of d2_platform.h. Measured: put
// into every unit, its declarations move VC8's register and stack-slot choice in 11 functions (the
// per-unit symbol phase), with no change to any type. The header needs d2_enums.h (d2_platform.h
// brings it) and nothing else.
//
// Names the original used for which the tree has no type yet are declared at the end, as incomplete
// types only: the evidence gives their names (and some sizes), never their fields.
//
// Left out on purpose: names that already denote a different declaration in the tree. ARCHIVEREC,
// FILEREC, HANDLER, REQUEST and AUDIOSTREAM are tags of their own there (Storm's TSList and
// TSLinkedNode instances), though the evidence proves them to be D2ArchiveStrc, D2MPQFileStrc,
// StormFaultHandlerNodeStrc, D2StormAsyncOpStrc and D2StormAudioStreamRec; WNDREC, BREAKCMD,
// EVENTREC and TALLOCREC are declared already. Also left out: names whose mapping is a guess, the
// D2R-only spelling TSGAMEDATA, and the original's enum names that have no counterpart (an enum
// cannot be declared without its values in C++03).

// ---- Units, rooms, the dungeon --------------------------------------------------------------
typedef struct D2UnitStrc UNIT;           // proven: D2R signatures paired to 1.14d; ptUnit params
typedef struct D2UnitStrc *HUNIT;         // proven: `(HUNIT) ptUnit` casts in 21 Windows builds
typedef struct D2UnitStrc *PUNIT;         // strong: `((PUNIT) hUnit)->nListNo` (Mac 1.10b)
typedef eD2UnitType UNIT_TYPE;            // strong: D2R mangled names, UNIT_PLAYER.. values
typedef struct D2RoomStrc ROOM;           // proven: `((ROOM *) hRoom)->tCoords` = our sCoords at +0x4C
typedef struct D2RoomExStrc DRLG_ROOM;    // strong: D2R level-translation signatures
typedef struct D2DrlgLevelStrc DRLG_LEVEL; // strong: D2R signatures; ptDrlgLevel params
typedef struct D2DrlgStrc DRLG;           // strong: D2R DrlgTilingUpdate(DRLG *)
typedef struct D2DrlgActStrc ACT;         // strong: D2R DungeonRemovePastLevels(ACT *) = FreeDungeons
typedef struct D2InventoryStrc *HINVENTORY; // strong: `(HINVENTORY)pInventory`

// ---- Server ----------------------------------------------------------------------------------
typedef struct HSGAMEDATA__ *HSGAMEDATA;         // proven: TSExportTableSimple<SGAMEDATA,HSGAMEDATA__*,0>
typedef struct HSGAMEDATALOCK__ *HSGAMEDATALOCK; // proven: TSExportTableSync<..,HSGAMEDATALOCK__*,..>
typedef struct D2ClientStrc SCLIENT;             // strong: `((SCLIENT*)hClient)->wPlayerFlags`
typedef eD2PlayerClassID PLAYER_CLASS;           // strong: D2R mangled names
typedef eD2BodyLoc EINVBODYLOC;                  // strong: D2R mangled names
typedef void (__fastcall *PTOBJECTINIT)(struct D2ObjectInitFnArg *pInitArg); // proven name: the sgInitTable element (`sizeof(sgInitTable)/sizeof(PTOBJECTINIT)`), our OBJECTSINITFN

// ---- Client, graphics, sound -----------------------------------------------------------------
typedef struct D2GameViewStrc TVIEWDATA;         // proven: ViewDraw2(TVIEWDATA *) paired at 00476bc0
typedef struct D2CofHeaderDisk TCOFHEADER;       // strong: ->bVersion == COF_VERSION, layout matches
typedef struct D2CofHeaderDisk *PTCOFHEADER;     // proven: `(PTCOFHEADER)lpbCofData` in every build
typedef struct D2SoundChannelStrc TSOUNDCHANNEL; // strong: D2R SoundChan.cpp signatures
typedef eD2Sounds ESOUND;                        // strong: D2R SoundSelectRandom(ESOUND, ..)
typedef struct HCELLIST__ *HCELLIST;             // proven: TSExportTableSync<CELLIST,HCELLIST__*,..>
typedef struct HLOCKEDCELLIST__ *HLOCKEDCELLIST; // proven: same template
typedef eD2ApplicationMode MODSTATE;             // strong: CommonMain(.., MODSTATE); geModState

// ---- Storm -----------------------------------------------------------------------------------
typedef struct D2ArchiveStrc *HSARCHIVE;         // proven: Storm's signatures
typedef struct D2MPQFileStrc *HSFILE;            // proven: Storm's signatures
typedef struct D2FogHeapDescStrc *HEAPPTR;       // strong: Storm's signatures
typedef struct StormCmdProcessingStrc *PROCESSINGPTR;   // strong: Storm's signatures
typedef struct D2SevtHandlerTableStrc *IDHASHTABLEPTR;  // strong: Storm's signatures
typedef struct D2GifLzwEncoderStrc GIFCOMPRESSREC;      // strong: Storm's signatures
typedef struct SMemHeapDetailsStrc *LPSMEMHEAPDETAILS;  // strong: Storm's signatures
// Storm's callback types. The original kept SEVTHANDLER and SMSGHANDLER apart; the tree has one.
typedef void (__stdcall *SEVTHANDLER)(void *pData);                // = pfnSEvtHandler
typedef void (__stdcall *SMSGHANDLER)(void *pData);                // = pfnSEvtHandler
typedef int32_t (__stdcall *SCMDERRORCALLBACK)(uint32_t *pErrorInfo); // = pfnSCmdErrorCallback
typedef int (__stdcall *SCMDEXTRACALLBACK)(char *szArg);           // = pfnSCmdUnknownArgCallback
typedef int (__stdcall *SFILEERRORPROC)(void *pnBytesRead, uint32_t dwLastError, int32_t nRetryCount); // = pfnSFileReadError
typedef int (__stdcall *SMSGIDLEPROC)(int nIdleIteration);         // = pfnStormMsgIdleCallback
typedef void *(__stdcall *SBMPALLOCPROC)(uint32_t nSize);          // = pfnSBmpAllocCallback

// ---- Original types the tree has no counterpart for yet ------------------------------------
// Incomplete on purpose: name and evidence only. Complete one where its struct is found.
struct TPLAYERtSaveHeader;  // D2Launch SaveLoad.cpp: nSize == sizeof(TPLAYERtSaveHeader)
struct TD2PoolFreeAllocHdr; // Fog pool: sizeof(TD2PoolFreeAllocHdr) + pHdr->nActualSize
struct TD2PoolDebugHeader;  // Fog pool: sizeof(TD2PoolDebugHeader) + pDebugHdr->nActualSize
struct SPktHdr;             // D2Client SCmd.cpp: packetSize == ptMsgStruct->nCmdSize + sizeof(SPktHdr)
struct SCmdItemEx;          // item packet builder: len <= sizeof(SCmdItemEx)
struct SRVMSG4;             // Fog D2QSSocket.cpp: wBytes < MAXBUFFERSIZE - sizeof(SRVMSG4)
struct SUPDATE;             // Game.cpp: nUpdateSize <= ((512 - sizeof(SUPDATEHDR)) / sizeof(SUPDATE))
struct SUPDATEHDR;          // same site
struct TD2PKT;              // Client.cpp: msgSize <= sizeof(TD2PKT)
struct TCmd;                // the ptCmd records (fields bCmd, eCmd, wX, dwId, bUnitTOU)
struct D2NETCLTHEARTBEAT;   // D2Game CCmd.cpp: sizeof(D2NETCLTHEARTBEAT) == nLen
struct D2NETCLTSYSCMD;      // D2Game CCmd.cpp: nLen == sizeof(D2NETCLTSYSCMD)
struct D2NETCLTSYSCLOOP;    // D2Game CCmd.cpp: nLen == sizeof(D2NETCLTSYSCLOOP)
struct TSOUNDINST;          // SoundInst.cpp ptInst (field hChannel); D2R sSoundChannelFindFree(TSOUNDINST*, ..)
struct TCELDATA;            // SpriteCache.cpp/Codec.cpp ptCelData (fields tHeader, bFlags, dwOffsets)
struct TGFXBLOCK;           // SpriteCache.cpp ptGfxNode->tGfxBlock
struct TCELSTRIPPEDHEADER;  // SpriteCache.cpp: GetFileSize() % sizeof(TCELSTRIPPEDHEADER) == 0
struct TMESSAGESOURCE;      // RTTI .?AUTMESSAGESOURCE@@ (D2Client, D2gfx), the TSList<TMESSAGESOURCE> nodes
union AIFIND_PARMS;         // the AI find callbacks' parameter block, a union
