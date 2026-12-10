// DiabInst UndoFile.cpp (D:\D2\Tools\DiabInst\Source\UndoFile.cpp): the undo list and the undo
// file reader. ReadUndoRecord's allocations pass lines 29-53, which puts it first in the unit
// although the binary has it last; that fits a static function emitted after the external ones.
#include <string.h>
#include "Undo.h"

static const char s_szUndoSignature[] = "Diablo II Uninstall Data File\x1a"; // 1.00 DIIUnin: 004112b0









// Reads one record into a new object. At the end of the file *item is 0 and the result TRUE.
// Blizzard's bug, kept: a failed allocation leaves a null object whose Read is called.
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

// The records' common destructor, out of line as in the installer.
// 1.00 DIIUnin: 004030b0
CUndoItem::~CUndoItem() {
}

// 1.00 DIIUnin: 004030c0
CUndo::CUndo() {
}

// The lists are freed pending first; their own destructors then run done first.
// 1.00 DIIUnin: 004030f0
CUndo::~CUndo() {
    FreeList(m_pending);
    FreeList(m_done);
}

// 1.00 DIIUnin: 004031e0
void CUndo::Clear() {
    FreeList(m_pending);
    FreeList(m_done);
}

// Adds a record to the pending list: at the head for linktype 1, at the tail for any other
// non-zero linktype, and in no list at all for 0. Adding drops the undone records.
// 1.00 DIIUnin: 00403200
void CUndo::Add(CUndoItem *item, int linktype) {
    FreeList(m_done);
    UNDO *node = m_pending.NewNode();
    if (linktype)
        m_pending.LinkNode(node, linktype);
    node->m_pItem = item;
}

// Undoes the newest pending record and moves it to the head of the done list.
// 1.00 DIIUnin: 00403300
int CUndo::UndoNext() {
    UNDO *node = m_pending.Head();
    if (!node)
        return UNDONEXT_EMPTY;
    node->m_link.Unlink();
    m_done.LinkNode(node, 1);
    return node->m_pItem->Undo() ? UNDONEXT_OK : UNDONEXT_FAILED;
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
