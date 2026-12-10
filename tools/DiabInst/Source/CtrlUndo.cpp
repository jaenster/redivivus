// DiabInst CtrlUndo.cpp (D:\D2\Tools\DiabInst\Source\CtrlUndo.cpp): the control record (type
// 0x100), a code the installer writes for itself. Applying it acts on the code; undoing it does
// nothing.
#include "Undo.h"


// The scalar deleting destructor is 00411a40. 1.00 INSTALL: 00411a30 1.00 DIIUnin: 004025c0
CCtrlUndo::CCtrlUndo() {
    m_dwCode = 0;
}

// 1.00 INSTALL: 00411a70 1.00 DIIUnin: 00402600
CCtrlUndo::~CCtrlUndo() {
}

// 1.00 INSTALL: 00411a80
void CCtrlUndo::SetCode(DWORD code) {
    m_dwCode = code;
}

// The switch has no work in any case. 1.00 INSTALL: 00411a90 1.00 DIIUnin: 00402610
BOOL CCtrlUndo::Undo() {
    switch (m_dwCode) {
    case CTRLUNDO_NOP:
        break;
    case CTRLUNDO_NOTIFY:
        break;
    case CTRLUNDO_SET:
        break;
    case CTRLUNDO_CLEAR:
        break;
    }
    return TRUE;
}











































































// An unknown code reports string 203 ("internal error (CtrlFlag=%d)"). 1.00 INSTALL: 00411ac0
BOOL CCtrlUndo::DoApply() {
    char buffer[0x1000];

    switch (m_dwCode) {
    case CTRLUNDO_NOP:
        return TRUE;
    case CTRLUNDO_NOTIFY:
        DisableProgressCancel();
        return TRUE;
    case CTRLUNDO_SET:
        SetShowErrors(1);
        return TRUE;
    case CTRLUNDO_CLEAR:
        SetShowErrors(0);
        return TRUE;
    }
    FormatErrorMessage(__FILE__, __LINE__, GetLastError(), buffer, IDS_INTERNAL_ERROR, m_dwCode);
    return LogMessage(buffer, 0);
}

// 1.00 INSTALL: 00411b70 1.00 DIIUnin: 00402650
BOOL CCtrlUndo::Write(HANDLE file) {
    if (!WriteDword(file, UNDO_CTRL) || !WriteDword(file, m_dwCode))
        return FALSE;
    return TRUE;
}

// 1.00 INSTALL: 00411bb0 1.00 DIIUnin: 00402690
BOOL CCtrlUndo::Read(HANDLE file) {
    return ReadDword(file, &m_dwCode);
}

// A control record needs no disk space. Folded with CMoveUndo::GetSpace. 1.00 INSTALL: 00411bd0
DWORD CCtrlUndo::GetSpace() {
    return 0;
}

// Folded with CMoveUndo::AddSpace. 1.00 INSTALL: 00411be0
BOOL CCtrlUndo::AddSpace(BOOL) {
    return TRUE;
}
