// DiabInst Undo.h (ours): the undo records and the undo list.
//
// The install script turns each change it wants into a record and queues it on the redo list. The
// install worker applies the queued records one at a time (CUndo::RedoNext), which moves each to
// the undo list; the undo list is what goes into the undo file, oldest first. The uninstaller reads
// the file back and undoes the records, newest first. A failed install undoes them from memory.
//
// Each record class lives in the unit the installer's __FILE__ strings name (CtrlUndo.cpp,
// DiskUndo.cpp, LinkUndo.cpp, MoveUndo.cpp, regundo.cpp); the list is UndoFile.cpp. Attested names:
// CUndo and its node CUndo::UNDO (RTTI ".?AUUNDO@CUndo@@"). The rest are ours.
#pragma once
#include "DiabInst.h"
#include "stpl.h"

// The record type, the first dword of each record in the undo file.
enum {
    UNDO_FILE     = 0x001,
    UNDO_DIR      = 0x002,
    UNDO_LINK     = 0x003,
    UNDO_MOVE     = 0x004,
    UNDO_REGKEY   = 0x010,
    UNDO_REGVALUE = 0x020,
    UNDO_CTRL     = 0x100,
};

// The forward actions' error reports: string ids for FormatErrorMessage and the error dialog.
#define IDS_INTERNAL_ERROR     203  // "Setup encountered an internal error.  (CtrlFlag=%d)"
#define IDS_CANT_CREATE_DIR    400
#define IDS_CANT_CREATE_LINK   401
#define IDS_CANT_MOVE          403
#define IDS_CANT_DELETE        404
#define IDS_CANT_COPY          405
#define IDS_CANT_CREATE_KEY    406
#define IDS_CANT_CREATE_VALUE  407
#define IDD_INSTALL_ERROR      1309 // "Error"

// CCtrlUndo codes: what applying the record does.
#define CTRLUNDO_NOP        0   // nothing
#define CTRLUNDO_NOTIFY     1   // posts message 0x403 to the setup window (DisableProgressCancel)
#define CTRLUNDO_SET        2   // SetShowErrors(1)
#define CTRLUNDO_CLEAR      3   // SetShowErrors(0)

// CFileUndo flags, as the installer's code reads them.
#define FILEUNDO_NOLOG      0x0001  // not written to the undo file
#define FILEUNDO_FROMMPQ    0x0002  // the source is a file in the setup MPQs
#define FILEUNDO_SKIP       0x0004  // applying does nothing and needs no space
#define FILEUNDO_RESERVE    0x0010  // applying does nothing; needs 128 KB
#define FILEUNDO_INTOMPQ    0x0020  // the file is added to the MPQ archive m_pszArchive; not logged, not undone
#define FILEUNDO_DATA       0x0040  // the data is the string m_pszExtra, encrypted with a generated key
#define FILEUNDO_ENCRYPT    0x0080  // the data is encrypted with the key m_pszExtra
#define FILEUNDO_REPLACE    0x0100  // replaces a file that may be in use; undo keeps it
#define FILEUNDO_NOCANCEL   0x0200  // passed to the copy: it does not stop for a cancel
#define FILEUNDO_BOOTDELETE 0x0400  // after the copy, the file is deleted at the next boot
#define FILEUNDO_MPQPLAIN   0x0800  // MPQ add flags 0x1 instead of 0x30201
#define FILEUNDO_DISC       0x4000  // m_pszExtra names the disc as "<label>_<megabytes>"

// CRegKeyUndo flags.
#define REGKEYUNDO_KEEP     0x001   // the key existed before: undo leaves it
#define REGKEYUNDO_NOCREATE 0x002   // applying does not create the key
#define REGKEYUNDO_TREE     0x004   // undo deletes the whole tree, not just an empty key

// The base of every record. The vtable has seven slots: the scalar deleting destructor, Undo,
// Apply, Write, Read, GetSpace and AddSpace. In the uninstaller Apply, the forward action, is a stub
// that returns FALSE and the last two slots are not there.
class CUndoItem {
public:
    virtual ~CUndoItem();
    virtual BOOL Undo() = 0;
    virtual BOOL Apply() = 0;
    virtual BOOL Write(HANDLE file) = 0;
    virtual BOOL Read(HANDLE file) = 0;
    virtual DWORD GetSpace() = 0;                   // bytes the record needs on its drive
    virtual BOOL AddSpace(BOOL prompt) = 0;         // adds GetSpace to its drive's total
};

class CCtrlUndo : public CUndoItem {                // 8 bytes, vtable 0x43f650
public:
    DWORD m_dwCode;

    CCtrlUndo();
    ~CCtrlUndo();
    void SetCode(DWORD code);
    BOOL Undo();
    BOOL DoApply();
    BOOL Apply() { return DoApply(); }
    BOOL Write(HANDLE file);
    BOOL Read(HANDLE file);
    DWORD GetSpace();
    BOOL AddSpace(BOOL prompt);
};

class CFileUndo : public CUndoItem {                // 0x18 bytes, vtable 0x43f66c
public:
    LPSTR m_pszSource;                              // the file to copy
    LPSTR m_pszPath;                                // the file the installer writes
    LPSTR m_pszArchive;                             // the MPQ archive, for FILEUNDO_INTOMPQ
    DWORD m_dwFlags;
    LPSTR m_pszExtra;                               // the disc, the key or the data, by flag

    CFileUndo();
    ~CFileUndo();
    void Set(LPCSTR source, LPCSTR path, LPCSTR archive, DWORD flags, LPCSTR extra);
    BOOL Undo();
    BOOL DoApply();
    BOOL Apply() { return DoApply(); }
    BOOL Write(HANDLE file);
    BOOL Read(HANDLE file);
    DWORD GetSpace();
    BOOL AddSpace(BOOL prompt);
};

class CDirUndo : public CUndoItem {                 // 8 bytes, vtable 0x43f6a4
public:
    LPSTR m_pszPath;                                // the directory the installer creates

    CDirUndo();
    ~CDirUndo();
    void Set(LPCSTR path);
    BOOL Undo();
    BOOL DoApply();
    BOOL Apply() { return DoApply(); }
    BOOL Write(HANDLE file);
    BOOL Read(HANDLE file);
    DWORD GetSpace();
    BOOL AddSpace(BOOL prompt);
};

class CLinkUndo : public CUndoItem {                // 0x10 bytes, vtable 0x43f6c0
public:
    LPSTR m_pszPath;                                // the shortcut file the installer creates
    LPSTR m_pszTarget;                              // what it points at: a path or an http:// URL
    LPSTR m_pszArgs;                                // the command line arguments

    CLinkUndo();
    ~CLinkUndo();
    void Set(LPCSTR link, LPCSTR target, LPCSTR args);
    BOOL Undo();
    BOOL DoApply();
    BOOL Apply() { return DoApply(); }
    BOOL Write(HANDLE file);
    BOOL Read(HANDLE file);
    DWORD GetSpace();
    BOOL AddSpace(BOOL prompt);
};

class CMoveUndo : public CUndoItem {                // 0xc bytes, vtable 0x43f6dc
public:
    LPSTR m_pszFrom;                                // where the file was
    LPSTR m_pszTo;                                  // where the installer moves it; NULL deletes it

    CMoveUndo();
    ~CMoveUndo();
    void Set(LPCSTR from, LPCSTR to);
    BOOL Undo();
    BOOL DoApply();
    BOOL Apply() { return DoApply(); }
    BOOL Write(HANDLE file);
    BOOL Read(HANDLE file);
    DWORD GetSpace();
    BOOL AddSpace(BOOL prompt);
};

class CRegKeyUndo : public CUndoItem {              // 0x10 bytes, vtable 0x43f6f8
public:
    HKEY m_hRoot;
    LPSTR m_pszKey;
    DWORD m_dwFlags;

    CRegKeyUndo();
    ~CRegKeyUndo();
    void Set(HKEY root, LPCSTR subkey, DWORD flags);
    BOOL Undo();
    BOOL DoApply();
    BOOL Apply() { return DoApply(); }
    BOOL Write(HANDLE file);
    BOOL Read(HANDLE file);
    DWORD GetSpace();
    BOOL AddSpace(BOOL prompt);
};

class CRegValueUndo : public CUndoItem {            // 0x1c bytes, vtable 0x43f714
public:
    HKEY m_hRoot;
    LPSTR m_pszKey;
    LPSTR m_pszValue;
    DWORD m_dwType;
    DWORD m_dwDataSize;
    LPBYTE m_pData;

    CRegValueUndo();
    ~CRegValueUndo();
    void SetData(DWORD type, const void *data, DWORD size);
    void Set(HKEY root, LPCSTR subkey, LPCSTR value, DWORD type, const void *data, DWORD size);
    BOOL Undo();
    BOOL DoApply();
    BOOL Apply() { return DoApply(); }
    BOOL Write(HANDLE file);
    BOOL Read(HANDLE file);
    DWORD GetSpace();
    BOOL AddSpace(BOOL prompt);
};

// UndoNext's and RedoNext's result.
enum {
    UNDONEXT_EMPTY  = 0,
    UNDONEXT_FAILED = 1,
    UNDONEXT_OK     = 2,
};

class CUndo {                                       // 0x18 bytes
public:
    struct UNDO {
        TSLink<UNDO> m_link;
        CUndoItem *m_pItem;
    };

    TSList<UNDO> m_undo;                            // applied (or read back), newest first
    TSList<UNDO> m_redo;                            // queued, or undone

    CUndo();
    ~CUndo();
    void Clear();
    void Add(CUndoItem *item, int linktype);
    void AddRedo(CUndoItem *item, int linktype);
    int UndoNext();
    int RedoNext();
    BOOL WriteRecords(HANDLE file);
    DWORD GetSpace();
    BOOL CheckSpace(BOOL prompt);
    void FreeList(TSList<UNDO> &list);
};

BOOL LoadUndoFile(LPCSTR filename, CUndo *undo);
BOOL WriteUndoFile(CUndo *undo, LPCSTR filename);
