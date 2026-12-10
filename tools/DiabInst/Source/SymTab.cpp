// DiabInst SymTab.cpp (D:\D2\Tools\DiabInst\Source\SymTab.cpp): a hashed symbol table. Its
// allocations pass lines 22, 46, 49, 235 and 240; blank lines stand for code not linked.
#include <string.h>
#include "Script.h"















// An empty table that copies names. 1.00 INSTALL: 0040ccc0
SYMTAB *SymTabCreate(SYMCALLBACK onadd, SYMCALLBACK ondelete) {
    SYMTAB *table = (SYMTAB *)SMemAlloc(sizeof(SYMTAB), __FILE__, __LINE__, 0);
    memset(table, 0, sizeof(SYMTAB));
    table->m_pfnAdd = onadd;
    table->m_pfnDelete = ondelete;
    table->m_bCopyNames = TRUE;
    return table;
}





// Frees every entry, newest first, after the delete callback, then the table.
// 1.00 INSTALL: 0040cd10
void SymTabDestroy(SYMTAB *table) {
    VALIDATEBEGIN;
    VALIDATE(table);
    VALIDATEENDVOID;

    SYMENTRY *entry = table->m_pHead;
    while (entry) {
        SYMENTRY *next = entry->m_pNext;
        if (table->m_pfnDelete)
            table->m_pfnDelete(entry);
        SMemFree(entry, __FILE__, __LINE__, 0);
        entry = next;
    }
    SMemFree(table, __FILE__, __LINE__, 0);
}

// 1.00 INSTALL: 0040cd70
void SymTabCopyNames(SYMTAB *table) {
    VALIDATEBEGIN;
    VALIDATE(table);
    VALIDATEENDVOID;

    table->m_bCopyNames = TRUE;
}

// Names added from now on are kept as given; the caller keeps them alive. 1.00 INSTALL: 0040cda0
void SymTabKeepNames(SYMTAB *table) {
    VALIDATEBEGIN;
    VALIDATE(table);
    VALIDATEENDVOID;

    table->m_bCopyNames = FALSE;
}

// 1.00 INSTALL: 0040cdd0
SYMENTRY *SymTabFind(SYMTAB *table, LPCSTR name) {
    return SymTabFindHashed(table, name, SymTabHash(name));
}

// The bucket: the sum of the name's (signed) characters, low byte. 1.00 INSTALL: 0040cdf0
int SymTabHash(LPCSTR name) {
    VALIDATEBEGIN;
    VALIDATE(name);
    VALIDATEEND;

    int hash = 0;
    while (*name)
        hash += *name++;
    return hash & 0xff;
}

// Case-sensitive. A scoped table only searches entries added at its current level or above; the
// bucket chain is newest first, so the search stops at the first older entry. 1.00 INSTALL: 0040ce30
SYMENTRY *SymTabFindHashed(SYMTAB *table, LPCSTR name, int hash) {
    VALIDATEBEGIN;
    VALIDATE(table);
    VALIDATE(name);
    VALIDATEEND;

    SYMENTRY *entry;
    if (table->m_bScoped) {
        int level = table->m_nLevel;
        for (entry = table->m_apHash[hash]; entry && entry->m_nLevel >= level; entry = entry->m_pHashNext)
            if (!lstrcmpA(entry->m_pszName, name))
                return entry;
    } else {
        for (entry = table->m_apHash[hash]; entry; entry = entry->m_pHashNext)
            if (!lstrcmpA(entry->m_pszName, name))
                return entry;
    }
    return NULL;
}

// 1.00 INSTALL: 0040ced0
SYMENTRY *SymTabAdd(SYMTAB *table, LPCSTR name, DWORD state) {
    return SymTabAddHashed(table, name, state, SymTabHash(name));
}
















































































































// Adds an entry at the head of its bucket and of the list. It does not look for an existing one.
// m_dwType and m_pValue are left as SMemAlloc returns them. 1.00 INSTALL: 0040cf00
SYMENTRY *SymTabAddHashed(SYMTAB *table, LPCSTR name, DWORD state, int hash) {
    VALIDATEBEGIN;
    VALIDATE(table);
    VALIDATE(name);
    VALIDATEEND;

    SYMENTRY *entry;
    if (table->m_bCopyNames) {
        entry = (SYMENTRY *)SMemAlloc(lstrlenA(name) + sizeof(SYMENTRY) + 1, __FILE__, __LINE__, 0);
        entry->m_pszName = (LPSTR)(entry + 1);
        lstrcpyA(entry->m_pszName, name);
    }
    else {
        entry = (SYMENTRY *)SMemAlloc(sizeof(SYMENTRY), __FILE__, __LINE__, 0);
        entry->m_pszName = (LPSTR)name;
    }
    entry->m_dwState = state;
    entry->m_nLevel = table->m_nLevel;
    entry->m_nHash = hash;
    entry->m_pNext = table->m_pHead;
    entry->m_pHashNext = table->m_apHash[hash];
    entry->m_pPrev = NULL;
    entry->m_pHashPrev = NULL;
    if (table->m_pHead)
        table->m_pHead->m_pPrev = entry;
    if (table->m_apHash[hash])
        table->m_apHash[hash]->m_pHashPrev = entry;
    table->m_pHead = entry;
    table->m_apHash[hash] = entry;
    if (table->m_pfnAdd)
        table->m_pfnAdd(entry);
    return entry;
}
