// DiabInst IScript.h (ours): the install script interpreter (IScript.cpp) and the parsed forms of
// its block commands. Attested: the unit name and the structs TFName and TRValue (RTTI
// ".?AUTFName@@", ".?AUTRValue@@"). Every other name is ours. Offsets are the 1.00 INSTALL.EXE
// layouts.
#pragma once
#include "DiabInst.h"
#include "Undo.h"
#include "Script.h"
#include "UserDlg.h"

// String and dialog ids the interpreter uses (INSTALL.EXE resources).
#define IDS_INST_FAILED          804    // "Installation failed." (the default Fail caption)
#define IDS_INST_SAVE_UNDO       805    // "Unable to save uninstall data file. ..."
#define IDS_INST_NO_UNDO         806    // "No uninstall data file specified. ..."
#define IDS_INST_ERROR           900    // "Error"
#define IDS_INST_NO_BROWSER      906    // "Unable to view the requested web pages, ... %s"
#define IDS_INST_ARCHIVES_KEY    1109   // "SOFTWARE\Blizzard Entertainment\Archives"
#define IDS_INST_ARCHIVES_VALUE  1110   // "DiabloInstall"
#define IDS_INST_DIABLO_DIR      1111   // "C:\diablo"
#define IDS_INST_DEFAULT_DIR     1200   // "C:\Program Files\Diablo II"
#define IDD_DIRWARN_WINDOWS      1319   // installing into the Windows directory
#define IDD_DIRWARN_NOTEMPTY     1320   // the directory already contains files
#define IDD_DIRWARN_DIABLO       1321   // installing into the Diablo directory
#define IDD_DIRWARN_READONLY     1322   // the directory is not writeable

// File modifiers: FileBlock's own (block) and each file's (inside parentheses). The bits are the
// flags of the CFileUndo record the file becomes.
enum {
    FILE_PERSISTENT   = 0x0001,     // "persistent"
    FILE_ARCHIVED     = 0x0002,     // "archived"
    FILE_CREATED      = 0x0004,     // "created": recorded for the uninstaller, not copied
    FILE_LINK         = 0x0008,     // "link"
    FILE_CREATEMPQ    = 0x0010,     // "creatempq": the destination is an archive (block only)
    FILE_INMPQ        = 0x0020,     // set on the files of a creatempq block
    FILE_ENCRYPTKEY   = 0x0040,     // "encryptkey <string>": the file's data is the string, encrypted
    FILE_ENCRYPTFILE  = 0x0080,     // "encryptfile <password>"
    FILE_SYSTEM       = 0x0100,     // "system"
    FILE_KILLONREBOOT = 0x0400,     // "killonreboot"
    FILE_MPQRAW       = 0x0800,     // "mpqraw"
    FILE_VOLUME       = 0x4000,     // "volume <disk>"
    FILE_BLOCKMASK    = 0x7fef,     // what a block passes on to its files
};

// RegBlock modifiers, the flags of the CRegKeyUndo records.
enum {
    REG_PERSISTENT = 0x1,           // "persistent"
    REG_CREATED    = 0x2,           // "created": recorded even when the key exists
    REG_KILLSUB    = 0x4,           // "killsub"
};

// ControlFlag codes, the CCtrlUndo record's code.
enum {
    CTRL_NOP         = 0,           // "nop"
    CTRL_CANCELOFF   = 1,           // "canceloff"
    CTRL_CRITICAL    = 2,           // "critical"
    CTRL_NONCRITICAL = 3,           // "noncritical"
};

// One file of a FileBlock. Attested name (RTTI).
struct TFName {                     // 0x14 bytes
/*0x00*/ TSLink<TFName> m_link;
/*0x08*/ LPSTR m_pszName;
/*0x0c*/ LPSTR m_pszArg;            // the encryptkey/encryptfile/volume argument
/*0x10*/ DWORD m_dwFlags;

    void Init();
    void Free();
};

// FileBlock src = dest [modifiers] { files }. Name attested by the RTTI of the StarCraft beta installer.
struct TFBlock {                 // 0x20 bytes
/*0x00*/ TSLink<TFBlock> m_link;
/*0x08*/ LPSTR m_pszSrc;
/*0x0c*/ LPSTR m_pszDest;
/*0x10*/ DWORD m_dwFlags;
/*0x14*/ TSList<TFName> m_files;

    void Init();
    void Free();
};

// Link path = target args; Name attested by the RTTI of the StarCraft beta installer.
struct TLink {                  // 0x14 bytes
/*0x00*/ TSLink<TLink> m_link;
/*0x08*/ LPSTR m_pszPath;
/*0x0c*/ LPSTR m_pszTarget;
/*0x10*/ LPSTR m_pszArgs;

    void Init();
    void Free();
};

// MoveFile from to; and DeleteFile from; (m_pszTo 0).
struct TMoveInfo {                  // 0x10 bytes
/*0x00*/ TSLink<TMoveInfo> m_link;
/*0x08*/ LPSTR m_pszFrom;
/*0x0c*/ LPSTR m_pszTo;

    void Init();
    void Free();
};

// One value of a RegBlock. Attested name (RTTI).
struct TRValue {                    // 0x18 bytes
/*0x00*/ TSLink<TRValue> m_link;
/*0x08*/ LPSTR m_pszName;
/*0x0c*/ DWORD m_dwType;            // REG_SZ, REG_BINARY, REG_DWORD or REG_MULTI_SZ
/*0x10*/ DWORD m_dwSize;            // set for binary values only
/*0x14*/ void *m_pData;

    void Init();
    void Free();
};

// RegBlock root key [modifiers] { values }. Name attested by the RTTI of the StarCraft beta installer.
struct TRBlock {                  // 0x20 bytes
/*0x00*/ TSLink<TRBlock> m_link;
/*0x08*/ HKEY m_hRoot;
/*0x0c*/ LPSTR m_pszKey;
/*0x10*/ DWORD m_dwFlags;
/*0x14*/ TSList<TRValue> m_values;

    void Init();
    void Free();
};

// An open registry key that is closed when it goes out of scope.
struct TRegKey {
    HKEY m_hKey;

    TRegKey() : m_hKey(NULL) {}
    ~TRegKey();
    void Close() {
        if (m_hKey) {
            RegCloseKey(m_hKey);
            m_hKey = NULL;
        }
    }
};

// Frees a parsed command: Storm's argument check, the strings, the object.
template <class T>
inline void DeleteItem(T *item) {
    VALIDATEBEGIN;
    VALIDATE(item);
    VALIDATEENDVOID;
    item->Free();
    SafeFree(item);
}

// The install script. vtable 0043f49c = { scalar deleting dtor 00405ff0, CloseAll 004060e0,
// ParseToken 00407e60 }. The class name is ours.
class IScript : public CScript {    // 0x134 bytes
public:
/*0x114*/ LPSTR m_pszUninstallFile; // UninstallFile's argument
/*0x118*/ LPSTR m_psz118;           // freed with it; nothing in 0x405f90-0x408c30 sets it
/*0x11c*/ CUndo m_undo;             // every change the script makes, in order

    IScript(LPCSTR filename);                                                   // 00405f90
    ~IScript();                                                                 // 00406020 (00405ff0 deleting)
    void FreeStrings();                                                         // 00406080
    void CloseAll();                                                            // 004060e0
    void ParseString();                                                         // 00406100

    void ParseDword();                                                          // 00406180
    void ParseFileModifier(LPCSTR word, DWORD *flags, LPSTR *arg);              // 00406200
    void SetFName(TFName *fname, LPCSTR name, DWORD flags, LPSTR arg);          // 00406380
    void ParseFName(TFName *fname, DWORD flags, LPSTR arg);                     // 004063c0
    void ParseBlockModifier(LPCSTR word, DWORD *flags);                         // 00406480
    BOOL ParseFileBlock();                                                      // 004065a0
    void ParseLink();                                                           // 004067b0
    void ParseMoveFile();                                                       // 004068e0
    void ParseDeleteFile();                                                     // 00406940
    void ParseControlFlag();                                                    // 004069a0
    void ParseRegMultiString(TRValue *value);                                   // 00406aa0
    void ParseRegString(TRValue *value);                                        // 00406ae0
    void ParseRegDword(TRValue *value);                                         // 00406b30
    void ParseRegBinary(TRValue *value);                                        // 00406b90
    void ParseRegModifier(LPCSTR word, DWORD *flags);                           // 00406c10
    void ParseRegBlock();                                                       // 00406ca0
    BOOL PromptDirectory();                                                     // 00406fe0
    BOOL PromptCDKey();                                                         // 004075d0
    BOOL PromptDirectX();                                                       // 00407790
    BOOL PromptMessage(UINT type);                                              // 00407830
    BOOL ParsePrompt();                                                         // 00407990
    BOOL ParseUninstallFile();                                                  // 00407b10
    BOOL DoInstallDirectX();                                                    // 00407b80
    BOOL ParseInstall();                                                        // 00407ba0
    BOOL ParseExec();                                                           // 00407c00
    BOOL ParseRegSet();                                                         // 00407c50
    BOOL ParseBrowse();                                                         // 00407d20
    BOOL ParseFail();                                                           // 00407db0
    BOOL ParseToken(int token, LPSTR text);                                     // 00407e60
    void RecordDirs(LPSTR path);                                                // 00408070
    void RecordRegKeys(HKEY root, LPSTR key, DWORD flags);                      // 00408160
    void ProcessFileBlock(TFBlock *block);                                   // 00408240
    void ProcessRegBlock(TRBlock *block);                                     // 00408430
    void ProcessLink(TLink *link);                                          // 00408510
    void ProcessMoveFile(TMoveInfo *move);                                      // 004085f0
    void AddControl(DWORD code);                                                // 004086d0
    BOOL Install();                                                             // 00408750
    BOOL UndoAll();                                                             // 004087d0
};
