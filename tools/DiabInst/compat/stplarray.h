// Ours, not original: the part of Storm's growable array template (STPL TSGrowableArray) that
// LOGFILE.CPP uses, as INSTALL.EXE instantiates it for char. It is library code; the members follow
// the layout the binary shows. Allocations pass typeid(T).name() and line -2, as Storm's templates do.
//   0x00 allocated elements, 0x04 used elements, 0x08 data, 0x0c growth chunk (0 = automatic).
#pragma once
#include <typeinfo>
#include "storm.h"


// SMemReAlloc's flag that fails instead of moving the block.
#define SMEM_FLAG_NOMOVE 0x00000010

template <class T>
class TSGrowableArray {
public:
    unsigned m_alloc;
    unsigned m_count;
    T *m_data;
    unsigned m_chunk;

    // 1.00 INSTALL: 00419690 (folded with Storm's other zeroing constructors)
    TSGrowableArray() {
        m_alloc = 0;
        m_count = 0;
        m_data = 0;
        m_chunk = 0;
    }

    // 1.00 INSTALL: 00419360
    ~TSGrowableArray() {
        if (m_data)
            SMemFree(m_data, typeid(T).name(), -2, 0);
    }

    // Frees the data; the chunk stays.
    void Clear() {
        if (m_data)
            SMemFree(m_data, typeid(T).name(), -2, 0);
        m_alloc = 0;
        m_count = 0;
        m_data = 0;
    }

    void SetChunk(unsigned chunk) {
        m_chunk = chunk;
    }

    // Grows in place when Storm can, else copies into a new block. 1.00 INSTALL: 004196a0
    void ReallocData(unsigned count) {
        T *olddata = m_data;
        m_alloc = count;
        m_data = (T *)SMemReAlloc(olddata, count * sizeof(T), typeid(T).name(), -2, SMEM_FLAG_NOMOVE);
        if (!m_data) {
            m_data = (T *)SMemAlloc(count * sizeof(T), typeid(T).name(), -2, 0);
            if (olddata) {
                if (count >= m_count)
                    count = m_count;
                for (unsigned index = 0; index < count; index++) {
                    T *element = &m_data[index];
                    if (element)
                        *element = olddata[index];
                }
                SMemFree(olddata, typeid(T).name(), -2, 0);
            }
        }
    }

    // Appends one element; an automatic chunk is the largest power of two in the new count, at
    // most 256 (and then fixed at 256).
    void Add(const T &value) {
        unsigned newcount = m_count + 1;
        if (newcount > m_alloc) {
            unsigned chunk = m_chunk;
            if (!chunk) {
                if (newcount >= 0x100) {
                    m_chunk = 0x100;
                    chunk = 0x100;
                } else {
                    chunk = newcount;
                    for (unsigned rest = (newcount - 1) & newcount; rest; rest = (chunk - 1) & chunk)
                        chunk = rest;
                    if (chunk < 1)
                        chunk = 1;
                }
            }
            if (newcount % chunk)
                newcount += chunk - newcount % chunk;
            ReallocData(newcount);
        }
        T *element = &m_data[m_count];
        if (element)
            *element = value;
        m_count++;
    }

    T *Ptr() {
        return m_data;
    }

    unsigned Count() const {
        return m_count;
    }
};
