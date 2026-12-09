// Ours, not original: the 2024 Storm/OsClient/bc API the MoPaq tools were written against, mapped
// onto Redivivus's 1.14d Storm.
//
// Storm's Crypt::RSA (CryptRSA.h, CryptRSA.cpp): a modulus and an exponent as SBig numbers. Process
// raises the little-endian number in `data` to the exponent modulo the modulus, in place, and returns
// whether the input was below the modulus (2024 CryptRSA.cpp:26-42). compat/Crypt.cpp has the bodies,
// over the 1.14d CryptRSA_Prepare/Process.
#pragma once
#include "SBig.h"

namespace Crypt {

class RSA {
public:
    RSA();
    ~RSA();
    void Prepare(const void *modulus, unsigned long modulussize, const void *exponent, unsigned long exponentsize);
    bool Process(unsigned char *data, unsigned long bytes);

private:
    RSA(const RSA &);
    RSA &operator=(const RSA &);
    void *m_key[2];   // [0] modulus, [1] exponent
};

} // namespace Crypt
