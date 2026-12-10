// filelist.h (ours): the file-name hash table of filelist.cpp. It is Storm's TSHashTable<FILENAME,
// HASHKEY_STRI> from stpl.h, instantiated in filelist.cpp; the class and member names here are ours,
// FILENAME and TSExplicitList<FILENAME,...> are attested by RTTI. hdfiles.lst and revert.lst fill one
// table each (process.cpp, g_hdFiles and g_revertFiles): key = member name, value = target path.
//
// The 2003 layout, which the methods' asm addresses fields by:
//   FILENAME (0x1c):       hash 0x00, slot link 0x04, full-list link 0x0c, key 0x14, value 0x18
//   FILENAMETABLE (0x28):  vtable 0x00, full list 0x04 (link offset 0xc), fullness 0x10,
//                          slot array 0x14 (TSGrowableArray of 12-byte slot lists, link offset 4),
//                          mask 0x24 (-1 until the first AddFileName makes 4 slots; at most 0x1fff)
// The vtable is .rdata 0x42639c: InternalDelete, InternalNew, the scalar deleting destructor,
// Destroy. GCC lays a vtable out differently (two destructor slots); nothing reads it as data.
//
// Include root: tools/Battle.net/Patcher.
#pragma once
#include "bnupdate/bnupdate.h"

#define FILENAME_UNSET_LINKOFFSET   ((intptr_t)(int32_t)0xDDDDDDDD)

struct FILENAME {
    DWORD hash;                         // 0x00 SStrHashHT of the key
    TSLink<FILENAME> slotlink;          // 0x04
    TSLink<FILENAME> fulllink;          // 0x0c
    char *key;                          // 0x14 SStrDup stpl.h 2617, freed 2616 / 2601
    char *value;                        // 0x18 SStrDup filelist.cpp 137, freed 17
    ~FILENAME();                        // 2003 BNUpdate: 0x4045f0
};
static_assert(sizeof(FILENAME) == 0x1c, "FILENAME");

typedef TSExplicitList<FILENAME, FILENAME_UNSET_LINKOFFSET> FILENAMELIST;
static_assert(sizeof(FILENAMELIST) == 0xc, "FILENAMELIST");

// The slot array's own growth: the lists hold pointers to themselves, so a moved array is relinked.
// Defined in filelist.cpp.
template <> void TSGrowableArray<FILENAMELIST>::ReallocData(unsigned count); // 2003 BNUpdate: 0x404f70

class FILENAMETABLE {
public:
    FILENAMELIST m_fulllist;                            // 0x04
    DWORD m_fullness;                                   // 0x10 chain probe counter, rehash above 13
    TSGrowableArray<FILENAMELIST> m_slots;              // 0x14
    DWORD m_mask;                                       // 0x24

    FILENAMETABLE();                                    // inlined in CreateFileNames 0x4044d0
    virtual void InternalDelete(FILENAME *node);        // 2003 BNUpdate: 0x4045d0
    virtual FILENAME *InternalNew(FILENAMELIST *list, unsigned extrabytes, unsigned flags); // 2003 BNUpdate: 0x4046a0
    virtual ~FILENAMETABLE();                           // 2003 BNUpdate: 0x4047d0, deleting 0x4047a0
    virtual void Destroy();                             // 2003 BNUpdate: 0x4046c0
    void Resize(unsigned slots);                        // 2003 BNUpdate: 0x404b60
};
static_assert(sizeof(FILENAMETABLE) == 0x28, "FILENAMETABLE");
