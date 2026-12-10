// stpl.h (ours, not original): the rest of Storm's list and array templates (storm\h\stpl.h) that the
// 2003 patcher's own units use, in the shape the 2003 binaries have them: the explicit list and the
// growable array. TSLink and the plain TSList are the Mopaq-API's (tools/MoPaq/h/storm/stpl.h),
// which this header includes; the patcher's lists are the same templates. The real header is not in
// the binaries.
//
// TSGrowableArray frees and reallocates with the element type's name and line -2. The 2003 build
// passes MSVC raw names (".D" for char); here they are GCC's.
//
// The out-of-line instances in BNUpdate that a writer checks this against: TSGrowableArray<char>
// 0x424450 (dtor), 0x424760 (ctor), 0x41c290 (ReallocData, Storm's copy).
#pragma once
#include "compat/storm.h"
#include "storm/stpl.h"

template <class T>
struct TSGetExplicitLink {
    static intptr_t Offset(intptr_t linkoffset) { return linkoffset; }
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
