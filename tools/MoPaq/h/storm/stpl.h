// stpl.h (ours, not original): the parts of Storm's list templates (storm\h\stpl.h, which BNUpdate's
// filelist.cpp names in its allocation tags with lines 2601, 2616 and 2617) that the 2003 Mopaq-API
// uses, in the shape the 2003 binaries have them: TSLink and the plain TSList. The real header is not
// in the binaries. The patcher builds its explicit lists and growable arrays on these
// (tools/Battle.net/Patcher/common/stpl.h).
//
// A list is a link offset and a terminator link. A link holds the previous link and the next node.
// The terminator's next pointer holds the bitwise complement of the terminator's address, so a next
// value that is not positive means "end of list". The link offset is where a node's link sits
// inside the node: 0 for every plain list.
//
// Allocation tags as in the binaries: list nodes are allocated with the node type's name, line -2
// and zero-fill (flag 8). The 2003 build passes MSVC raw names (".?AUMOVENODE@@"); here they are
// GCC's. Storm only uses the tag for its allocation statistics.
//
// The out-of-line instances in BNUpdate that a writer checks this against: TSList<T>::TSList
// 0x403fa0, ~TSList 0x422f40 (folded with the Mopaq-API's), TSLink<T>::NextLink 0x410bb0 and
// Unlink 0x417040 (folded with Storm's), TSList<T>::NewNode 0x401d60 0x403de0 0x403ec0 0x403fc0
// 0x404a60 0x4084a0; Prepatch 0x401340, 0x402170, 0x402180.
#pragma once
#include <new>
#include <stddef.h>
#include <stdint.h>
#include <typeinfo>
#include "storm/storm.h"

// Link types for NewNode and LinkNode.
#define STPL_LINK_HEAD 1    // after the terminator: at the head
#define STPL_LINK_TAIL 2    // before the terminator: at the tail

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

    // The link of the next node. A negative link offset is taken from the previous link, whose next
    // pointer is this link's node. 2003 BNUpdate: 0x410bb0.
    TSLink *NextLink(intptr_t linkoffset = -1) const {
        if ((intptr_t)m_next <= 0)
            return (TSLink *)~(uintptr_t)m_next;
        if (linkoffset < 0)
            linkoffset = (intptr_t)this - (intptr_t)m_prevlink->m_next;
        return (TSLink *)((uintptr_t)m_next + linkoffset);
    }

    // 2003 BNUpdate: 0x417040.
    void Unlink() {
        if (m_prevlink) {
            NextLink()->m_prevlink = m_prevlink;
            m_prevlink->m_next = m_next;
            m_prevlink = 0;
            m_next = 0;
        }
    }
};

// Where a list finds a node's link. A plain list's nodes have the link first, at a link offset fixed
// at compile time as 0: the 2003 code of TSList adds nothing to the node address and never reads the
// list's offset field (~TSList 0x422f40, NewNode 0x401d60). An explicit list adds the offset it
// holds (TSExplicitList's Link 0x404b40: `mov eax,[ecx]; add eax,edx`).
template <class T>
struct TSGetLink {
    static intptr_t Offset(intptr_t) { return 0; }
};

template <class T, class GETLINK = TSGetLink<T> >
class TSList {
public:
    intptr_t m_linkoffset;
    TSLink<T> m_terminator;

    // 2003 BNUpdate: 0x403fa0.
    TSList() : m_linkoffset(0) { InitializeTerminator(); }
    // Unlinks the nodes without freeing them; the terminator's own destructor then unlinks it.
    // 2003 BNUpdate: 0x422f40.
    ~TSList() {
        UnlinkAll();
    }

    void InitializeTerminator() {
        m_terminator.m_prevlink = &m_terminator;
        m_terminator.m_next = (T *)~(uintptr_t)&m_terminator;
    }

    // A node's link; the terminator for no node (0x404b40: `test edx,edx; je; ... lea eax,[ecx+4]`).
    TSLink<T> *Link(const T *node) const {
        if (node)
            return (TSLink<T> *)((uintptr_t)node + GETLINK::Offset(m_linkoffset));
        return (TSLink<T> *)&m_terminator;
    }
    T *Head() const { return m_terminator.Next(); }
    T *Next(const T *node) const { return Link(node)->Next(); }
    bool IsEmpty() const { return !Head(); }

    void UnlinkAll() {
        while (T *node = Head())
            Link(node)->Unlink();
    }

    void LinkNode(T *node, int linktype) {
        TSLink<T> *link = Link(node);
        link->Unlink();
        if (linktype == STPL_LINK_HEAD) {
            link->m_prevlink = &m_terminator;
            link->m_next = m_terminator.m_next;
            m_terminator.NextLink(GETLINK::Offset(m_linkoffset))->m_prevlink = link;
            m_terminator.m_next = node;
        }
        else {
            TSLink<T> *tail = m_terminator.m_prevlink;
            link->m_prevlink = tail;
            link->m_next = tail->m_next;
            tail->m_next = node;
            m_terminator.m_prevlink = link;
        }
    }

    // A new zero-filled node, linked when linktype is not 0. The node types are plain structs, so
    // the 2003 code has no constructor call after the allocation.
    T *NewNode(int linktype, unsigned extrabytes, unsigned flags) {
        void *mem = SMemAlloc((unsigned)sizeof(T) + extrabytes, typeid(T).name(), -2, flags | SMEM_FLAG_ZEROMEMORY);
        T *node = mem ? ::new (mem) T : 0;
        if (node && linktype)
            LinkNode(node, linktype);
        return node;
    }

    // Unlinks and frees one node. The 2003 code inlines this (BNUpdate 0x401b80, 0x402b90).
    void DeleteNode(T *node) {
        Link(node)->Unlink();
        node->~T();
        SMemFree(node, typeid(T).name(), -2, 0);
    }

    void DeleteAll() {
        while (T *node = Head())
            DeleteNode(node);
    }
};
