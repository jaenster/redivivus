// stpl.h (ours, not original): the parts of Storm's list and array templates (storm\h\stpl.h, which
// BNUpdate's filelist.cpp names in its allocation tags with lines 2601, 2616 and 2617) that the 2003
// patcher's own units use, in the shape the 2003 binaries have them. The real header is not in the
// binaries.
//
// A list is a link offset and a terminator link. A link holds the previous link and the next node.
// The terminator's next pointer holds the bitwise complement of the terminator's address, so a next
// value that is not positive means "end of list". The link offset is where a node's link sits
// inside the node: 0 for every node list of the patcher except FILENAME's two lists (4 and 0xc).
//
// Allocation tags as in the binaries: list nodes are allocated with the node type's name, line -2
// and zero-fill (flag 8); TSGrowableArray frees and reallocates with the element type's name and
// line -2. The 2003 build passes MSVC raw names (".?AUMOVENODE@@", ".D" for char); here they are
// GCC's. Storm only uses the tag for its allocation statistics.
//
// Mopaq2003/mpqstpl.h has the same list shape for the Mopaq-API's objects. It is not included here
// because it pulls in Mopaq2003/mpqimports.h, whose SStrChrR is __stdcall where compat/storm.h
// declares the 2003 __fastcall one.
//
// The out-of-line instances in BNUpdate that a writer checks this against: TSList<T>::TSList
// 0x403fa0, ~TSList 0x422f40 (folded with the Mopaq-API's), TSLink<T>::NextLink 0x410bb0 and
// Unlink 0x417040 (folded with Storm's), TSList<T>::NewNode 0x401d60 0x403de0 0x403ec0 0x403fc0
// 0x404a60 0x4084a0, TSGrowableArray<char> 0x424450 (dtor), 0x424760 (ctor), 0x41c290
// (ReallocData, Storm's copy); Prepatch 0x401340, 0x402170, 0x402180.
#pragma once
#include <new>
#include <stddef.h>
#include <stdint.h>
#include <typeinfo>
#include "compat/storm.h"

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

template <class T>
struct TSGetExplicitLink {
    static intptr_t Offset(intptr_t linkoffset) { return linkoffset; }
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

// A list whose link offset is set at run time; INITIAL is the "not set" value the constructor
// stores. BNUpdate's FILENAME lists are TSExplicitList<FILENAME, 0xDDDDDDDD> (RTTI
// ".?AV?$TSExplicitList@UFILENAME@@$0?CCCCCCCD@@@").
template <class T, intptr_t INITIAL>
class TSExplicitList : public TSList<T, TSGetExplicitLink<T> > {
public:
    TSExplicitList() { this->m_linkoffset = INITIAL; }

    // Re-initialises an empty list for a link offset. 2003 BNUpdate: 0x404a00 (folded with Storm's).
    void SetLinkOffset(intptr_t linkoffset) {
        if (linkoffset == this->m_linkoffset)
            return;
        this->UnlinkAll();
        this->InitializeTerminator();
        this->m_linkoffset = linkoffset;
    }
};

// An array that grows in chunks. A chunk of 0 picks one from the count (the largest power of two
// not above it) until the count reaches 0x100 bytes of elements; from then on that element count is
// the chunk. 2003 BNUpdate: TSGrowableArray<char> 0x424760 (ctor), 0x424450 (dtor), 0x41c290
// (ReallocData); TSGrowableArray<FILENAMELIST> SetCount 0x404dd0, Reserve 0x404f00, destructor
// 0x404950.
template <class T>
class TSGrowableArray {
public:
    unsigned m_maxalloc;
    unsigned m_count;
    T *m_data;
    unsigned m_chunk;

    TSGrowableArray() : m_maxalloc(0), m_count(0), m_data(0), m_chunk(0) {}
    ~TSGrowableArray() {
        for (unsigned i = 0; i < m_count; ++i)
            m_data[i].~T();
        if (m_data)
            SMemFree(m_data, typeid(T).name(), -2, 0);
    }

    // Tries to resize in place (SMemReAlloc flag 0x10: do not move), else allocates, copies the
    // elements that fit and frees the old block. 2003 Prepatch: 0x402180 (a COMDAT of
    // prepatch.cpp); BNUpdate uses Storm's copy 0x41c290. BNUpdate's FILENAME slot array has its own
    // (filelist.h).
    void ReallocData(unsigned count) {
        T *old = m_data;
        m_maxalloc = count;
        m_data = (T *)SMemReAlloc(old, count * (unsigned)sizeof(T), typeid(T).name(), -2, 0x10);
        if (!m_data) {
            m_data = (T *)SMemAlloc(count * (unsigned)sizeof(T), typeid(T).name(), -2, 0);
            if (old) {
                unsigned copy = (count < m_count) ? count : m_count;
                for (unsigned i = 0; i < copy; ++i) {
                    T *slot = m_data + i;
                    if (slot)
                        ::new (slot) T(old[i]);
                }
                SMemFree(old, typeid(T).name(), -2, 0);
            }
        }
    }

    // The count rounded up to the chunk; the first count at or above the limit fixes the chunk.
    unsigned RoundCount(unsigned count) {
        const unsigned limit = (0x100 / (unsigned)sizeof(T)) ? 0x100 / (unsigned)sizeof(T) : 1;
        unsigned chunk = m_chunk;
        if (!chunk) {
            if (count < limit) {
                chunk = count;
                for (unsigned bits = (count - 1) & count; bits; bits = (bits - 1) & bits)
                    chunk = bits;
                if (!chunk)
                    chunk = 1;
            }
            else {
                m_chunk = limit;
                chunk = limit;
            }
        }
        if (count % chunk)
            count = count + chunk - count % chunk;
        return count;
    }

    // Room for `count` more elements, rounded to the chunk when `round` is set. 2003 BNUpdate:
    // 0x404f00 (FILENAMELIST).
    void Reserve(unsigned count, int round) {
        count += m_count;
        if (count > m_maxalloc) {
            if (round)
                count = RoundCount(count);
            ReallocData(count);
        }
    }

    // New elements are default-constructed, removed ones destroyed. 2003 BNUpdate: 0x404dd0
    // (FILENAMELIST).
    void SetCount(unsigned count) {
        if (count > m_count) {
            Reserve(count - m_count, 1);
            for (unsigned i = m_count; i < count; ++i) {
                T *slot = m_data + i;
                if (slot)
                    ::new (slot) T;
            }
        }
        else {
            for (unsigned i = count; i < m_count; ++i)
                m_data[i].~T();
        }
        m_count = count;
    }

    // Appends `count` elements copied from source: the inline growth the Prepatch command buffer
    // expands (Prepatch 0x401690, 0x401d80).
    void Add(unsigned count, const T *source) {
        Reserve(count, 1);
        for (unsigned i = 0; i < count; ++i) {
            T *slot = m_data + m_count + i;
            if (slot)
                *slot = source[i];
        }
        m_count += count;
    }

    // One element: the inline growth both BNUpdate log buffers expand (BNUpdate 0x4244e0).
    void Add(const T &value) {
        Add(1, &value);
    }

    void Clear() {
        if (m_data)
            SMemFree(m_data, typeid(T).name(), -2, 0);
        m_maxalloc = 0;
        m_count = 0;
        m_data = 0;
    }
};
