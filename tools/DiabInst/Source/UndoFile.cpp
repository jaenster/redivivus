// DiabInst UndoFile.cpp (D:\D2\Tools\DiabInst\Source\UndoFile.cpp): the undo list, the undo file
// reader (the uninstaller links it) and the undo file writer (the installer links it).
// ReadUndoRecord's allocations pass lines 29-53, which puts it first in the unit although the
// uninstaller has it last; that fits a static function emitted after the external ones. The
// installer's IsUndoFile comes after WriteUndoFile for the same reason.
#include <string.h>
#include "Undo.h"

static const char s_szUndoSignature[] = "Diablo II Uninstall Data File\x1a"; // 1.00 DIIUnin: 004112b0 1.00 INSTALL: 0043f730

static BOOL IsUndoFile(LPCSTR filename);





// Reads one record into a new object. At the end of the file *item is 0 and the result TRUE.
// Bug kept: a failed allocation leaves a null object whose Read is called.
// 1.00 DIIUnin: 004035a0
static BOOL ReadUndoRecord(CUndoItem **item, HANDLE file) {
    DWORD type = 0;
    CUndoItem *record;

    *item = NULL;
    if (!ReadDword(file, &type))
        return GetLastError() == ERROR_HANDLE_EOF;
    switch (type) {
    case UNDO_FILE:
        record = NEW CFileUndo;
        break;

    case UNDO_DIR:
        record = NEW CDirUndo;
        break;

    case UNDO_LINK:
        record = NEW CLinkUndo;
        break;

    case UNDO_MOVE:
        record = NEW CMoveUndo;
        break;

    case UNDO_CTRL:
        record = NEW CCtrlUndo;
        break;

    case UNDO_REGKEY:
        record = NEW CRegKeyUndo;
        break;

    case UNDO_REGVALUE:
        record = NEW CRegValueUndo;
        break;

    default:
        return FALSE;
    }
    *item = record;
    return record->Read(file);
}

// The records' common destructor; their scalar deleting destructor is 00411c50.
// 1.00 INSTALL: 00413510 1.00 DIIUnin: 004030b0
CUndoItem::~CUndoItem() {
}

// 1.00 INSTALL: 00413520 1.00 DIIUnin: 004030c0
CUndo::CUndo() {
}

// The lists are freed undo list first; their own destructors then run redo list first. The
// installer's copy has an exception frame (the global CUndo's atexit destructor reaches it).
// 1.00 INSTALL: 00413550 1.00 DIIUnin: 004030f0
CUndo::~CUndo() {
    FreeList(m_undo);
    FreeList(m_redo);
}

// 1.00 DIIUnin: 004031e0
void CUndo::Clear() {
    FreeList(m_undo);
    FreeList(m_redo);
}

// Adds a record to the undo list: at the head for linktype 1, at the tail for any other
// non-zero linktype, and in no list at all for 0. Adding drops the redo list.
// 1.00 DIIUnin: 00403200
void CUndo::Add(CUndoItem *item, int linktype) {
    FreeList(m_redo);
    UNDO *node = m_undo.NewNode();
    if (linktype)
        m_undo.LinkNode(node, linktype);
    node->m_pItem = item;
}

// Queues a record on the redo list, the mirror of Add: adding drops the undo list. The install
// script queues every change this way. 1.00 INSTALL: 00413660
void CUndo::AddRedo(CUndoItem *item, int linktype) {
    FreeList(m_undo);
    UNDO *node = m_redo.NewNode();
    if (linktype)
        m_redo.LinkNode(node, linktype);
    node->m_pItem = item;
}

// Undoes the newest record and moves it to the head of the redo list.
// 1.00 INSTALL: 00413690 1.00 DIIUnin: 00403300
int CUndo::UndoNext() {
    UNDO *node = m_undo.Head();
    if (!node)
        return UNDONEXT_EMPTY;
    node->m_link.Unlink();
    m_redo.LinkNode(node, 1);
    return node->m_pItem->Undo() ? UNDONEXT_OK : UNDONEXT_FAILED;
}

// Applies the next queued record and moves it to the head of the undo list.
// 1.00 INSTALL: 00413750
int CUndo::RedoNext() {
    UNDO *node = m_redo.Head();
    if (!node)
        return UNDONEXT_EMPTY;
    node->m_link.Unlink();
    m_undo.LinkNode(node, 1);
    return node->m_pItem->Apply() ? UNDONEXT_OK : UNDONEXT_FAILED;
}

// Writes the undo list oldest first, so that the reader, which links each record at the head,
// undoes the newest first. Stops at the first record that fails. 1.00 INSTALL: 00413810
BOOL CUndo::WriteRecords(HANDLE file) {
    for (UNDO *node = m_undo.Tail(); node; node = node->m_link.Prev()) {
        if (!node->m_pItem->Write(file))
            return FALSE;
    }
    return TRUE;
}

// The space the queued records need, in bytes. 1.00 INSTALL: 00413850
DWORD CUndo::GetSpace() {
    DWORD total = 0;
    for (UNDO *node = m_redo.Head(); node; node = node->m_link.Next())
        total += node->m_pItem->GetSpace();
    return total;
}

// Totals the queued records' space per drive and checks it against the free space.
// 1.00 INSTALL: 00413880
BOOL CUndo::CheckSpace(BOOL prompt) {
    ClearDriveNeeds();
    for (UNDO *node = m_redo.Head(); node; node = node->m_link.Next()) {
        if (!node->m_pItem->AddSpace(prompt))
            return FALSE;
    }
    return CheckDriveSpace(prompt);
}

// 1.00 INSTALL: 004138d0 1.00 DIIUnin: 004033c0
void CUndo::FreeList(TSList<UNDO> &list) {
    while (UNDO *node = list.Head()) {
        delete node->m_pItem;
        list.DeleteNode(node);
    }
}

// Reads an undo file into `undo`: the signature, then records up to the end of the file. Each
// record goes to the head of the list, so the newest is undone first. The result is CloseHandle's.
// 1.00 DIIUnin: 004034a0
BOOL LoadUndoFile(LPCSTR filename, CUndo *undo) {
    char header[0x1000];
    DWORD read;
    CUndoItem *item;

    HANDLE file = CreateFileA(filename, GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_ARCHIVE, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return FALSE;
    read = 0;
    if (!ReadFile(file, header, sizeof(s_szUndoSignature), &read, NULL)) {
        CloseHandle(file);
        return FALSE;
    }
    if (memcmp(header, s_szUndoSignature, sizeof(s_szUndoSignature))) {
        CloseHandle(file);
        return FALSE;
    }

    undo->Clear();
    for (;;) {
        if (!ReadUndoRecord(&item, file)) {
            undo->Clear();
            CloseHandle(file);
            return FALSE;
        }
        if (!item)
            break;
        undo->Add(item, 1);
    }
    return CloseHandle(file);
}

// Bug kept: the append position is tested as a success flag (a position of 0 fails, a failed
// SetFilePointer, 0xffffffff, passes).
// Writes the undo list to `filename`. An existing undo file is appended to; anything else there
// is replaced by a new file with the signature. The result is CloseHandle's. 1.00 INSTALL: 00413a00
BOOL WriteUndoFile(CUndo *undo, LPCSTR filename) {
    char header[0x1000];
    DWORD written;
    HANDLE file;
    BOOL ok;

    if (!filename)
        return FALSE;
    if (FileExists(filename, "", 0) && IsUndoFile(filename)) {
        file = CreateFileA(filename, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_ARCHIVE, NULL);
        if (file == INVALID_HANDLE_VALUE)
            return FALSE;
        ok = SetFilePointer(file, 0, NULL, FILE_END);
    }
    else {
        file = CreateFileA(filename, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_ARCHIVE, NULL);
        if (file == INVALID_HANDLE_VALUE)
            return FALSE;
        memcpy(header, s_szUndoSignature, sizeof(s_szUndoSignature));
        written = 0;
        ok = WriteFile(file, header, sizeof(s_szUndoSignature), &written, NULL);
    }
    if (!ok) {
        CloseHandle(file);
        return FALSE;
    }
    if (!undo->WriteRecords(file)) {
        CloseHandle(file);
        return FALSE;
    }
    return CloseHandle(file);
}

// A file that starts with the signature. 1.00 INSTALL: 00413b10
static BOOL IsUndoFile(LPCSTR filename) {
    char header[0x1000];
    DWORD read;

    HANDLE file = CreateFileA(filename, GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_ARCHIVE, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return FALSE;
    read = 0;
    if (!ReadFile(file, header, sizeof(s_szUndoSignature), &read, NULL)) {
        CloseHandle(file);
        return FALSE;
    }
    if (memcmp(header, s_szUndoSignature, sizeof(s_szUndoSignature))) {
        CloseHandle(file);
        return FALSE;
    }
    CloseHandle(file);
    return TRUE;
}
