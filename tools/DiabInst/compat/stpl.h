// Ours, not original: the part of Storm's intrusive list templates (STPL) the uninstaller uses, in
// the shape the 1.00 binary has. The installer adds NewNode with extra bytes and flags (0x404c40),
// DeleteAll and the undo writer's Tail/Prev (0x413810).
//
// A list is a link offset and a terminator link. A link holds the previous link and the next node.
// The terminator's own next pointer holds the bitwise complement of the terminator's address, so a
// next value that is not positive means "end of list". tools/MoPaq2024/compat/STPL.h is the 2024 shape
// and Source/Storm/H/stpl.h the 1.14d one; neither is this one, so the uninstaller has its own.
//
// Nodes come from SMemAlloc and go back to SMemFree, tagged with the node's type name and line -2,
// as Storm does. The 1.00 build passes the MSVC raw type name (".?AUUNDO@CUndo@@"); here it is the
// GCC name. Storm only uses the tag for its allocation tracking.
#pragma once
#include <new>
#include <stdint.h>
#include <typeinfo>
#include "storm.h"

template <class T>
class TSLink {
public:
    TSLink *m_prevlink;
    T *m_next;

    TSLink() : m_prevlink(0), m_next(0) {}
    ~TSLink() { Unlink(); }

    bool IsLinked() const { return m_prevlink != 0; }

    // The next node, or 0 at the terminator.
    T *Next() const { return ((intptr_t)m_next > 0) ? m_next : 0; }

    // The previous node, or 0 at the terminator: the previous link's own previous link holds it
    // as its next. Only for lists whose link sits at offset 0, as the undo list's does.
    T *Prev() const {
        T *prev = m_prevlink->m_prevlink->m_next;
        return ((intptr_t)prev > 0) ? prev : 0;
    }

    // The link of the next node. A negative offset is taken from the previous link.
    TSLink *NextLink(intptr_t linkoffset = -1) {
        if ((intptr_t)m_next <= 0)
            return (TSLink *)~(uintptr_t)m_next;
        if (linkoffset < 0)
            linkoffset = (intptr_t)this - (intptr_t)m_prevlink->m_next;
        return (TSLink *)((intptr_t)m_next + linkoffset);
    }

    void Unlink() {
        if (m_prevlink) {
            NextLink()->m_prevlink = m_prevlink;
            m_prevlink->m_next = m_next;
            m_prevlink = 0;
            m_next = 0;
        }
    }
};

template <class T>
class TSList {
public:
    intptr_t m_linkoffset;
    TSLink<T> m_terminator;

    TSList() {
        m_linkoffset = 0;
        m_terminator.m_prevlink = &m_terminator;
        m_terminator.m_next = (T *)~(uintptr_t)&m_terminator;
    }
    ~TSList() { UnlinkAll(); }

    TSLink<T> *Link(T *ptr) { return ptr ? (TSLink<T> *)((intptr_t)ptr + m_linkoffset) : &m_terminator; }

    T *Head() { return m_terminator.Next(); }
    T *Tail() { return m_terminator.Prev(); }

    // Linktype 1 links after `existing` (the head when it is 0); any other links before it (the
    // tail when it is 0).
    void LinkNode(T *ptr, int linktype, T *existing = 0) {
        TSLink<T> *link = Link(ptr);
        TSLink<T> *existinglink = Link(existing);
        link->Unlink();
        if (linktype == 1) {
            link->m_prevlink = existinglink;
            link->m_next = existinglink->m_next;
            existinglink->NextLink(m_linkoffset)->m_prevlink = link;
            existinglink->m_next = ptr;
        } else {
            link->m_prevlink = existinglink->m_prevlink;
            link->m_next = existinglink->m_prevlink->m_next;
            existinglink->m_prevlink->m_next = ptr;
            existinglink->m_prevlink = link;
        }
    }

    void UnlinkAll() {
        while (T *ptr = Head())
            Link(ptr)->Unlink();
    }

    T *NewNode() {
        void *mem = SMemAlloc(sizeof(T), typeid(T).name(), -2, SMEM_FLAG_ZEROMEMORY);
        return mem ? new (mem) T : 0;
    }

    // The installer's form (INSTALL.EXE 0x404c40 for the Procs.cpp list): room for `extrabytes`
    // after the node, the caller's SMemAlloc flags plus zero-fill, and the new node linked with
    // `linktype` against the terminator unless linktype is 0. A failed allocation is linked too:
    // Link(0) is the terminator.
    T *NewNode(int linktype, size_t extrabytes, unsigned flags) {
        void *mem = SMemAlloc((unsigned)(sizeof(T) + extrabytes), typeid(T).name(), -2, flags | SMEM_FLAG_ZEROMEMORY);
        T *ptr = mem ? new (mem) T : 0;
        if (linktype)
            LinkNode(ptr, linktype);
        return ptr;
    }

    void DeleteNode(T *ptr) {
        Link(ptr)->Unlink();
        ptr->~T();
        SMemFree(ptr, typeid(T).name(), -2, 0);
    }

    // Deletes every node, head first (INSTALL.EXE: inlined into the VScript item and screen
    // frees, 0x40bbd0 and 0x40c1c0).
    void DeleteAll() {
        while (T *ptr = Head())
            DeleteNode(ptr);
    }
};
