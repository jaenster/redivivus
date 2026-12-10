// Ours, not original: the 2024 Storm/OsClient/bc API the MoPaq tools were written against, mapped
// onto Redivivus's 1.14d Storm.
//
// Sha1 and Crypt::RSA (Sha1.h, CryptRSA.h) over the 1.14d Storm's own Sha1 and CryptRSA.
#include "Sha1.h"
#include "CryptRSA.h"
#include "storm114/Storm114.h"

void Sha1::Initialize() {
    storm114::Sha1Initialize(m_context);
}

// 1.14d takes a 32-bit length; larger inputs go in pieces, which hashes the same bytes.
void Sha1::Append(const void *data, unsigned __int64 bytes) {
    const unsigned char *p = (const unsigned char *)data;
    while (bytes) {
        uint32_t chunk = bytes > 0x40000000u ? 0x40000000u : (uint32_t)bytes;
        storm114::Sha1Append(m_context, p, chunk);
        p += chunk;
        bytes -= chunk;
    }
}

void Sha1::Finalize(unsigned char *const digest) {
    storm114::Sha1Finalize(m_context, digest);
}

namespace Crypt {

RSA::RSA() {
    storm114::RsaNew(m_key);
}

RSA::~RSA() {
    storm114::RsaDelete(m_key);
}

void RSA::Prepare(const void *modulus, unsigned long modulussize, const void *exponent, unsigned long exponentsize) {
    storm114::RsaPrepare(m_key, modulus, (uint32_t)modulussize, exponent, (uint32_t)exponentsize);
}

bool RSA::Process(unsigned char *data, unsigned long bytes) {
    bool inrange = storm114::RsaCompareModulus(m_key, data, (uint32_t)bytes) < 0;
    storm114::RsaProcess(m_key, data, (uint32_t)bytes);
    return inrange;
}

} // namespace Crypt
