// Storm's sapi.h, as far as the Mopaq-API in the 1.00 INSTALL.EXE uses it: the intrusive list
// templates and the allocator the header puts behind new and delete. Only lines 713 (the free in
// delete) and 717 (the allocation in new) are attested: the 1.00 code passes "G:\drive3\dev\h\sapi.h"
// and those lines to SMemFree and SMemAlloc. The rest of the original header is not in the binary.
//
// A list is a link offset and a terminator link. A link holds the previous link and the next node.
// The terminator's own next pointer holds the bitwise complement of the terminator's address, so a
// next value that is not positive means "end of list". Every list here has its link at offset 0 of
// the node (TSGetLink), so the link offset is 0 and existing nodes are used as links directly.
//
// The 1.00 header replaces the global new and delete inline in every unit that includes it. The
// rebuild gives the two operators to the classes that use them instead (CSMemObject), so the
// installer's own global delete (Error.cpp) and this one can be linked into one program. The
// allocation tags, sizes and null checks are the same.
#pragma once
#include <windows.h>
#include <new>
#include <stdint.h>
#include <typeinfo>
#include "mpqimports.h"

// SMemAlloc's flag that zero-fills the block (NewNode passes it).
#define SMEM_FLAG_ZEROMEMORY 0x00000008

struct CSMemObject {
    static void operator delete(void *ptr);
    static void *operator new(size_t bytes);
};

template <class T>
class TSLink {
public:
    TSLink *m_prevlink;
    T *m_next;

    TSLink() : m_prevlink(0), m_next(0) {}
    ~TSLink() { Unlink(); }

    // The next node, or 0 at the terminator.
    T *Next() const { return ((intptr_t)m_next > 0) ? m_next : 0; }

    // The link of the next node: the terminator when m_next holds its complement, otherwise the
    // node plus the link offset. A negative offset is taken from this link's distance to its own
    // node, read through the previous link.
    TSLink *NextLink(intptr_t linkoffset = -1) {
        if ((intptr_t)m_next < 0)
            return (TSLink *)~(uintptr_t)m_next;
        if (linkoffset < 0)
            linkoffset = (intptr_t)this - (intptr_t)m_prevlink->m_next;
        return (TSLink *)((intptr_t)m_next + linkoffset);
    }

    // 1.00 INSTALL: 0041c8fc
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
struct TSLinkedNode : CSMemObject {
    TSLink<T> m_link;

    ~TSLinkedNode() { m_link.Unlink(); }

    T *Next() const { return m_link.Next(); }
};

template <class T>
class TSList {
public:
    intptr_t m_linkoffset;
    TSLink<T> m_terminator;

    // 1.00 INSTALL: 0041c928
    TSList() {
        m_terminator.m_prevlink = &m_terminator;
        m_linkoffset = 0;
        m_terminator.m_next = (T *)~(uintptr_t)&m_terminator;
    }
    // 1.00 INSTALL: 0041c93e (UnlinkAll inlined)
    ~TSList() { UnlinkAll(); }

    T *Head() { return m_terminator.Next(); }
    bool IsEmpty() { return !Head(); }

    TSLink<T> *Link(T *ptr) { return ptr ? (TSLink<T> *)ptr : &m_terminator; }

    // Location 1 links the node after `existing` (the head when it is 0), location 2 before it (the
    // tail when it is 0).
    // 1.00 INSTALL: 0041c805
    void LinkNode(T *ptr, int location, T *existing) {
        TSLink<T> *link = (TSLink<T> *)ptr;
        if (link->m_prevlink)
            link->Unlink();
        TSLink<T> *existinglink = Link(existing);
        switch (location) {
        case 1:
            link->m_prevlink = existinglink;
            link->m_next = existinglink->m_next;
            existinglink->NextLink(m_linkoffset)->m_prevlink = link;
            existinglink->m_next = ptr;
            break;
        case 2:
            link->m_prevlink = existinglink->m_prevlink;
            link->m_next = existinglink->m_prevlink->m_next;
            existinglink->m_prevlink->m_next = ptr;
            existinglink->m_prevlink = link;
            break;
        }
    }

    // 1.00 INSTALL: 0041c7b3 (_LISTFILEENTRY), 0041c86b (_ARCHIVE)
    T *NewNode(int location = 0, size_t extrabytes = 0, unsigned flags = 0) {
        void *mem = SMemAlloc((unsigned)(sizeof(T) + extrabytes), typeid(T).name(), -2, flags | SMEM_FLAG_ZEROMEMORY);
        T *node = mem ? ::new (mem) T : 0;
        if (location)
            LinkNode(node, location, 0);
        return node;
    }

    // Deletes the node and returns the one after it.
    // 1.00 INSTALL: 0041c790
    T *DeleteNode(T *ptr) {
        T *next = ptr->Next();
        delete ptr;
        return next;
    }

    // 1.00 INSTALL: 0041c773
    void Clear() {
        while (T *ptr = Head())
            delete ptr;
    }

    // 1.00 INSTALL: 0041c93e
    void UnlinkAll() {
        while (T *ptr = Head())
            ((TSLink<T> *)ptr)->Unlink();
    }
};





















































































































































































































































































































































































































































































































































































inline void CSMemObject::operator delete(void *ptr) {
    if (ptr)
        SMemFree(ptr, __FILE__, __LINE__, 0);
}

inline void *CSMemObject::operator new(size_t bytes) {
    return SMemAlloc((unsigned)bytes, __FILE__, __LINE__, 0);
}
