#pragma once

namespace Signature
{

bool HasMagic(const unsigned char* data, unsigned size, unsigned modulusSize, unsigned& dataSize);
void Hash(const char* name, const unsigned char* data, unsigned size, unsigned char* const digest, unsigned splitOffset);
bool Verify(const char* name, const unsigned char* data, unsigned size, const unsigned char* modulus, unsigned modulusSize, const unsigned char* pubExponent, unsigned pubExponentSize, unsigned splitOffset);
bool Generate(const char* name, unsigned char* data, unsigned& size, const unsigned char* modulus, unsigned modulusSize, const unsigned char* privExponent, unsigned privExponentSize, const unsigned char* pubExponent, unsigned pubExponentSize);
bool GetHash(const char* name, unsigned char* data, unsigned& size, unsigned modulusSize, unsigned char* hashResult);

}
