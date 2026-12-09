// Ours, not original: the 2024 Storm/OsClient/bc API the MoPaq tools were written against, mapped
// onto Redivivus's 1.14d Storm.
//
// Storm's STPL.H intrusive lists in their 2024 shape (TSLink, TSLinkedNode, TSGetLink, TSList,
// LIST_IS_TERM), written from the instantiations in mopaqd.exe (FILESPEC in mopaq.obj, ARCHIVE and
// LISTFILEENTRY in MPQAPI.obj, byte for byte the same code). The 1.14d Storm's Source/Storm/H/stpl.h
// is a different, older shape and is not used. List order decides the listfile and block order of
// written archives, so the link semantics follow the disassembly exactly:
//   - the terminator's m_next is its own address with the low bit set (InitializeTerminator);
//   - LIST_IS_TERM is "low bit set or NULL";
//   - LinkNode linktype 1 links after `existing` (NULL: at the head), 2 before it (NULL: at the tail);
//   - NewNode allocates through Storm's operator new(size, name, -2), zero-fills, constructs and,
//     when location is non-zero, links with LinkNode(node, location, NULL);
//   - DeleteNode returns Next (not RawNext); ~TSList unlinks without freeing; Clear deletes.
#pragma once
#include <stdint.h>
#include <string.h>
#include <new>
#include <typeinfo>

inline int LIST_IS_TERM(const void *ptr) {
    return ((uintptr_t)ptr & 1) || !ptr;
}

template <class T> class TSLink {
public:
    TSLink<T> *m_prevlink;
    T *m_next;

    TSLink() {
        m_prevlink = 0;
        m_next = 0;
    }
    ~TSLink() { Unlink(); }

    TSLink<T> *NextLink(int linkoffset) const {
        if (LIST_IS_TERM(m_next))
            return (TSLink<T> *)((uintptr_t)m_next & ~(uintptr_t)1);
        if (linkoffset < 0)
            linkoffset = (int)((const char *)this - (const char *)m_prevlink->m_next);
        return (TSLink<T> *)((char *)m_next + linkoffset);
    }
    T *Next() { return LIST_IS_TERM(m_next) ? 0 : m_next; }
    const T *Next() const { return LIST_IS_TERM(m_next) ? 0 : m_next; }
    T *RawNext() { return m_next; }
    bool IsLinked() const { return m_prevlink != 0; }
    void Unlink() {
        if (!m_prevlink)
            return;
        TSLink<T> *prevlink = m_prevlink;
        NextLink(-1)->m_prevlink = prevlink;
        m_prevlink->m_next = m_next;
        m_prevlink = 0;
        m_next = 0;
    }
};

template <class T> class TSLinkedNode {
public:
    TSLink<T> m_link;

    ~TSLinkedNode() { Unlink(); }
    T *Next() { return m_link.Next(); }
    T *RawNext() { return m_link.RawNext(); }
    void Unlink() { m_link.Unlink(); }
};

template <class T> struct TSGetLink {
    static TSLink<T> *Link(const TSLinkedNode<T> *node, int) { return (TSLink<T> *)&node->m_link; }
};

template <class T, class L = TSGetLink<T> > class TSList {
public:
    int m_linkoffset;
    TSLink<T> m_terminator;

    TSList() {
        m_linkoffset = 0;
        InitializeTerminator();
    }
    ~TSList() { UnlinkAll(); }

    void InitializeTerminator() {
        m_terminator.m_prevlink = &m_terminator;
        m_terminator.m_next = (T *)((uintptr_t)&m_terminator | 1);
    }
    TSLink<T> *Link(const T *ptr) const {
        return ptr ? L::Link(ptr, m_linkoffset) : (TSLink<T> *)&m_terminator;
    }
    T *Head() { return m_terminator.Next(); }
    int IsEmpty() const { return m_terminator.Next() == 0; }
    T *Next(const T *ptr) { return Link(ptr)->Next(); }
    T *RawNext(const T *ptr) { return Link(ptr)->m_next; }

    void LinkNode(T *ptr, unsigned long linktype, T *existingptr) {
        TSLink<T> *link = Link(ptr);
        if (link->m_prevlink)
            link->Unlink();
        TSLink<T> *existinglink = existingptr ? Link(existingptr) : &m_terminator;
        switch (linktype) {
        case 1:
            link->m_prevlink = existinglink;
            link->m_next = existinglink->m_next;
            existinglink->NextLink(m_linkoffset)->m_prevlink = link;
            existinglink->m_next = ptr;
            break;
        case 2: {
            TSLink<T> *prevlink = existinglink->m_prevlink;
            link->m_prevlink = prevlink;
            link->m_next = prevlink->m_next;
            prevlink->m_next = ptr;
            existinglink->m_prevlink = link;
            break;
        }
        default:
            SErrDisplayAppFatal("STPL.H", 1964, "Invalid case: %s=%u", "linktype", linktype);
            break;
        }
    }
    T *NewNode(unsigned long location) {
        void *mem = ::operator new(sizeof(T), typeid(T).name(), -2);
        memset(mem, 0, sizeof(T));
        T *ptr = new (mem) T;
        if (location)
            LinkNode(ptr, location, 0);
        return ptr;
    }
    void UnlinkNode(T *ptr) { Link(ptr)->Unlink(); }
    void UnlinkAll() {
        T *curr;
        while ((curr = Head()) != 0)
            UnlinkNode(curr);
    }
    T *DeleteNode(T *ptr) {
        T *next = Next(ptr);
        delete ptr;
        return next;
    }
    void Clear() {
        T *curr;
        while ((curr = Head()) != 0)
            delete curr;
    }
};
