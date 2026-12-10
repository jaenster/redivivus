// layout32.h (test only, included by pkware.cpp before the tree's implode.cpp): the DCL implode
// work structure in its 32-bit layout on a 64-bit host.
//
// Why: the tree's implode.cpp is generated from the 32-bit Game.exe and keeps that build's field
// offsets as constants (FindRep's 0x27cb, the 0xd834 in SortBuffer, the 0x1fcb clear count: the
// offset of work_buff, 0x27cc, and of phash_to_index_end). With 8-byte pointers the three pointer
// fields at 0x9b0-0x9bb grow by 12 bytes, every later field moves, and implode emits wrong matches
// (its output no longer explodes to its input; native_test pkware and explode.ts show it). Here
// those three fields are 4-byte handles into a small table, so every offset is the 32-bit one
// (checked below), and the code reads and calls them as before.
//
// On a 32-bit host (the i686 wine driver) the tree's own definition is used.
#pragma once
#include <stddef.h>
#include <stdint.h>

#if UINTPTR_MAX > 0xffffffffu
// The handle table: an implode call stores three pointers; 1024 slots outlive any call.
inline void *&Ptr32Slot(uint32_t slot) {
    static void *table[1024];
    return table[slot & 1023];
}
inline uint32_t Ptr32Register(void *p) {
    static uint32_t next;
    uint32_t slot = next++ & 1023;
    Ptr32Slot(slot) = p;
    return slot;
}

template <class T>
struct Ptr32 {
    uint32_t slot;
    Ptr32 &operator=(T value) {
        slot = Ptr32Register((void *)value);
        return *this;
    }
    operator T() const {
        return (T)Ptr32Slot(slot);
    }
};

#define D2_DEFINED_TCmpStruct
struct TCmpStruct {
    /* 0x0000 */ uint32_t distance;
    /* 0x0004 */ uint32_t out_bytes;
    /* 0x0008 */ uint32_t out_bits;
    /* 0x000C */ uint32_t dsize_bits;
    /* 0x0010 */ uint32_t dsize_mask;
    /* 0x0014 */ uint32_t ctype;
    /* 0x0018 */ uint32_t dsize_bytes;
    /* 0x001C */ uint8_t dist_bits[64];
    /* 0x005C */ uint8_t dist_codes[64];
    /* 0x009C */ uint8_t nChBits[774];
    /* 0x03A2 */ uint16_t nChCodes[774];
    /* 0x09AE */ uint16_t offs09AE;
    /* 0x09B0 */ Ptr32<void *> param;
    /* 0x09B4 */ Ptr32<uint32_t (*)(void *, uint32_t *, void *)> read_buf;
    /* 0x09B8 */ Ptr32<void (*)(void *, uint32_t *, void *)> write_buf;
    /* 0x09BC */ uint16_t offs09BC[516];
    /* 0x0DC4 */ uint32_t offs0DC4;
    /* 0x0DC8 */ uint16_t phash_to_index[2304];
    /* 0x1FC8 */ uint16_t phash_to_index_end;
    /* 0x1FCA */ uint8_t out_buff[2050];
    /* 0x27CC */ uint8_t work_buff[8708];
    /* 0x49D0 */ uint16_t phash_offs[8708];
};
static_assert(offsetof(TCmpStruct, param) == 0x9b0 && offsetof(TCmpStruct, offs09BC) == 0x9bc &&
                  offsetof(TCmpStruct, phash_to_index_end) == 0x1fc8 && offsetof(TCmpStruct, work_buff) == 0x27cc &&
                  offsetof(TCmpStruct, phash_offs) == 0x49d0 && sizeof(TCmpStruct) == 0x8dd8,
              "the 32-bit TCmpStruct layout");
#endif
