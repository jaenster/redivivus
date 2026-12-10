// Ours, not original: the 2024 Storm/OsClient/bc API the MoPaq tools were written against, mapped
// onto Redivivus's 1.14d Storm.
//
// SFile: the 2024 calls the read-side tools make, forwarded to the 1.14d SFile with casts. Both look
// for a file on disk (direct access) before the archive's hash table, both load (attributes) when an
// archive opens. Exceptions:
//   - SFileGetFileCrc does not exist in 1.14d: read from the block entry (storm114/Storm114.cpp).
//   - SFileReopenFileNative does not exist in 1.14d: the path and offset come from the file record.
//   - SFileGetFileTime is 1.14d's internal SFILE_GetFileTimestamp, which behaves as the 2024 export.
//   - SFileCalcFileCrc is written here: the 1.14d one in Source/Storm/Source/SFile.cpp falls off its
//     end without returning the CRC, and opens with share mode 1 where 2024 uses 3.
//   - 1.14d reads v1 archives only, and only the codecs PKWARE, zlib, Huffman and ADPCM.
//   - The names an archive is searched by go through HashName first (below).
#include <windows.h>
#include <string>
#include "storm.h"
#include "storm114/Storm114.h"

namespace {

// 2024 SFile.cpp:1367 hashes a name through NormalizationTable, which upper-cases a-z and turns '/'
// into '\'. NormalizationTablePreserveSeparators, which keeps '/', is used only for search flag
// 0x10000 (SearchHashTable, SFile.cpp:2255), and no tool passes it. The 1.14d SFILE_Hash upper-cases
// and nothing else, so the separators are turned here before a name reaches it. Every other byte
// passes as it is, as in both tables.
class HashName {
public:
    explicit HashName(const char *name) : m_given(name) {
        if (!name)
            return;
        m_name = name;
        for (char &c : m_name)
            if (c == '/')
                c = '\\';
    }
    operator const char *() const { return m_given ? m_name.c_str() : nullptr; }

private:
    const char *m_given;
    std::string m_name;
};

} // namespace

extern "C" {

int STORMAPI SFileOpenArchive(const char *archivename, int priority, unsigned long flags, HSARCHIVE *handle) {
    return storm114::FileOpenArchive(archivename, (uint32_t)priority, (uint32_t)flags, (void **)handle);
}

int STORMAPI SFileCloseArchive(HSARCHIVE handle) {
    return storm114::FileCloseArchive(handle);
}

unsigned long STORMAPI SFileOpenFile(const char *filename, HSFILE *handle) {
    return (unsigned long)storm114::FileOpenFile(HashName(filename), (void **)handle);
}

int STORMAPI SFileOpenFileEx(HSARCHIVE archive, const char *filename, unsigned long searchscope, HSFILE *handle) {
    return storm114::FileOpenFileEx(archive, HashName(filename), (uint32_t)searchscope, (void **)handle);
}

int STORMAPI SFileOpenFileAsArchive(HSARCHIVE archive, const char *filename, int priority, unsigned long flags,
                                    HSARCHIVE *handle) {
    return storm114::FileOpenFileAsArchive(archive, HashName(filename), (uint32_t)priority, (uint32_t)flags,
                                           (void **)handle);
}

int STORMAPI SFileCloseFile(HSFILE handle) {
    return storm114::FileCloseFile(handle);
}

int STORMAPI SFileReadFile(HSFILE handle, void *buffer, unsigned long bytestoread, unsigned long *bytesread,
                           SOVERLAPPED *overlapped) {
    uint32_t read = 0;
    int result = storm114::FileReadFile(handle, buffer, (uint32_t)bytestoread, &read, overlapped);
    if (bytesread)
        *bytesread = read;
    return result;
}

unsigned long STORMAPI SFileGetFileSize(HSFILE handle, unsigned long *filesizehigh) {
    return storm114::FileGetFileSize(handle, (uint32_t *)filesizehigh);
}

unsigned long STORMAPI SFileSetFilePointer(HSFILE handle, long distancetomove, long *distancetomovehigh,
                                           unsigned long movemethod) {
    return storm114::FileSetFilePointer(handle, (int32_t)distancetomove, (int32_t *)distancetomovehigh,
                                        (uint32_t)movemethod);
}

int STORMAPI SFileLoadFileEx(HSARCHIVE archive, const char *filename, void **buffer, unsigned long *bytes,
                             unsigned long extrabytes, unsigned long searchscope, SOVERLAPPED *overlapped) {
    return (int)storm114::FileLoadFileEx(archive, HashName(filename), buffer, (uint32_t *)bytes, (uint32_t)extrabytes,
                                         (uint32_t)searchscope, overlapped);
}

// 2024 SFile.cpp:3490: the named disk file as given (no base path), read in 0x8000-byte chunks,
// CRC-32 from 0 (CrcBuffer stages 1, 2, 4). 0 for a NULL or empty name (error 87), a failed open, a
// short read or an empty file.
unsigned long STORMAPI SFileCalcFileCrc(const char *filename) {
    if (!filename || !*filename) {
        SErrSetLastError(87);
        return 0;
    }
    HOSFILE file = OsCreateFile(filename, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, OPEN_EXISTING,
                                FILE_FLAG_SEQUENTIAL_SCAN);
    if (file == (HOSFILE)INVALID_HANDLE_VALUE)
        return 0;
    unsigned __int64 size = OsGetFileSize(file, 0);
    unsigned long crc = 0;
    if (size) {
        static unsigned char buffer[0x8000];
        CrcBuffer(NULL, 0, &crc, 1);
        while (size) {
            unsigned long chunk = size < sizeof(buffer) ? (unsigned long)size : (unsigned long)sizeof(buffer);
            unsigned long read = 0;
            if (!OsReadFile(file, buffer, chunk, &read) || read != chunk) {
                crc = 0;
                break;
            }
            CrcBuffer(buffer, chunk, &crc, 2);
            size -= chunk;
        }
        if (!size)
            CrcBuffer(NULL, 0, &crc, 4);
    }
    OsCloseFile(file);
    return crc;
}

unsigned long STORMAPI SFileGetFileCrc(HSFILE handle) {
    return storm114::FileGetFileCrc(handle);
}

// 2024 SFile.cpp:4213. The OS handle is the caller's to close.
HOSFILE STORMAPI SFileReopenFileNative(HSFILE handle) {
    char path[MAX_PATH];
    uint64_t offset = 0;
    if (!storm114::FileNativeLocation(handle, path, sizeof(path), &offset))
        return HOSFILE_INVALID;
    HOSFILE file = OsCreateFile(path, GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL);
    if (file == HOSFILE_INVALID || !offset)
        return file;
    OsSetFilePointer(file, (__int64)offset, FILE_BEGIN);
    return file;
}

int STORMAPI SFileGetFileTime(HSFILE handle, OSFILETIME *filetime) {
    if (!filetime) {
        SErrSetLastError(87);
        return 0;
    }
    unsigned long long value = 0;
    int result = storm114::FileGetFileTime(handle, (uint64_t *)&value);
    if (result)
        filetime->m_value = value;
    return result;
}

int STORMAPI SFileEnableDirectAccess(unsigned long flags) {
    return storm114::FileEnableDirectAccess((uint32_t)flags);
}

int STORMAPI SFileSetBasePath(const char *path) {
    return storm114::FileSetBasePath(path);
}

void STORMAPI SFileSetLocale(unsigned long lcid) {
    storm114::FileSetLocale((uint16_t)lcid);
}

int STORMAPI SFileAuthenticateArchive(HSARCHIVE handle, unsigned long *extendedresult) {
    return storm114::FileAuthenticateArchive(handle, (uint32_t *)extendedresult);
}

} // extern "C"
