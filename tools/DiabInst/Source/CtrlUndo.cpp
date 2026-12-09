// DiabInst CtrlUndo.cpp: the control record (type 0x100), a code the installer writes for itself.
// Undoing it does nothing. The installer's copy has the unit's __FILE__ (INSTALL.EXE 0x411b36).
#include "Undo.h"

// 1.00 DIIUnin: 004025c0
CCtrlUndo::CCtrlUndo() {
    m_dwCode = 0;
}

// 1.00 DIIUnin: 00402600 (the scalar deleting destructor is 004025d0)
CCtrlUndo::~CCtrlUndo() {
}

// The switch has no work in any case. 1.00 DIIUnin: 00402610
BOOL CCtrlUndo::Undo() {
    switch (m_dwCode) {
    case 0:
        break;
    case 1:
        break;
    case 2:
        break;
    case 3:
        break;
    }
    return TRUE;
}

// Every record's Apply comes down to this one function in the 1.00 link. 1.00 DIIUnin: 00402640
BOOL CCtrlUndo::DoApply() {
    return FALSE;
}

// 1.00 DIIUnin: 00402650
BOOL CCtrlUndo::Write(HANDLE file) {
    if (!WriteDword(file, UNDO_CTRL) || !WriteDword(file, m_dwCode))
        return FALSE;
    return TRUE;
}

// 1.00 DIIUnin: 00402690
BOOL CCtrlUndo::Read(HANDLE file) {
    return ReadDword(file, &m_dwCode);
}
