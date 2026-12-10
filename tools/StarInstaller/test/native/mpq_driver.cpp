// mpq_driver.cpp (test only): replays a sequence of Mopaq-API calls and writes a transcript. Built
// twice from this one file:
// - natively with the Mac units (Mopaq/MPQAPI.cpp, ENCRYPT.CPP, Sign.cpp, Source/Crypt.cpp) and
//   storm_shim.cpp: mpq_mac;
// - with i686-w64-mingw32-g++ against DiabInst's Mopaq2000 (MPQAPI.cpp, Encrypt.cpp, Sign.cpp) and
//   Source/Crypt.cpp, with storm_win.cpp, run under wine: mpq_win.exe.
//
//   mpq_driver <transcript> <command>...
//     create <archive> <flags> <maxfiles>   MPQCreateArchive (flags in hex)
//     add <member> <flags> <datafile>       MPQCreateFileFromMemory with the file's bytes
//     delete <member>                       MPQDeleteFile
//     close                                 MPQCloseArchive(handle, NULL)
//   mpq_driver encode <password|-> <text> <outfile>
//     EncodeData(text + NUL) with the side's own Crypt.cpp; `-` takes RandomString(20) as the
//     password, as the installer does (StarInstallerFiles.cpp AddEncryptedStringToMpq)
//
// Each API call writes one transcript line: the call, TRUE/FALSE (create: ok, NULL or -1) and, when
// it failed, the last error.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#include "mpqapi.h"
#include "Crypt.h"
static DWORD lastError() {
    return GetLastError();
}
static void clearError() {
    SetLastError(0);
}
#else
#include "StarInstaller.h"
#include "storm_shim.h"
static DWORD lastError() {
    return g_shimLastError;
}
static void clearError() {
    g_shimLastError = 0;
}
#endif

// The last error is part of the line only for a failed call: on success it is whatever an inner
// call left behind (a lookup that found nothing, the file layer), which the caller never reads.
static void endLine(FILE *out, bool failed) {
    if (failed)
        fprintf(out, " err %08lx", (unsigned long)lastError());
    fputc('\n', out);
}

static unsigned char *readAll(const char *path, DWORD *size) {
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *p = (unsigned char *)malloc(n ? (size_t)n : 1);
    if (fread(p, 1, (size_t)n, f) != (size_t)n) {
        fclose(f);
        free(p);
        return NULL;
    }
    fclose(f);
    *size = (DWORD)n;
    return p;
}

static int encode(const char *password, const char *text, const char *path) {
    char pw[20];
    if (!strcmp(password, "-")) {
        RandomString(pw, sizeof(pw));
        password = pw;
    }
    DWORD size = (DWORD)strlen(text) + 1;
    DWORD encoded = EncodedSize(size);
    // The installer takes the buffer from SMemAlloc without the zero flag; the shims fill such
    // memory with 0xA5, and so does this.
    unsigned char *buffer = (unsigned char *)malloc(encoded);
    memset(buffer, 0xA5, encoded);
    memcpy(buffer, text, size);
    EncodeData(buffer, size, encoded, password);
    FILE *f = fopen(path, "wb");
    if (!f || fwrite(buffer, 1, encoded, f) != encoded) {
        fprintf(stderr, "cannot write %s\n", path);
        return 1;
    }
    fclose(f);
    free(buffer);
    return 0;
}

int main(int argc, char **argv) {
    if (argc == 5 && !strcmp(argv[1], "encode"))
        return encode(argv[2], argv[3], argv[4]);
    if (argc < 3) {
        fprintf(stderr, "usage: mpq_driver <transcript> create|add|delete|close ... | encode <pw|-> <text> <out>\n");
        return 2;
    }
    FILE *out = fopen(argv[1], "wb");
    if (!out) {
        fprintf(stderr, "cannot write %s\n", argv[1]);
        return 2;
    }
    HARCHIVE archive = NULL;
    for (int i = 2; i < argc;) {
        const char *cmd = argv[i++];
        clearError();
        if (!strcmp(cmd, "create") && i + 3 <= argc) {
            const char *path = argv[i];
            DWORD flags = (DWORD)strtoul(argv[i + 1], NULL, 16);
            DWORD maxFiles = (DWORD)strtoul(argv[i + 2], NULL, 0);
            i += 3;
            archive = MPQCreateArchive(path, flags, maxFiles);
            const char *result = archive == NULL ? "NULL" : (intptr_t)archive == -1 ? "-1" : "ok";
            fprintf(out, "create %lx %lu -> %s", (unsigned long)flags, (unsigned long)maxFiles, result);
            endLine(out, archive == NULL || (intptr_t)archive == -1);
            if (archive != NULL && (intptr_t)archive == -1)
                archive = NULL;
        }
        else if (!strcmp(cmd, "add") && i + 3 <= argc) {
            const char *member = argv[i];
            DWORD flags = (DWORD)strtoul(argv[i + 1], NULL, 16);
            DWORD size = 0;
            unsigned char *data = readAll(argv[i + 2], &size);
            i += 3;
            if (!data) {
                fprintf(stderr, "cannot read %s\n", argv[i - 1]);
                return 2;
            }
            BOOL r = MPQCreateFileFromMemory(archive, member, flags, data, size);
            fprintf(out, "add %s %lx %lu -> %d", member, (unsigned long)flags, (unsigned long)size, r ? 1 : 0);
            endLine(out, !r);
            free(data);
        }
        else if (!strcmp(cmd, "delete") && i + 1 <= argc) {
            const char *member = argv[i++];
            BOOL r = MPQDeleteFile(archive, member);
            fprintf(out, "delete %s -> %d", member, r ? 1 : 0);
            endLine(out, !r);
        }
        else if (!strcmp(cmd, "close")) {
            BOOL r = MPQCloseArchive(archive, NULL);
            fprintf(out, "close -> %d", r ? 1 : 0);
            endLine(out, !r);
            archive = NULL;
        }
        else {
            fprintf(stderr, "bad command %s\n", cmd);
            return 2;
        }
    }
    fclose(out);
    return 0;
}
