// InstallerErrors.cpp (name ours): the alert helpers every unit reports through. 0x100027a4-
// 0x10002b27, 5 functions. No __FILE__ attests the unit (it allocates nothing); it is a unit of its
// own because its one literal, "  (%d)" at 0x10019860, is the first string of the code's literal
// pool and comes before the install-table strings that open StarInstallerFiles.cpp's pool, and
// because it touches none of that unit's globals. The messages are printf formats in STR# 1000;
// FormatErrorText builds the Pascal title and message that ShowAlert (DlgUtil.cpp) puts up.
// GetCurrentProcessInfo (the last function) is kept here, but in the LoD 1.07 build it is not part
// of this unit's reversed run, so it may be a unit of its own.
//
// Pascal strings are written as (const unsigned char *) literals with the length byte spelled out.
#include "StarInstaller.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

// The messages are formatted with MSL's sprintf/vsprintf; the macOS SDK marks both deprecated.
#if defined(__APPLE__)
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#endif
// The three variadic helpers take the index before the `...` as a 16-bit parameter, as the
// original does (sth/lha of r5 or r4 into its home slot); va_start after it is what the binary
// does and works on every ABI this tree compiles for.
#if defined(__clang__)
#pragma clang diagnostic ignored "-Wvarargs"
#endif

// ShowAlert's alertType values (DlgUtil.cpp AlertAppearance).
enum {
    kErrorAlertStop         = 1,
    kErrorAlertCaution      = 2,
    kErrorAlertNote         = 3
};

// STR# 1000 indices used here.
enum {
    kErrorTitleString       = 20,           // the alert title of ShowOSErrorAlert
    kDiskFullString         = 21            // appended for dskFulErr
};

static SInt16 FormatErrorText(OSErr err, SInt16 titleIndex, SInt16 messageIndex, va_list args, StringPtr title,
                              char *message);

// 1.00 Mac: 100027a4
// Fills title (Pascal; empty when titleIndex is 0) and message (built as C, returned as Pascal)
// and returns the ShowAlert kind: err 0 note, -1 caution, -2 stop; any other err is an OSErr that
// is appended as "  (%d)" and gives a caution alert.
static SInt16 FormatErrorText(OSErr err, SInt16 titleIndex, SInt16 messageIndex, va_list args, StringPtr title,
                              char *message)
{
    Str255 format;
    char code[256];
    SInt16 alertType;

    title[0] = 0;
    message[0] = 0;
    FadeOutAndStopSounds();
    if (titleIndex != 0)
        GetIndString(title, kInstallerStringsID, titleIndex);
    GetIndString(format, kInstallerStringsID, messageIndex);
    p2cstr(format);
    vsprintf(message, (const char *)format, args);
    if (err != 0 && err != -1 && err != -2) {
        sprintf(code, "  (%d)", err);
        strcat(message, code);
    }
    c2pstr(message);

    alertType = kErrorAlertCaution;
    if (err == 0)
        alertType = kErrorAlertNote;
    else if (err == -1)
        alertType = kErrorAlertCaution;
    else if (err == -2)
        alertType = kErrorAlertStop;
    return alertType;
}

// 1.00 Mac: 100028ac
void ShowErrorAlert(OSErr err, SInt16 titleIndex, SInt16 messageIndex, ...)
{
    char message[256];
    Str255 title;
    SInt16 alertType;
    va_list args;

    va_start(args, messageIndex);
    alertType = FormatErrorText(err, titleIndex, messageIndex, args, title, message);
    ShowAlert(title, (ConstStr255Param)message, alertType, false);
    va_end(args);
}

// 1.00 Mac: 10002908
Boolean ShowConfirmAlert(OSErr err, SInt16 titleIndex, SInt16 messageIndex, ...)
{
    char message[256];
    Str255 title;
    SInt16 alertType;
    va_list args;

    va_start(args, messageIndex);
    alertType = FormatErrorText(err, titleIndex, messageIndex, args, title, message);
    va_end(args);
    return ShowAlert(title, (ConstStr255Param)message, alertType, true) == 1;
}

// 1.00 Mac: 10002970
// Always a stop alert titled STR 20. dskFulErr appends STR 21 instead of the code.
void ShowOSErrorAlert(OSErr err, SInt16 messageIndex, ...)
{
    char code[256];
    char message[256];
    Str255 title;
    Str255 format;
    va_list args;

    FadeOutAndStopSounds();
    GetIndString(format, kInstallerStringsID, messageIndex);
    p2cstr(format);
    va_start(args, messageIndex);
    vsprintf(message, (const char *)format, args);
    va_end(args);
    if (err != 0) {
        if (err == dskFulErr) {
            GetIndString((StringPtr)code, kInstallerStringsID, kDiskFullString);
            p2cstr((StringPtr)code);
        } else {
            sprintf(code, "  (%d)", err);
        }
        strcat(message, code);
    }
    c2pstr(message);
    GetIndString(title, kInstallerStringsID, kErrorTitleString);
    ShowAlert(title, (ConstStr255Param)message, kErrorAlertStop, false);
}

// 1.00 Mac: 10002a6c
OSErr GetCurrentProcessInfo(StringPtr processName, FSSpec *appSpec, OSType *signature, ProcessSerialNumber *psn)
{
    ProcessSerialNumber current;
    ProcessInfoRec info;
    OSErr err;

    if ((err = GetCurrentProcess(&current)) != noErr)
        return err;
    info.processInfoLength = sizeof(ProcessInfoRec);
    info.processName = processName;
    info.processAppSpec = appSpec;
    if ((err = GetProcessInformation(&current, &info)) != noErr)
        return err;
    if (signature != NULL)
        *signature = info.processSignature;
    if (psn != NULL)
        *psn = current;
    return noErr;
}
