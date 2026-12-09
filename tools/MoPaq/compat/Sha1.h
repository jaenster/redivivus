// Ours, not original: the 2024 Storm/OsClient/bc API the MoPaq tools were written against, mapped
// onto Redivivus's 1.14d Storm.
//
// Storm's Sha1 class (Sha1.h, Sha1.obj): plain SHA-1, the same algorithm as the 1.14d Storm's Sha1
// (Source/Storm/Source/Crypt.cpp), which compat/Crypt.cpp calls. Finalize writes the 20-byte digest.
#pragma once
#include <stddef.h>
#include <string.h>

class Sha1 {
public:
    void Initialize();
    void Append(const void *data, unsigned __int64 bytes);
    void Append(const char *const string) { Append(string, strlen(string)); }
    void Finalize(unsigned char *const digest);

private:
    alignas(8) unsigned char m_context[0x60];
};
