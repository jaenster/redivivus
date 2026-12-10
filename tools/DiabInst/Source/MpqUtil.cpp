// DiabInst MpqUtil.cpp (D:\D2\Tools\DiabInst\Source\MpqUtil.cpp): the installer's one call into
// the Mopaq-API - a block of memory written into an archive as one member. The undo records'
// forward action for the MPQ commands (INSTALL.EXE 0x411e10) is its only caller: it reads the
// source file, or encrypts the CD key, and passes the result here. The error reports sit on
// lines 32, 50 and 60, the lines the 1.00 binary passes.
#include "DiabInst.h"
#include "mpqapi.h"


#define IDD_ERROR_TEXT          1309    // "Error" dialog with one text
#define IDS_MPQ_ADD_FAILED      408     // "Setup was unable to add the following file to %s:\n    %s"

#define MPQ_EXISTING_MAXFILES   16      // ignored by the Mopaq-API when the archive exists






// Writes `size` bytes at `data` as member `name` of `archive`, creating the archive with room for
// `maxfiles` files when there is none, and closes it unsigned. A failure is reported in the error
// dialog, whose result is returned. 1.00 INSTALL: 00415830
BOOL MpqAddData(LPCSTR archive, LPCSTR name, void *data, DWORD size, DWORD maxfiles, DWORD flags) {
    char text[0x1000];

    HARCHIVE mpq;
    if (FileExists(archive, "", 0))
        mpq = MPQCreateArchive(archive, MPQAPI_ARCHIVE_OPEN_EXISTING, MPQ_EXISTING_MAXFILES);
    else
        mpq = MPQCreateArchive(archive, 0, maxfiles);
    if (!mpq) {
        FormatErrorMessage(__FILE__, __LINE__, GetLastError(), text, IDS_MPQ_ADD_FAILED, archive, name);
        return ReportError(IDD_ERROR_TEXT, text);
    }

    if (IsProgressShown())
        ProgressBeginFile(archive, size);











    if (!MPQCreateFileFromMemory(mpq, name, flags, (LPBYTE)data, size)) {
        FormatErrorMessage(__FILE__, __LINE__, GetLastError(), text, IDS_MPQ_ADD_FAILED, archive, name);
        BOOL result = ReportError(IDD_ERROR_TEXT, text);
        MPQCloseArchive(mpq, 0);
        return result;
    }




    if (!MPQCloseArchive(mpq, 0)) {
        FormatErrorMessage(__FILE__, __LINE__, GetLastError(), text, IDS_MPQ_ADD_FAILED, archive, name);
        return ReportError(IDD_ERROR_TEXT, text);
    }

    if (IsProgressShown())
        ProgressAdvance(size);
    return TRUE;
}
