// stpl.h - ours, not Blizzard's header: the part of Storm's intrusive list templates (STPL) that the
// Mac Mopaq-API (MPQAPI.cpp) uses, in the shape the Mac 1.00 installer's instances have. It is the
// Windows copy (tools/DiabInst/Mopaq2000/sapi.h) without <windows.h>, with these Mac differences:
// - TSLinkedNode has no class allocator: nodes come from SMemAlloc (NewNode) and go back through the
//   global operator delete, which the Mac installer imports from Storm (__dl__FPv).
// - TSList's constructor stores the link offset before the terminator (0x10014870).
// - UnlinkAll finds each node's link through TSGetLink, an out-of-line function that returns the
//   node itself (0x10014a44).
// - NewNode tags the allocation with the type's name; the Mac build passes typeid(T).name() (the
//   Metrowerks type_info records at 0x1001f8e8-0x1001f91f), which the bare PowerPC compile here
//   cannot use, so the name comes from TSTypeName<T> (specialised next to each node type).
// - TSITERATE_BEGIN/TSITERATE_END: the list walk the Mac code expands in VerifyArchive,
//   remove_file_from_list and write_list_file. unsure: the original macro is not recovered; these
//   reproduce its expansion (a delete marker, the raw next pointer, the terminator test).
//
// A list is a link offset and a terminator link. A link holds the previous link and the next node.
// The terminator's next pointer holds the bitwise complement of the terminator's address, so a next
// value that is not positive means "end of list". Every list here has its link at offset 0 of the
// node, so existing nodes are used as links directly.
//
// Metrowerks emits the out-of-line template members and the implicit constructors and destructors
// at the end of MPQAPI.cpp's object (0x10014870-0x10014b23); each is marked below with its address.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <new>

#include "../compat/MacStorm.h"

// The allocation tag NewNode passes to SMemAlloc (Mac: typeid(T).name()).
template <class T>
struct TSTypeName;

template <class T>
class TSLink {
public:
    TSLink *m_prevlink;
    T *m_next;

    // 1.00 Mac: 100149e8 (inlined into _LISTFILEENTRY's implicit constructor)
    TSLink() : m_prevlink(0), m_next(0) {}
    // 1.00 Mac: 10014a48 (TSLink<_LISTFILEENTRY>, called with the not-deleting flag -1)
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

    // 1.00 Mac: 100149f8 (TSLink<_ARCHIVE>), 10014ad8 (TSLink<_LISTFILEENTRY>)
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
struct TSLinkedNode {
    TSLink<T> m_link;

    // Inlined into ~_ARCHIVE, the deleting ~_LISTFILEENTRY (0x100148a0) and the Clear loops: the
    // body's Unlink, then the link member's destructor.
    ~TSLinkedNode() { m_link.Unlink(); }

    T *Next() const { return m_link.Next(); }
};

// The link of a node: the node itself, whatever the offset.
// 1.00 Mac: 10014a44 (_LISTFILEENTRY)
template <class T>
TSLink<T> *TSGetLink(T *node, intptr_t linkoffset) {
    (void)linkoffset;
    return (TSLink<T> *)node;
}

template <class T>
class TSList {
public:
    intptr_t m_linkoffset;
    TSLink<T> m_terminator;

    // Inlined into _ARCHIVE's implicit constructor (0x10014870) for the file list.
    TSList() {
        m_linkoffset = 0;
        m_terminator.m_prevlink = &m_terminator;
        m_terminator.m_next = (T *)~(uintptr_t)&m_terminator;
    }
    // Inlined into ~_ARCHIVE (UnlinkAll, then the terminator's own Unlink).
    ~TSList() { UnlinkAll(); }

    T *Head() { return m_terminator.Next(); }
    bool IsEmpty() { return !Head(); }

    TSLink<T> *Link(T *ptr) { return ptr ? (TSLink<T> *)ptr : &m_terminator; }

    // Location 1 links the node after `existing` (the head when it is 0), location 2 before it (the
    // tail when it is 0).
    // 1.00 Mac: 10014910 (_LISTFILEENTRY; inlined for _ARCHIVE in MPQCreateArchive)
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

    // Inlined at every use. A failed allocation is linked too: Link(0) is the terminator.
    T *NewNode(int location = 0, size_t extrabytes = 0, unsigned flags = 0) {
        void *mem = SMemAlloc((uint32_t)(sizeof(T) + extrabytes), TSTypeName<T>::name, -2, flags | SMEM_FLAG_ZEROMEMORY);
        T *node = mem ? ::new (mem) T : 0;
        if (location)
            LinkNode(node, location, 0);
        return node;
    }

    // Inlined into ~_ARCHIVE and remove_list_file.
    void Clear() {
        while (T *ptr = Head())
            delete ptr;
    }

    // Inlined into ~_ARCHIVE.
    void UnlinkAll() {
        while (T *ptr = Head())
            TSGetLink(ptr, m_linkoffset)->Unlink();
    }
};

// The list walk. The body may end the walk with TSITERATE_DELETE_AND_STOP, which deletes the current
// node; a positive marker would delete it and go on. Without a marker the walk follows the raw next
// pointer until it is not positive (the terminator).
#define TSITERATE_BEGIN(type, list, curr)                         \
    {                                                             \
        intptr_t curr##_delete = 0;                               \
        for (type *curr = (list).Head(); (intptr_t)curr > 0;) {

// unsure: the Mac code subtracts the node size from the marker (remove_file_from_list: -0x10c).
#define TSITERATE_DELETE_AND_STOP(type, curr) (curr##_delete -= (intptr_t)sizeof(type))

#define TSITERATE_END(type, curr)                                 \
            if (curr##_delete) {                                  \
                type *curr##_next = curr->Next();                 \
                delete curr;                                      \
                curr = (curr##_delete > 0) ? curr##_next : 0;     \
                curr##_delete = 0;                                \
            }                                                     \
            else                                                  \
                curr = curr->m_link.m_next;                       \
        }                                                         \
    }
