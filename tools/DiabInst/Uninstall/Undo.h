// DiabInst Undo.h (ours): the undo records and the undo list.
//
// The installer writes one record per change it makes; the uninstaller reads them back and undoes
// them, newest first. Each record class lives in the unit the installer's __FILE__ strings name
// (CtrlUndo.cpp, DiskUndo.cpp, LinkUndo.cpp, MoveUndo.cpp, regundo.cpp); the list is UndoFile.cpp.
// Attested names: CUndo and its node CUndo::UNDO (RTTI ".?AUUNDO@CUndo@@"). The rest are ours.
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

// CFileUndo flags: set when the installer did not create the file, so undo keeps it.
#define FILEUNDO_KEEP_20   0x020
#define FILEUNDO_KEEP_100  0x100

// CRegKeyUndo flags.
#define REGKEYUNDO_KEEP    0x001   // the key existed before: undo leaves it
#define REGKEYUNDO_TREE    0x004   // undo deletes the whole tree, not just an empty key

// The base of every record: vtable slots 0-4 are the scalar destructor, Undo, Apply, Write and
// Read. In the uninstaller Apply, the installer's forward action, is a stub that returns FALSE.
class CUndoItem {
public:
    virtual ~CUndoItem() {}
    virtual BOOL Undo() = 0;
    virtual BOOL Apply() = 0;
    virtual BOOL Write(HANDLE file) = 0;
    virtual BOOL Read(HANDLE file) = 0;
};

class CCtrlUndo : public CUndoItem {                // 8 bytes
public:
    DWORD m_dwCode;

    CCtrlUndo();
    ~CCtrlUndo();
    BOOL Undo();
    BOOL DoApply();
    BOOL Apply() { return DoApply(); }
    BOOL Write(HANDLE file);
    BOOL Read(HANDLE file);
};

class CFileUndo : public CUndoItem {                // 0x18 bytes
public:
    LPSTR m_psz04;
    LPSTR m_pszPath;                                // the file the installer wrote
    LPSTR m_psz0C;
    DWORD m_dwFlags;
    LPSTR m_psz14;

    CFileUndo();
    ~CFileUndo();
    BOOL Undo();
    BOOL DoApply();
    BOOL Apply() { return DoApply(); }
    BOOL Write(HANDLE file);
    BOOL Read(HANDLE file);
};

class CDirUndo : public CUndoItem {                 // 8 bytes
public:
    LPSTR m_pszPath;                                // the directory the installer created

    CDirUndo();
    ~CDirUndo();
    BOOL Undo();
    BOOL DoApply();
    BOOL Apply() { return DoApply(); }
    BOOL Write(HANDLE file);
    BOOL Read(HANDLE file);
};

class CLinkUndo : public CUndoItem {                // 0x10 bytes
public:
    LPSTR m_pszPath;                                // the shortcut the installer created
    LPSTR m_psz08;
    LPSTR m_psz0C;

    CLinkUndo();
    ~CLinkUndo();
    BOOL Undo();
    BOOL DoApply();
    BOOL Apply() { return DoApply(); }
    BOOL Write(HANDLE file);
    BOOL Read(HANDLE file);
};

class CMoveUndo : public CUndoItem {                // 0xc bytes
public:
    LPSTR m_pszFrom;                                // where the file was
    LPSTR m_pszTo;                                  // where the installer moved it

    CMoveUndo();
    ~CMoveUndo();
    BOOL Undo();
    BOOL DoApply();
    BOOL Apply() { return DoApply(); }
    BOOL Write(HANDLE file);
    BOOL Read(HANDLE file);
};

class CRegKeyUndo : public CUndoItem {              // 0x10 bytes
public:
    HKEY m_hRoot;
    LPSTR m_pszKey;
    DWORD m_dwFlags;

    CRegKeyUndo();
    ~CRegKeyUndo();
    BOOL Undo();
    BOOL DoApply();
    BOOL Apply() { return DoApply(); }
    BOOL Write(HANDLE file);
    BOOL Read(HANDLE file);
};

class CRegValueUndo : public CUndoItem {            // 0x1c bytes
public:
    HKEY m_hRoot;
    LPSTR m_pszKey;
    LPSTR m_pszValue;
    DWORD m_dwType;
    DWORD m_dwDataSize;
    LPBYTE m_pData;

    CRegValueUndo();
    ~CRegValueUndo();
    BOOL Undo();
    BOOL DoApply();
    BOOL Apply() { return DoApply(); }
    BOOL Write(HANDLE file);
    BOOL Read(HANDLE file);
};

// UndoNext's result.
enum {
    UNDONEXT_EMPTY  = 0,
    UNDONEXT_FAILED = 1,
    UNDONEXT_OK     = 2,
};

class CUndo {
public:
    struct UNDO {
        TSLink<UNDO> m_link;
        CUndoItem *m_pItem;
    };

    TSList<UNDO> m_pending;                         // still to undo, newest first
    TSList<UNDO> m_done;                            // undone, most recent first

    CUndo();
    ~CUndo();
    void Clear();
    void Add(CUndoItem *item, int linktype);
    int UndoNext();
    void FreeList(TSList<UNDO> &list) {
        while (UNDO *node = list.Head()) {
            delete node->m_pItem;
            list.DeleteNode(node);
        }
    }
};

BOOL LoadUndoFile(LPCSTR filename, CUndo *undo);
