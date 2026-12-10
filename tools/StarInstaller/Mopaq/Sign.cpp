// Sign.cpp: the archive signer of the Mopaq-API as the Mac 1.00 installer links it, 0x10014b24-0x10014b43.
// The name is ours, taken from the Windows copy (tools/DiabInst/Mopaq2000/Sign.cpp, attested there by
// its __FILE__): this object has no string at all. It is a separate object after MPQAPI.cpp's
// template block, and holds only a stub: the RSA/CryptoAPI signer is not ported, so SignFile spills
// its six arguments and fails. MPQCloseArchive reaches it only with a key file, which the installer
// never passes.
#include "mpqapi.h"

// 1.00 Mac: 10014b24
BOOL SignFile(HANDLE file, unsigned startinglocation, unsigned signaturelocation, unsigned *signaturelength,
              unsigned companyid, const char *privatekeyfilename) {
    (void)file;
    (void)startinglocation;
    (void)signaturelocation;
    (void)signaturelength;
    (void)companyid;
    (void)privatekeyfilename;
    return 0;
}
