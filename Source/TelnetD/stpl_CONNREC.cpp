// TelnetD: the Storm list members TSList<CONNREC> instantiates, and the reader/writer lock that
// guards that list. Library code, from Storm's d:\d2\3rdparty\storm\h\stpl.h; the debug DLL
// carries an out-of-line copy of each, in telnetd.cpp's (6feb2100-6feb29fc) and TND_IO.CPP's
// (6feb4730-6feb4c95) COMDAT runs. They are written here because the tree's stpl.h declares
// these members without the generic bodies (it carries the 1.14d instantiations only).
//
// Reconstructed from the LoD 1.07 beta TelnetD.dll (2001-04-14, debug build); not part of the
// 1.14d byte match and not linked into Game.exe.

#include "Source/TelnetD/TND_IO.h"

// The link of ptr, or the list's terminator for null. TSGetLink<CONNREC> finds the link at
// offset 0 (6feb25d0).
// 1.07 beta TelnetD: 6feb2460
template<> TSLink<CONNREC> * TSList<CONNREC, TSGetLink<CONNREC>>::Link(CONNREC * ptr) {
    if (!ptr) {
        return &this->m_terminator;
    }
    return &ptr->m_link;
}

// Links ptr after pExisting (1) or before it (2); a null pExisting is the terminator, so 1 links
// at the head and 2 at the tail.
// 1.07 beta TelnetD: 6feb48a0
template<> void TSList<CONNREC, TSGetLink<CONNREC>>::LinkNode(CONNREC * ptr, uint32_t nLinkType, CONNREC * pExisting) {
    TSLink<CONNREC> * pLink = this->Link(ptr);
    if (pLink->m_prevlink) {
        pLink->Unlink();
    }
    TSLink<CONNREC> * pExistingLink = pExisting ? this->Link(pExisting) : &this->m_terminator;
    switch (nLinkType) {
        case 1:
            pLink->m_prevlink = pExistingLink;
            pLink->m_next = pExistingLink->m_next;
            *(TSLink<CONNREC> **)D2_StormNextLink(pExistingLink, this->m_linkoffset) = pLink;
            pExistingLink->m_next = (intptr_t)ptr;
            break;
        case 2: {
            TSLink<CONNREC> * pPrev = pExistingLink->m_prevlink;
            pLink->m_prevlink = pPrev;
            pLink->m_next = pPrev->m_next;
            pPrev->m_next = (intptr_t)ptr;
            pExistingLink->m_prevlink = pLink;
            break;
        }
        default:
            // The 1.07 debug stpl.h stops here: SErrPrepareAppFatal("d:\d2\3rdparty\storm\h\stpl.h",
            // 1036) then SErrDisplayAppFatal("Invalid case: %s=%u", "linktype", nLinkType) (Stormd
            // ordinals 564 and 561). The tree's 1.14d Storm has neither; TelnetD only links with 2.
            break;
    }
}

// The element after ptr, or null at the end.
// 1.07 beta TelnetD: 6feb24d0
template<> CONNREC * TSList<CONNREC, TSGetLink<CONNREC>>::Next(CONNREC * ptr) {
    intptr_t nNext = this->Link(ptr)->m_next;
    return nNext <= 0 ? nullptr : (CONNREC *)nNext;
}

// The element after ptr, or the complemented terminator at the end: callers test for > 0.
// 1.07 beta TelnetD: 6feb2210
template<> CONNREC * TSList<CONNREC, TSGetLink<CONNREC>>::RawNext(CONNREC * ptr) {
    return (CONNREC *)this->Link(ptr)->m_next;
}

// 1.07 beta TelnetD: 6feb49f0
template<> void TSList<CONNREC, TSGetLink<CONNREC>>::UnlinkNode(CONNREC * ptr) {
    this->Link(ptr)->Unlink();
}

// Unlinks the head until the list is empty.
// 1.07 beta TelnetD: 6feb4af0
template<> void TSList<CONNREC, TSGetLink<CONNREC>>::UnlinkAll() {
    CONNREC * pNode;
    while ((pNode = TelnetD::TSList_Head(this)) != nullptr) {
        this->UnlinkNode(pNode);
    }
}

// Destroys ptr and frees it under its type's name, returning the element after it.
// 1.07 beta TelnetD: 6feb2100
template<> CONNREC * TSList<CONNREC, TSGetLink<CONNREC>>::DeleteNode(CONNREC * ptr) {
    CONNREC * pNext = this->Next(ptr);
    ptr->~CONNREC();
    // typeid(CONNREC)'s decorated name and line -2, as the binary passes them (6feb2180 reads
    // the name out of the type descriptor at 6fec9538).
    Storm::Source::SMem::SMemFree(ptr, (char *)".?AUCONNREC@@", -2, 0);
    return pNext;
}

namespace TelnetD {

// The first element, or null.
// 1.07 beta TelnetD: 6feb21c0
CONNREC * TSList_Head(TSList<CONNREC, TSGetLink<CONNREC>> * pList) {
    intptr_t nNext = pList->m_terminator.m_next;
    return nNext <= 0 ? nullptr : (CONNREC *)nNext;
}

// 1.07 beta TelnetD: 6feb4ba0
void __fastcall TND_RWLockInit(TND_RWLOCK * pLock) {
    pLock->hWriterEvent = CreateEventA(nullptr, FALSE, TRUE, nullptr);
    pLock->hReaderEvent = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    pLock->nReaders = -1;
}

// 1.07 beta TelnetD: 6feb4c40
void __fastcall TND_RWLockDestroy(TND_RWLOCK * pLock) {
    CloseHandle(pLock->hReaderEvent);
    CloseHandle(pLock->hWriterEvent);
}

// A writer takes the writer event. The first reader takes it for the group and opens the reader
// event; the others wait on that.
// 1.07 beta TelnetD: 6feb2890
void __fastcall TND_RWLockEnter(TND_RWLOCK * pLock, BOOL bForWriting) {
    if (bForWriting) {
        WaitForSingleObject(pLock->hWriterEvent, INFINITE);
        return;
    }
    if (InterlockedIncrement(&pLock->nReaders) == 0) {
        WaitForSingleObject(pLock->hWriterEvent, INFINITE);
        SetEvent(pLock->hReaderEvent);
    } else {
        WaitForSingleObject(pLock->hReaderEvent, INFINITE);
    }
}

// The last reader out closes the reader event and hands the writer event back.
// 1.07 beta TelnetD: 6feb2970
void __fastcall TND_RWLockLeave(TND_RWLOCK * pLock, BOOL bForWriting) {
    if (bForWriting) {
        SetEvent(pLock->hWriterEvent);
        return;
    }
    if (InterlockedDecrement(&pLock->nReaders) < 0) {
        ResetEvent(pLock->hReaderEvent);
        SetEvent(pLock->hWriterEvent);
    }
}

} // namespace TelnetD
