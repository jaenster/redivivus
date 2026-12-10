// BNUpdate filelist.cpp (attested: C:\Src\Battle.net\Patcher\bnupdate\filelist.cpp, lines 17 and
// 137): the file-name tables hdfiles.lst and revert.lst fill, and the $(...) variable expansion of
// their values. 2003 BNUpdate 0x4040a0-0x405070. The table is Storm's hash table template from
// ..\..\..\storm\h\stpl.h (its tags, lines 2601, 2616, 2617), instantiated here; filelist.h has the
// classes. FILENAME's destructor comes first because its tag is line 17 (unit notes at the end).
#include <stddef.h>
#include "bnupdate/filelist.h"

// The file name stpl.h's inline code tags its key strings with (.data 0x42adf0).
static const char s_stplfile[] = "..\\..\\..\\storm\\h\\stpl.h";

// The value, then the key (stpl.h's key destructor, line 2601); the two links then unlink
// themselves, the full-list link first. 2003 BNUpdate: 0x4045f0 (out of address order: the binary
// tags its free with line 17)
FILENAME::~FILENAME() {
    if (value)
        SMemFree(value, __FILE__, __LINE__, 0);
    if (key)
        SMemFree(key, s_stplfile, 2601, 0);
}

#ifndef VALIDATEENDVOID
#define VALIDATEENDVOID if (!storm_valid) { SErrSetLastError(ERROR_INVALID_PARAMETER); return; } }
#endif



// The variables a value may use, compared over their own length (.data 0x42ad48).
static const char *s_variables[] = {"InstallPath", "WinDir"};

// Copies source to dest, replacing $(InstallPath) and $(WinDir); a name matches by prefix. An unknown
// name is logged and keeps the expansion open, so the end of the string logs a bad usage too, as an
// unclosed "$(" does. The copy stops when dest is full. 2003 BNUpdate: 0x4040a0
BOOL ExpandVariables(char *dest, const char *source, unsigned destsize) {
    if (dest)
        *dest = 0;
    VALIDATEBEGIN; VALIDATE(dest); VALIDATE(source); VALIDATE(destsize); VALIDATEEND;
    BOOL result = TRUE;
    const char *variable = NULL;
    for (const char *next = source; destsize && *next;) {
        char ch = *next;
        if (!variable) {
            if (ch == '$' && next[1] == '(')
                next = variable = next + 2;
            else if (!--destsize)
                break;
            else
                *dest++ = *next++;
        }
        else if (*next++ == ')') {
            if (!SStrCmpI(variable, s_variables[0], SStrLen(s_variables[0]))) {
                unsigned copied = SStrCopy(dest, GetInstallPath(), destsize);
                dest += copied;
                destsize -= copied;
                variable = NULL;
            }
            else if (!SStrCmpI(variable, s_variables[1], SStrLen(s_variables[1]))) {
                unsigned copied = SStrCopy(dest, GetWindowsPath(), destsize);
                dest += copied;
                destsize -= copied;
                variable = NULL;
            }
            else {
                LogPrintf("ERROR: unknown variable name in string '%s'\n\n", source);
                result = FALSE;
            }
        }
    }
    if (variable) {
        LogPrintf("ERROR: bad variable usage in string '%s'\n\n", source);
        result = FALSE;
    }
    *dest = 0;
    return result;
}

// The key's value expanded into dest; with no such key, or no table, the key itself. *found says
// which. stpl.h's lookup, inlined: no slots yet, no entry; else the key's slot chain, by hash, then
// by SStrCmpI. 2003 BNUpdate: 0x4041e0
BOOL LookupFile(FILENAMETABLE *table, char *dest, const char *key, unsigned destsize, BOOL *found) {
    if (dest)
        *dest = 0;
    if (found)
        *found = FALSE;
    VALIDATEBEGIN; VALIDATE(dest); VALIDATE(key); VALIDATE(destsize); VALIDATE(found); VALIDATEEND;
    const char *source = key;
    if (table) {
        FILENAME *node = NULL;
        if (table->m_mask != (DWORD)-1) {
            DWORD hash = SStrHashHT(key);
            FILENAMELIST *slot = &table->m_slots.m_data[hash & table->m_mask];
            for (node = slot->Head(); node; node = slot->Next(node))
                if (node->hash == hash && !SStrCmpI(node->key, key, 0x7fffffff))
                    break;
        }
        if ((*found = node != NULL) != FALSE)
            source = node->value;
    }
    return ExpandVariables(dest, source, destsize) ? TRUE : FALSE;
}

// Adds key -> value, first in its slot; an existing key is not looked for. stpl.h's insert, inlined:
// the first insert makes four slots; below 0x2000 slots each insert lowers the fullness by 3 (not
// below 0) and each node already in the slot raises it by 1; past 13 the table grows to mask * 2 + 2
// slots and the slot is chosen again. The key is copied by stpl.h's key assignment (lines 2616 and
// 2617), the value here. 2003 BNUpdate: 0x4042d0
void AddFileName(FILENAMETABLE *table, const char *key, const char *value) {
    VALIDATEBEGIN; VALIDATE(table); VALIDATE(key); VALIDATE(value); VALIDATEENDVOID;
    DWORD hash = SStrHashHT(key);
    if (table->m_mask == (DWORD)-1) {
        table->m_mask = 3;
        table->m_slots.SetCount(4);
        for (unsigned i = 0; i <= table->m_mask; ++i)
            table->m_slots.m_data[i].SetLinkOffset(offsetof(FILENAME, slotlink));
    }
    DWORD slot = hash & table->m_mask;
    if (table->m_mask < 0x1fff) {
        table->m_fullness = (table->m_fullness > 3) ? table->m_fullness - 3 : 0;
        FILENAMELIST *list = &table->m_slots.m_data[slot];
        for (FILENAME *node = list->Head(); node; node = list->Next(node)) {
            if (++table->m_fullness > 13) {
                table->m_fullness = 0;
                table->Resize(table->m_mask * 2 + 2);
                slot = hash & table->m_mask;
                break;
            }
        }
    }
    FILENAME *node = table->InternalNew(&table->m_slots.m_data[slot], 0, 0);
    table->m_fulllist.LinkNode(node, STPL_LINK_TAIL);
    node->hash = hash;
    if (node->key != key) {
        if (node->key)
            SMemFree(node->key, s_stplfile, 2616, 0);
        node->key = SStrDup(key, s_stplfile, 2617);
    }
    node->value = SStrDup(value, __FILE__, __LINE__);
}

// Empties the table (stpl.h's clear, inlined: the full list is unlinked, every slot's nodes deleted
// through InternalDelete), then deletes it. 2003 BNUpdate: 0x404440
void DestroyFileNames(FILENAMETABLE *table) {
    VALIDATEBEGIN;
    VALIDATE(table);
    VALIDATEENDVOID;

    table->m_fullness = 0;
    table->m_fulllist.UnlinkAll();
    for (unsigned i = 0; i < table->m_slots.m_count; ++i)
        while (FILENAME *node = table->m_slots.m_data[i].Head())
            table->InternalDelete(node);
    delete table;
}

// 2003 BNUpdate: 0x4044d0
void CreateFileNames(FILENAMETABLE **table) {
    VALIDATEBEGIN;
    VALIDATE(table);
    VALIDATEENDVOID;

    *table = new FILENAMETABLE;
}

// No slots until the first AddFileName. Inlined in CreateFileNames 0x4044d0.
FILENAMETABLE::FILENAMETABLE() : m_fullness(0) {
    m_fulllist.SetLinkOffset(offsetof(FILENAME, fulllink));
    m_mask = (DWORD)-1;
}

// Vtable slot 0. The node is still in its slot list: its destructor unlinks it. 2003 BNUpdate: 0x4045d0
void FILENAMETABLE::InternalDelete(FILENAME *node) {
    node->~FILENAME();
    SMemFree(node, typeid(FILENAME).name(), -2, 0);
}

// Vtable slot 1: a zero-filled node at the head of the slot list. 2003 BNUpdate: 0x4046a0
FILENAME *FILENAMETABLE::InternalNew(FILENAMELIST *list, unsigned extrabytes, unsigned flags) {
    return list->NewNode(STPL_LINK_HEAD, extrabytes, flags);
}

// Vtable slot 3: unlinks every node without freeing it, then drops the slots: the table is as
// CreateFileNames made it. Nothing in BNUpdate calls it. 2003 BNUpdate: 0x4046c0
void FILENAMETABLE::Destroy() {
    m_fullness = 0;
    m_fulllist.UnlinkAll();
    for (unsigned i = 0; i < m_slots.m_count; ++i)
        m_slots.m_data[i].UnlinkAll();
    m_fullness = 0;
    m_mask = (DWORD)-1;
    for (unsigned i = 0; i < m_slots.m_count; ++i)
        m_slots.m_data[i].~FILENAMELIST();
    if (m_slots.m_data)
        SMemFree(m_slots.m_data, typeid(FILENAMELIST).name(), -2, 0);
    m_slots.m_maxalloc = 0;
    m_slots.m_count = 0;
    m_slots.m_data = NULL;
}

// Unlinks every node without freeing it; the members' destructors then drop the slot array and the
// full list. The deleting destructor (vtable slot 2) is 0x4047a0, the slot array's out-of-line
// destructor (from this one's unwind path) 0x404950. 2003 BNUpdate: 0x4047d0
FILENAMETABLE::~FILENAMETABLE() {
    m_fullness = 0;
    m_fulllist.UnlinkAll();
    for (unsigned i = 0; i < m_slots.m_count; ++i)
        m_slots.m_data[i].UnlinkAll();
}

// Rehashes into `slots` slots (a power of two): every node is moved to a temporary list, slot by
// slot in chain order, the slot array is resized and each node is appended to its new slot's chain
// in that order. 2003 BNUpdate: 0x404b60
void FILENAMETABLE::Resize(unsigned slots) {
    unsigned oldslots = m_mask + 1;
    FILENAMELIST nodes;
    nodes.SetLinkOffset(offsetof(FILENAME, slotlink));
    for (unsigned i = 0; i < oldslots; ++i)
        while (FILENAME *node = m_slots.m_data[i].Head())
            nodes.LinkNode(node, STPL_LINK_TAIL);
    m_slots.SetCount(slots);
    for (unsigned i = 0; i < slots; ++i)
        m_slots.m_data[i].SetLinkOffset(offsetof(FILENAME, slotlink));
    m_mask = slots - 1;
    while (FILENAME *node = nodes.Head())
        m_slots.m_data[node->hash & m_mask].LinkNode(node, STPL_LINK_TAIL);
}

// The slot lists hold their own address (the terminator), so a moved array cannot keep them: lists
// past the new size are destroyed first, and when SMemReAlloc cannot grow the block in place, each
// kept list is rebuilt empty with its link offset in the new block and the old one destroyed, which
// unlinks its nodes. Resize has taken every node out before it grows the array. 2003 BNUpdate: 0x404f70
template <> void TSGrowableArray<FILENAMELIST>::ReallocData(unsigned count) {
    FILENAMELIST *old = m_data;
    for (unsigned i = count; i < m_count; ++i)
        old[i].~FILENAMELIST();
    m_maxalloc = count;
    m_data = (FILENAMELIST *)SMemReAlloc(old, count * (unsigned)sizeof(FILENAMELIST), typeid(FILENAMELIST).name(),
                                         -2, 0x10);
    if (!m_data) {
        m_data = (FILENAMELIST *)SMemAlloc(count * (unsigned)sizeof(FILENAMELIST), typeid(FILENAMELIST).name(), -2, 0);
        if (old) {
            unsigned copy = (count < m_count) ? count : m_count;
            for (unsigned i = 0; i < copy; ++i) {
                FILENAMELIST *list = m_data + i;
                if (list) {
                    ::new (list) FILENAMELIST;
                    list->m_linkoffset = old[i].m_linkoffset;
                }
                old[i].~FILENAMELIST();
            }
            SMemFree(old, typeid(FILENAMELIST).name(), -2, 0);
        }
    }
}

// Unit notes
// - Compiler-generated code of this unit, from the source above: `dynamic initializer for inf'
//   0x4045b0 (body 0x4045c0) from common/common.h's s_inf; the deleting destructor 0x4047a0; the
//   slot array's destructor 0x404950 (reached only from ~FILENAMETABLE's unwind funclet); the
//   out-of-line template members TSExplicitList::SetLinkOffset 0x404a00, TSList<FILENAME>::NewNode
//   0x404a60, TSList::Link 0x404b40, the slot list constructor 0x404d80 and its scalar deleting
//   destructor 0x404da0 (called with 0 by SetCount's shrink loop for the explicit destructor call).
//   Three functions have EH frames (FuncInfo 0x4283e4, 0x428408, 0x428444): ~FILENAMETABLE, the slot
//   array's destructor and Resize, because the list members and Resize's temporary list have
//   destructors that must run while unwinding.
// - SetCount 0x404dd0 and Reserve 0x404f00 are common/stpl.h's TSGrowableArray members, instantiated
//   here. The slot array's chunk limit is 0x15 where TSGrowableArray<char>'s is 0x100: 0x100 bytes of
//   elements.
// - The slot-list probe in AddFileName and LookupFile and the full-list walks use Storm's out-of-line
//   TSList::LinkNode (0x4171a0), TSLink::Unlink (0x417040), TSList::UnlinkAll (0x4170e0) and
//   ~TSList (0x41ccb0) in places; here they are common/stpl.h's inline members.
// - The tags: the 2003 build passes MSVC raw names (".?AUFILENAME@@", ".?AV?$TSExplicitList@
//   UFILENAME@@$0?CCCCCCCD@@@"); here they are GCC's (common/stpl.h).

// Open questions
// - CreateFileNames: MSVC 6's new returns 0 when SMemAlloc fails and the binary stores that 0; with
//   GCC the constructor would run on it. SMemAlloc does not return 0 in practice.
