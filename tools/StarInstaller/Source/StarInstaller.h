// StarInstaller.h (ours): the declarations the installer's own units share - types used by more
// than one unit, every function called from another unit or through a transition vector, and the
// globals more than one unit touches. Units are listed in link order. Unit and function names are
// ours unless noted: only StarInstaller.cpp, StarInstallerFiles.cpp and StarInstallerPage.cpp are
// attested (by __FILE__ strings passed to SMemAlloc/SMemFree), and StarInstallerOptions.cpp by the
// same string in the LoD 1.07 installer; Crypt.cpp and the CD-key check take the names of their
// tools/DiabInst counterparts (Source/Crypt.cpp, Source/UserDlg.cpp).
//
// Field offsets in comments are those of the 32-bit PowerPC build (Metrowerks CodeWarrior), read
// from the field accesses in the code.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "../compat/MacToolbox.h"
#include "../compat/MacStorm.h"
#include "../compat/Libraries.h"
#include "../compat/Endian.h"
#include "../Mopaq/mpqapi.h"

// ---------------------------------------------------------------------------------------------
// Resources shared by several units.
// ---------------------------------------------------------------------------------------------

// STR# 1000 holds every alert, prompt and status text (titles, messages, folder and log names).
#define kInstallerStringsID     1000

// The item ModalEventFilter (StarInstaller.cpp) hands back on a null event once g_Quit is set; every
// installer dialog loop ends on it.
#define kQuitItem               (-9999)

// ---------------------------------------------------------------------------------------------
// The install table (StarInstallerFiles.cpp, 26 records at 0x1001b230). There is no external
// script: the table is the install script.
// ---------------------------------------------------------------------------------------------

// Record flags (+0x10). The high byte is the install-type mask, ANDed with the caller's mask.
enum {
    kInstallFromTome        = 0x00000001,   // source is a member of the Installer Tome MPQ, else a CD file
    kInstallIntoArchive     = 0x00000002,   // destination is a member of the archive at +0x04
    kInstallArchiveRaw      = 0x00000004,   // with 0x2: add with MPQ flags 1 instead of 0x30201
    kInstallControlPanel    = 0x00000010,   // system file for the Control Panels folder (staged first)
    kInstallExtension       = 0x00000020,   // system file for the Extensions folder (staged first)
    kInstallRegisterApp     = 0x00000040,   // desktop database entry plus an alias after the copy
    kInstallFlag80          = 0x00000080,   // set only on RF.Diablo II; never tested
    kInstallNeedsRestart    = 0x00000100,   // installing it requires a restart
    kInstallCDKey           = 0x00000200,   // member = the encrypted CD key
    kInstallOwnerName       = 0x00000400,   // member = the encrypted owner name
    kInstallEncryptedMember = 0x00000800,   // member = an encrypted copy of a Tome member (unused)
    kInstallDiscChange      = 0x00002000,   // disc record: switch to the volume at +0x00
    kInstallReplaceParent   = 0x00008000,   // resolve into the parent folder (unused)
    kInstallTypeMask        = (int32_t)0xFF000000
};

// Install-type masks (InstallTypeToFlags 0x1000a59c maps install types 1-6 to these).
enum {
    kInstallTypeGameMask    = 0x0E000000,   // the full game install (types 1-3)
    kInstallTypeGameOption  = 0x3E000000,   // Install Options item 7 "Install Diablo II"
    kInstallTypeDrawSprocket = 0x40000000,  // Install Options item 13
    kInstallTypeInputSprocket = (int32_t)0x80000000 // Install Options item 8
};

// Record state (+0x24).
enum {
    kInstallStateDataFork   = 0x20,         // target is the data fork (DF. member)
    kInstallStateResFork    = 0x40,         // target is the resource fork (RF. member)
    kInstallStateCreated    = 0x80          // created by this install: logged, rolled back on failure
};

struct InstallFileEntry {
/*0x00*/ const char *volumeName;        // disc records: the volume; files: prefix of the source path
/*0x04*/ const char *destination;       // '\\'-separated sub-path under the install folder, or the archive
/*0x08*/ const char *source;            // Tome member, CD path ("Support:..."), or member name
/*0x0c*/ const char *fileName;          // destination name override; disc records: display name
/*0x10*/ UInt32 flags;                  // kInstall* above, high byte = install-type mask
/*0x14*/ Point iconLocation;            // Finder location, stored as (v - 20001, h - 20001)
/*0x18*/ OSType creator;
/*0x1c*/ OSType fileType;
/*0x20*/ SInt32 fixedSize;              // bytes for ComputeInstallSize; 0 = measure the source
/*0x24*/ UInt8 state;                   // kInstallState* (lbz/stb at +0x24)
/*0x25*/ UInt8 reserved25[3];
/*0x28*/ FSSpec target;                 // runtime: resolved target file or archive
/*0x6e*/ FSSpec finalLocation;          // runtime: CommitInstall moves +0x28 here; never written in 1.00
};                                      // 0xb4
typedef struct InstallFileEntry InstallFileEntry;

#define kInstallFileCount       26

// The install state PageDetectInstallState derives from the "Diablo II Files" sub-folders that
// exist; the page items' <REQ n> is tested against it.
enum {
    kInstalledNone          = 0,
    kInstalledBase          = 1,            // Game Data, Sounds, Speech (folder mask 7)
    kInstalledGraphics      = 2,            // + Graphics (mask 0xF)
    kInstalledMovies        = 4             // + Movies (mask 0x1F)
};

// ---------------------------------------------------------------------------------------------
// Menu state for the movable-modal dialogs (built by BeginModalMenus 0x1000ac0c, used by
// DlgUtil.cpp's menu handling). Callers keep it on the stack.
// ---------------------------------------------------------------------------------------------
struct ModalMenuState {
/*0x00*/ UInt32 enabledMenus;           // menus that were enabled: bit 0 Apple, 1 File, 2 Edit
/*0x04*/ UInt32 enableFile;             // BeginModalMenus' third argument: keep the File menu
/*0x08*/ SInt16 appleMenuID;            // 0x80
/*0x0a*/ SInt16 appleItemsKept;         // 2
/*0x0c*/ SInt16 editMenuID;             // 0x82
/*0x0e*/ SInt16 undoItem;               // 1
/*0x10*/ SInt16 cutItem;                // 3
/*0x12*/ SInt16 copyItem;               // 4
/*0x14*/ SInt16 pasteItem;              // 5
/*0x16*/ SInt16 clearItem;              // 6
/*0x18*/ SInt16 selectAllItem;          // 8
/*0x1a*/ UInt16 editFlags;              // derived enable flags (0x4000 = paste possible)
/*0x1c*/ UInt32 savedEditEnableFlags;   // the Edit menu's enableFlags before the dialog
};                                      // 0x20
typedef struct ModalMenuState ModalMenuState;

// MovableModalDialog's optional callbacks (DlgUtil.cpp; RunMovableModalDialog passes NULL for
// both). The idle routine runs once per event; the menu routine sees a menu choice first and
// returns true when it has handled it.
typedef void (*MODALIDLEPROC)(DialogPtr theDialog, ModalMenuState *menus);
typedef Boolean (*MODALMENUPROC)(DialogPtr theDialog, ModalMenuState *menus, SInt32 menuResult,
                                 DialogItemIndex *itemHit);

// ---------------------------------------------------------------------------------------------
// The page model (StarInstallerPage.cpp): one item per string of the page's 'STR#'.
// 50 items at 0x1001d880.
// ---------------------------------------------------------------------------------------------
struct PageItem {
/*0x00*/ Rect bounds;                   // hit rect (PtInRect)
/*0x08*/ char hotKey;                   // <HOT>, upper-cased
/*0x09*/ UInt8 clickable;               // has CLK, URL, APP or INS
/*0x0a*/ UInt8 disabled;                // <REQ n> not met: not drawn, not hit
/*0x0b*/ UInt8 escapeItem;              // <ESC>
/*0x0c*/ OSType clickPage;              // <CLK xxxx>
/*0x10*/ SInt32 installType;            // <INS n>
/*0x14*/ char url[0x32];                // <URL ...>
/*0x46*/ char appPath[0x52];            // <APP ...>
};                                      // 0x98
typedef struct PageItem PageItem;

#define kPageItemCount          50

// ---------------------------------------------------------------------------------------------
// The text engine (Font.cpp): StarCraft .fnt fonts. FontLoad converts the little-endian header
// magic and glyph offsets in place; offsets become pointers (0 = no glyph).
// ---------------------------------------------------------------------------------------------
struct FontGlyph {
/*0x00*/ UInt8 width;
/*0x01*/ UInt8 height;
/*0x02*/ UInt8 xOffset;
/*0x03*/ UInt8 yOffset;
/*0x04*/ UInt8 data[1];                 // RLE: byte >> 3 = skip, byte & 7 = colour index
};
typedef struct FontGlyph FontGlyph;

struct FontHeader {
/*0x00*/ UInt32 magic;                  // 'FONT'
/*0x04*/ UInt8 lowChar;
/*0x05*/ UInt8 highChar;
/*0x06*/ UInt8 maxWidth;
/*0x07*/ UInt8 maxHeight;
/*0x08*/ FontGlyph *glyphs[1];          // highChar - lowChar + 1 entries, LE offsets on disk
};
typedef struct FontHeader FontHeader;

// Control codes inside text strings.
enum {
    kTextColorRestore       = 0x01,         // 1 restores the previous colour; 2..7 select a remap table
    kTextTab                = 0x09,
    kTextLineFeed           = 0x0a,
    kTextFormFeed           = 0x0c,         // ends the block
    kTextRightAlign         = 0x12,
    kTextCenter             = 0x13
};

// Text flags (TextSetFont sets 0x11).
enum {
    kTextFlagCenter         = 0x02,
    kTextFlagRight          = 0x04,
    kTextFlagVCenter        = 0x20,
    kTextFlagMeasure        = 0x40
};

// The file callbacks FontLoad and FontFree take; the page passes its SFile-based pair.
typedef void *(*FONTLOADPROC)(const char *filename, UInt32 *size);
typedef void (*FONTFREEPROC)(void *data);

// ---------------------------------------------------------------------------------------------
// The installer's own callback shapes. On a CFM build a function pointer is the routine's
// transition vector; the installer calls these directly (through __ptr_glue).
// ---------------------------------------------------------------------------------------------

// The scroll-bar callback the text dialog keeps in the control's contrlAction field and calls
// with the new and the old control value.
typedef void (*SCROLLBARPROC)(SInt16 newValue, SInt16 oldValue);

// LaunchURLWithInternetConfig's abort poll; nonzero aborts.
typedef BOOL (*URLABORTPROC)(void *arg);

// =============================================================================================
// AppShell.cpp (0x10000384-0x1000047f)
// =============================================================================================

// Transition vector 0x1001b020; FatalError only tests whether it is linked.
void *AllocMemory(size_t size);
// "Unknown install type": DebugStr when AllocMemory is absent, else Storm's FPvfatal.
void FatalError(const char *format, ...);

// =============================================================================================
// UIUtil.cpp (0x10000480-0x1000071f)
// =============================================================================================
void SetBusyCursor(void);
void DisableBalloonHelp(void);
// Returns true if balloons were turned on.
Boolean ToggleBalloonHelp(void);

// =============================================================================================
// Crypt.cpp (0x10000720-0x100027a3): the CD-key data cipher (names as DiabInst Source/Crypt.cpp).
// SwapDwordsLE is declared in ../Mopaq/mpqapi.h, which uses it too. Only EncodedSize, EncodeData
// and RandomString are called from other units; the rest is declared for the native behaviour
// test.
// =============================================================================================

// The number of slots of the IDEA key and SHA context arrays (g_IdeaKeys, g_ShaContexts).
#define CRYPT_SLOTS 3

struct SHACONTEXT {                     // 0x5c bytes
/*0x00*/ DWORD state[5];
/*0x14*/ int32_t count[2];              // bits processed, low and high
/*0x1c*/ DWORD buffer[16];              // the block, host order after ShaProcess's swap
};
typedef struct SHACONTEXT SHACONTEXT;

void SwapWordsLE(WORD *data, int count);
void CryptClear(void);
void CryptInit(BOOL encrypt, LPCSTR password);
DWORD EncodedSize(DWORD size);
void EncodeData(LPBYTE data, DWORD size, DWORD buffersize, LPCSTR password);
DWORD IdeaMul(DWORD a, DWORD b);
DWORD IdeaInverse(DWORD x);
void IdeaExpandKey(const WORD *userkey, WORD *key);
void IdeaInvertKey(const WORD *key, WORD *inverse);
void IdeaCipher(const WORD *in, WORD *out, const WORD *key);
void IdeaClearKeys(void);
void IdeaCrypt(int slot, WORD *in, WORD *out);
void IdeaSetKey(int slot, BOOL encrypt, const BYTE *userkey);
void ShaInitContext(SHACONTEXT *context);
void ShaTransform(SHACONTEXT *context);
void ShaProcess(SHACONTEXT *context, const BYTE *data, int bytes);
void ShaClearContexts(void);
void ShaGetDigest(int slot, DWORD *digest);
void ShaUpdate(int slot, const BYTE *block, DWORD *digest);
void ShaInit(int slot);
void RandomString(LPSTR buffer, DWORD buffersize);

// =============================================================================================
// InstallerErrors.cpp (0x100027a4-0x10002b27)
// =============================================================================================

// err selects the alert: 0 note-style (kind 3), -1 caution (2), -2 stop (1); any other value is
// an OSErr appended as "  (%d)". titleIndex 0 = no title. Messages are STR# 1000 printf formats.
void ShowErrorAlert(OSErr err, SInt16 titleIndex, SInt16 messageIndex, ...);
// The same with OK/Cancel; true when OK was chosen.
Boolean ShowConfirmAlert(OSErr err, SInt16 titleIndex, SInt16 messageIndex, ...);
// Title STR 20; dskFulErr appends STR 21, any other nonzero err "  (%d)".
void ShowOSErrorAlert(OSErr err, SInt16 messageIndex, ...);
// Any out-parameter may be NULL.
OSErr GetCurrentProcessInfo(StringPtr processName, FSSpec *appSpec, OSType *signature, ProcessSerialNumber *psn);

// =============================================================================================
// StarInstallerFiles.cpp (0x10002b28-0x10006507): the install engine.
// =============================================================================================
void ResetInstallState(void);
void InitInstallState(void);
// Bytes the records in `mask` need (fixed sizes, Tome members, CD files, encrypted strings).
SInt32 ComputeInstallSize(const char *ownerName, const char *cdKey, UInt32 mask);
// Resolves and pre-allocates every target (the disk-space check). *usedInstallFolder is set when
// the install folder was created or used.
OSErr ReserveInstallFiles(const FSSpec *installFolder, const char *ownerName, const char *cdKey, UInt32 mask,
                          Boolean *usedInstallFolder);
// Thin-thread body (transition vector 0x1001b028); param = {FSSpec *aliasFolder; char *ownerName;
// char *cdKey; UInt32 mask}.
void InstallThreadProc(void *param);
// Nonzero when every record was installed.
BOOL RunInstallWithProgress(const FSSpec *aliasFolder, const char *ownerName, const char *cdKey, UInt32 mask);
void CommitInstall(UInt32 mask, const FSSpec *logFolder, Boolean *needsRestart);
void RollbackInstall(void);
// Orders two 'vers' NumVersions: 1 when ours is newer, -1 when older, else 0.
SInt32 CompareVersRecords(const NumVersion *ours, const NumVersion *theirs);

// =============================================================================================
// ProgressDialog.cpp (0x10006508-0x1000695f): the install progress dialog (DLOG 3001), driven by
// StarInstallerFiles.cpp.
// =============================================================================================

// Transition vector 0x1001b030.
pascal Boolean ProgressDialogFilter(DialogPtr theDialog, EventRecord *theEvent, DialogItemIndex *itemHit);
void OpenProgressDialog(void);
// Handles an updateEvt for the progress window; NULL or another window does nothing.
void RedrawProgressDialog(const EventRecord *event);
// Runs the dialog until Cancel, the end of the install or a fatal I/O error (which also sets
// g_Quit); true when cancelled.
Boolean RunProgressDialog(void);
void CloseProgressDialog(void);
// Called from the install thread: bytes done and total, and the status line (NULL keeps it).
void UpdateProgress(UInt32 bytesDone, UInt32 bytesTotal, ConstStr255Param status);
// Called from the install thread when it has finished; the filter then ends the dialog.
void SignalProgressDone(void);

// =============================================================================================
// TextDialog.cpp (0x10006960-0x10007487): the scrolling TEXT/styl dialog.
// =============================================================================================

// text NULL: TEXT/styl resource textID. filter is called first by the dialog's own filter.
Boolean RunTextDialog(SInt16 dialogID, ModalFilterProcPtr filter, SInt16 textID, Handle text, Boolean showSaveButton);
// Transition vector 0x1001b040 (an SCROLLBARPROC).
void ScrollTextAction(SInt16 newValue, SInt16 oldValue);
// Transition vector 0x1001b050 (user item 4).
pascal void DrawTextUserItem(DialogPtr theDialog, DialogItemIndex itemNo);
// Transition vector 0x1001b048.
pascal Boolean TextDialogFilter(DialogPtr theDialog, EventRecord *theEvent, DialogItemIndex *itemHit);
// Transition vector 0x1001b038.
pascal void ScrollBarActionProc(ControlHandle theControl, ControlPartCode partCode);

// =============================================================================================
// LaunchURL.cpp (0x10007488-0x100077eb): a URL handed to Internet Config's helper application.
// =============================================================================================

// 0 ok, 1 bad argument or cancelled, 2 no Internet Config, 3 no helper, 4 out of memory, 5 other
// error, 6 aborted.
SInt32 LaunchURLWithInternetConfig(const char *url, SInt32 length, URLABORTPROC abortProc, void *abortArg);

// =============================================================================================
// StarInstallerOptions.cpp (0x100077ec-0x10008577): DLOG 3002 and the folder picker.
// =============================================================================================

// *flags: install-type mask in, chosen options out. *quit is set when the installer should quit.
Boolean RunInstallOptionsDialog(UInt32 *flags, FSSpec *installFolder, Boolean *quit);
// Transition vector 0x1001b068.
pascal Boolean InstallOptionsFilter(DialogPtr theDialog, EventRecord *theEvent, DialogItemIndex *itemHit);
// Transition vector 0x1001b060 (CustomPutFile dlgHook).
pascal SInt16 SelectFolderDlgHook(SInt16 item, DialogPtr theDialog, void *yourDataPtr);
// Transition vector 0x1001b058 (CustomPutFile filterProc).
pascal Boolean SelectFolderFilter(DialogPtr theDialog, EventRecord *theEvent, SInt16 *itemHit, void *yourDataPtr);

// =============================================================================================
// AliasUtil.cpp (0x10008578-0x100088ab, after MoreFiles' PBXGetVolInfoSyncGlue): alias files
// (CreateAliasFile 0x100085f8 is file-local).
// =============================================================================================
OSErr MakeAliasFileToTarget(const FSSpec *aliasFile, const FSSpec *target);

// =============================================================================================
// StarInstaller.cpp (0x100088ac-0x1000ac0b)
// =============================================================================================
void FadeOutAndStopSounds(void);
// name: an MPQ member preloaded by InitSound ("SetupDat\\Audio\\...wav").
void PlaySound(const char *name);
// Finds the CD named volumeName and records its path prefix in g_SourcePath; with
// ejectOtherDiscs, ejects other CDs when it is absent.
Boolean FindInstallDisc(const char *volumeName, Boolean ejectOtherDiscs);
Boolean OpenInstallerArchives(const char *volumeName, const char *resourcesPath, const char *tomePath);
void CloseInstallerArchives(void);
// Transition vector 0x1001b078.
pascal Boolean InsertDiscFilter(DialogPtr theDialog, EventRecord *theEvent, DialogItemIndex *itemHit);
// DLOG 3007 until the disc is in (true) or Cancel (false).
Boolean EnsureInstallDiscInserted(const char *volumeName, const char *discName);
// Transition vector 0x1001b070: the filter every installer dialog chains to.
pascal Boolean ModalEventFilter(DialogPtr theDialog, EventRecord *theEvent, DialogItemIndex *itemHit);
void LaunchApplicationByName(const char *path);
OSErr LoadInstallLocation(FSSpec *installFolder);
void RunInstall(SInt32 installType);

// =============================================================================================
// DialogHelpers.cpp (0x1000ac0c-0x1000b067): the menu bar around a movable-modal dialog, and
// dialog-item helpers.
// =============================================================================================

// Disables the Apple, File and Edit menus for the dialog; enableFile keeps the File menu and its
// item 1 enabled.
void BeginModalMenus(DialogPtr theDialog, ModalMenuState *menus, Boolean enableFile);
void EndModalMenus(DialogPtr theDialog, ModalMenuState *menus);
Handle GetDialogItemHandle(DialogPtr theDialog, DialogItemIndex itemNo);
void SetCheckBox(DialogPtr theDialog, DialogItemIndex itemNo, Boolean checked);
Boolean GetCheckBox(DialogPtr theDialog, DialogItemIndex itemNo);
void EnableDialogItem(DialogPtr theDialog, DialogItemIndex itemNo, Boolean enable);

// =============================================================================================
// CDKey.cpp (0x1000b068-0x1000c153): DLOG 2100 and the check of DiabInst's UserDlg.cpp.
// =============================================================================================

// The key check; RunCDKeyDialog and CDKeyDialogFilter are its only callers in the installer, the
// rest is declared for the native behaviour test.
char HexChar(int value);
int HexValue(char c);
int KeyCharValue(int c);
BOOL IsKeyAlphabet(LPCSTR key);
void DecodeKey(LPSTR key, DWORD *check);
// On failure: STR# 2199 indexes of the alert's title and message, and the number its %d takes.
Boolean CheckNameAndCDKey(const char *name, const char *key, int *titleIndex, int *messageIndex,
                          int *messageArg);
// ownerName and cdKey receive the entered name and the 16 key characters.
Boolean RunCDKeyDialog(char *ownerName, char *cdKey);
// Transition vector 0x1001b080.
pascal Boolean CDKeyDialogFilter(DialogPtr theDialog, EventRecord *theEvent, DialogItemIndex *itemHit);

// =============================================================================================
// FinderEvents.cpp (0x1000c154-0x1000cb23): Apple events to the Finder.
// =============================================================================================

// An Apple event addressed to the Finder process (signature 'MACS', or 'mfdr'). No vtable; the
// destructor is reached through transition vector 0x1001b088. Mac 68k alignment: the reply sits at
// +0x0a and the send mode at +0x12.
#pragma pack(push, 2)
class TFinderEvent {
public:
    TFinderEvent(AEEventClass eventClass, AEEventID eventID);
    ~TFinderEvent();
    OSErr Send();

/*0x00*/ AppleEvent m_event;
/*0x08*/ OSErr m_err;
/*0x0a*/ AppleEvent m_reply;
/*0x12*/ AESendMode m_sendMode;         // 0x71 = kAECanSwitchLayer | kAEAlwaysInteract | kAENoReply (ctor)
};                                      // 0x16
#pragma pack(pop)

OSErr FinderCloseWindow(AliasHandle folder);
OSErr FinderOpenSelection(AliasHandle item);
OSErr FinderRestart(void);

// =============================================================================================
// AppEvents.cpp (0x1000cd30-0x1000cfc3): the required Apple events and the SFile I/O-error hook.
// =============================================================================================

// Transition vectors 0x1001b0a0 ('odoc'), 0x1001b0a8 ('oapp'), 0x1001b098 ('quit'),
// 0x1001b090 ('pdoc').
pascal OSErr HandleOpenDocuments(const AppleEvent *theAppleEvent, AppleEvent *reply, SInt32 handlerRefcon);
pascal OSErr HandleOpenApplication(const AppleEvent *theAppleEvent, AppleEvent *reply, SInt32 handlerRefcon);
pascal OSErr HandleQuitApplication(const AppleEvent *theAppleEvent, AppleEvent *reply, SInt32 handlerRefcon);
pascal OSErr HandlePrintDocuments(const AppleEvent *theAppleEvent, AppleEvent *reply, SInt32 handlerRefcon);
void InstallAppleEventHandlers(void);
// Transition vector 0x1001b0b0 (an SFILEERRORPROC).
BOOL IoErrorCallback(LPCSTR filename, DWORD errorcode, DWORD retrycount);
// Nonzero when no CD read error is pending; else zero, after an alert unless silent.
BOOL CheckIoError(Boolean silent);
void InstallIoErrorHandler(void);

// =============================================================================================
// StarInstallerPage.cpp (0x1000cfc4-0x1000e777): the installer window and its pages.
// =============================================================================================

// Transition vector 0x1001b0c0 (a FONTLOADPROC): the whole MPQ member in an SMemAlloc block.
void *FontFileLoadCallback(const char *filename, UInt32 *size);
// Transition vector 0x1001b0b8 (a FONTFREEPROC).
void FontFileFreeCallback(void *data);
void PageDetectInstallState(void);
void InstallerWindowCreate(void);
// where: global coordinates of a mouseDown in the window.
void InstallerWindowClick(Point where);
void InstallerWindowKey(char key);
// event NULL: redraw only.
void InstallerWindowUpdate(const EventRecord *event);
void InstallerWindowIdle(void);
void InstallerWindowDestroy(void);

// =============================================================================================
// Font.cpp (0x1000e778-0x1000f48f): the StarCraft .fnt text renderer.
// =============================================================================================
FontHeader *FontLoad(const char *filename, FONTLOADPROC loadProc);
void FontFree(FontHeader *font, FONTFREEPROC freeProc);
UInt32 TextGetCharWidth(UInt8 ch);
void TextSetSurface(UInt8 *bits, SInt16 pitch, SInt16 height);
void TextSetFont(FontHeader *font);
void TextSetColor(UInt8 code);
// Draws text at (x, y) inside the clip rect; returns what did not fit, or NULL.
const char *TextDrawInRect(SInt32 x, SInt32 y, const char *text);

// =============================================================================================
// DlgUtil.cpp (0x1000f490-0x10010a23): Appearance-aware alerts, dialog items, the movable-modal
// dialog loop.
// =============================================================================================

// 'text' control data; -50 (paramErr) for a NULL control. The two have identical bodies.
OSErr SetEditTextControlText(ControlHandle control, ConstStr255Param text, Boolean draw);
OSErr SetEditTextSelection(ControlHandle control, SInt16 selStart, SInt16 selEnd);
OSErr SetStaticTextControlText(ControlHandle control, ConstStr255Param text, Boolean draw);
void GetDialogItemString(DialogPtr theDialog, DialogItemIndex itemNo, Str255 text);
void DisableDialogItem(DialogPtr theDialog, DialogItemIndex itemNo);
SInt16 GetDialogItemValue(DialogPtr theDialog, DialogItemIndex itemNo);
void SetDialogItemValue(DialogPtr theDialog, DialogItemIndex itemNo, SInt16 value);
Boolean IsAppearancePresent(void);
// StandardAlert with Appearance, else FPMessageBox. Returns 1 (OK), 2 (Cancel) or -1.
SInt32 ShowAlert(ConstStr255Param title, ConstStr255Param message, SInt16 alertType, Boolean showCancel);
void ModalBeginMenus(DialogPtr theDialog, ModalMenuState *menus);
void ModalEndMenus(DialogPtr theDialog, ModalMenuState *menus);
void RunMovableModalDialog(DialogPtr theDialog, ModalMenuState *menus, ModalFilterUPP filter,
                           DialogItemIndex *itemHit);

// =============================================================================================
// Globals used by more than one unit.
// =============================================================================================

// Defined in StarInstaller.cpp. Also read by StarInstallerFiles.cpp (GetSourceFileSize,
// CopySourceFile): the mounted disc's path prefix for CD files.
// 1.00 Mac: 10020164
extern char g_SourcePath[260];
// Defined in StarInstaller.cpp, which also reads it (ModalEventFilter, RunMainLoop) and writes it
// (RunInstall, DoMenuCommand). Also written by ProgressDialog.cpp (RunProgressDialog, on a fatal I/O error),
// AppEvents.cpp (HandleQuitApplication) and StarInstallerPage.cpp (PageGoto 'Quit').
// 1.00 Mac: 10020268
extern Boolean g_Quit;

// Defined in Font.cpp. Also filled by StarInstallerPage.cpp (InstallerWindowCreate): six
// 8-entry palette remap tables selected by colour codes 2..7.
// 1.00 Mac: 10020398
extern UInt8 g_TextColorTables[6][8];
// Defined in Font.cpp. Also read by StarInstallerPage.cpp (PageGetFontHeight).
// 1.00 Mac: 100203e0
extern UInt8 g_TextFontHeight;
