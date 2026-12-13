// Redivivus' own code, not recovered from any Blizzard binary.
//
// A writer for small version-0 MPQ archives, after the public format description: the crypt
// table from seed 0x00100001, the three name hashes and the key hash, encrypted hash and block
// tables, per-sector file encryption with the base-name key and the fix-key variant
// (key + position) ^ size, and sector-table files whose sectors are zlib streams (mask byte 2).
// The zlib streams come from a fixed-Huffman encoder of its own that codes runs as a literal plus
// distance-1 matches, so no compressor of the code under test produces the input. Locale and
// platform go into each hash entry. Everything here is the test's; nothing reads the game data.
#pragma once

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

namespace cmp4_mpq {

struct CryptTable {
    uint32_t a[0x500];
    CryptTable() {
        uint32_t nSeed = 0x00100001;
        for (uint32_t i = 0; i < 0x100; i++) {
            for (uint32_t j = 0, k = i; j < 5; j++, k += 0x100) {
                nSeed = (nSeed * 125 + 3) % 0x2AAAAB;
                const uint32_t nHigh = (nSeed & 0xFFFF) << 16;
                nSeed = (nSeed * 125 + 3) % 0x2AAAAB;
                a[k] = nHigh | (nSeed & 0xFFFF);
            }
        }
    }
};

inline const CryptTable & Table() {
    static CryptTable t;
    return t;
}

// Name hash of the given kind (0 table index, 1 and 2 the check values, 3 the key), upper-cased.
inline uint32_t NameHash(const char * sz, uint32_t nKind) {
    uint32_t nHash = 0x7FED7FED;
    uint32_t nSeed = 0xEEEEEEEE;
    for (; *sz; sz++) {
        uint32_t c = (uint8_t)*sz;
        if (c >= 'a' && c <= 'z') {
            c -= 0x20;
        }
        nHash = Table().a[nKind * 0x100 + c] ^ (nHash + nSeed);
        nSeed = c + nHash + nSeed + (nSeed << 5) + 3;
    }
    return nHash;
}

// Encrypts nBytes / 4 dwords in place; the remainder stays plain.
inline void Encrypt(uint8_t * p, uint32_t nBytes, uint32_t nKey) {
    uint32_t nSeed = 0xEEEEEEEE;
    for (uint32_t i = 0; i + 4 <= nBytes; i += 4) {
        uint32_t nPlain;
        memcpy(&nPlain, p + i, 4);
        nSeed += Table().a[0x400 + (nKey & 0xFF)];
        const uint32_t nCipher = nPlain ^ (nKey + nSeed);
        nKey = ((~nKey << 0x15) + 0x11111111) | (nKey >> 0x0B);
        nSeed = nPlain + nSeed + (nSeed << 5) + 3;
        memcpy(p + i, &nCipher, 4);
    }
}

inline void Put32(std::vector<uint8_t> & v, size_t nAt, uint32_t n) {
    memcpy(&v[nAt], &n, 4);
}

inline void Append32(std::vector<uint8_t> & v, uint32_t n) {
    v.resize(v.size() + 4);
    Put32(v, v.size() - 4, n);
}

inline void Append16(std::vector<uint8_t> & v, uint16_t n) {
    v.push_back((uint8_t)n);
    v.push_back((uint8_t)(n >> 8));
}

inline std::vector<uint8_t> Pattern(uint32_t nSize, uint32_t nSalt) {
    std::vector<uint8_t> v(nSize);
    for (uint32_t i = 0; i < nSize; i++) {
        v[i] = (uint8_t)(i * 31 + nSalt + (i >> 7));
    }
    return v;
}

// Runs of one byte value, 3 to 300 long: data the run encoder below packs well.
inline std::vector<uint8_t> Runs(uint32_t nSize, uint32_t nSalt) {
    std::vector<uint8_t> v;
    uint32_t nState = nSalt * 2654435761u + 1;
    while (v.size() < nSize) {
        nState = nState * 1103515245u + 12345u;
        const uint32_t nLen = 3 + (nState >> 16) % 298;
        const uint8_t nByte = (uint8_t)(nState >> 8);
        for (uint32_t i = 0; i < nLen && v.size() < nSize; i++) {
            v.push_back(nByte);
        }
    }
    return v;
}

// A zlib stream (RFC 1950) holding one fixed-Huffman deflate block (RFC 1951): each run is a
// literal followed by length/distance-1 matches.
class ZlibRunEncoder {
public:
    std::vector<uint8_t> Encode(const uint8_t * p, uint32_t n) {
        m_out.clear();
        m_bits = 0;
        m_count = 0;
        m_out.push_back(0x78);
        m_out.push_back(0x01);
        Bits(1, 1);  // BFINAL
        Bits(1, 2);  // BTYPE 01: fixed Huffman
        uint32_t i = 0;
        while (i < n) {
            const uint8_t c = p[i];
            Literal(c);
            uint32_t nRun = 1;
            while (i + nRun < n && p[i + nRun] == c) {
                nRun++;
            }
            uint32_t nLeft = nRun - 1;
            while (nLeft >= 3) {
                uint32_t nLen = nLeft >= 258 ? 258 : (nLeft > 10 ? 10 : nLeft);
                if (nLen == 258) {
                    Code(285 - 280 + 0xC0, 8);
                } else {
                    Code(nLen - 3 + 1, 7);  // codes 257..264, lengths 3..10, no extra bits
                }
                Code(0, 5);  // distance code 0: distance 1
                nLeft -= nLen;
            }
            while (nLeft--) {
                Literal(c);
            }
            i += nRun;
        }
        Code(0, 7);  // end of block (256)
        if (m_count) {
            m_out.push_back((uint8_t)m_bits);
        }
        uint32_t a = 1, b = 0;
        for (uint32_t k = 0; k < n; k++) {
            a = (a + p[k]) % 65521;
            b = (b + a) % 65521;
        }
        const uint32_t nAdler = (b << 16) | a;
        for (int s = 24; s >= 0; s -= 8) {
            m_out.push_back((uint8_t)(nAdler >> s));
        }
        return m_out;
    }

private:
    std::vector<uint8_t> m_out;
    uint32_t m_bits;
    uint32_t m_count;

    void Bit(uint32_t b) {
        m_bits |= (b & 1) << m_count;
        if (++m_count == 8) {
            m_out.push_back((uint8_t)m_bits);
            m_bits = 0;
            m_count = 0;
        }
    }
    void Bits(uint32_t v, uint32_t n) {
        for (uint32_t i = 0; i < n; i++) {
            Bit(v >> i);
        }
    }
    // Huffman codes go most significant bit first.
    void Code(uint32_t c, uint32_t nLen) {
        for (int i = (int)nLen - 1; i >= 0; i--) {
            Bit(c >> i);
        }
    }
    void Literal(uint8_t c) {
        if (c < 144) {
            Code(0x30 + c, 8);
        } else {
            Code(0x190 + (c - 144), 9);
        }
    }
};

const uint32_t kExists = 0x80000000;
const uint32_t kEncrypted = 0x00010000;
const uint32_t kFixKey = 0x00020000;
const uint32_t kCompress = 0x00000200;

struct Entry {
    std::string sName;
    std::vector<uint8_t> vData;      // the file's bytes (what a reader must return)
    uint32_t nFlags = kExists;
    uint16_t nLocale = 0;
    uint8_t nPlatform = 0;
    bool bDeleted = false;           // hash entry marked deleted (block index -2)
    uint32_t nPresent = 0;           // set (last entry only): how many stored bytes the archive keeps
};

inline Entry Make(const char * szName, const std::vector<uint8_t> & v, uint32_t nFlags = kExists) {
    Entry e;
    e.sName = szName;
    e.vData = v;
    e.nFlags = nFlags;
    return e;
}

inline uint32_t FileKey(const Entry & e, uint32_t nPos, uint32_t nSize) {
    // The key hashes the base name: after the last ':', then after the last '\'.
    const size_t nColon = e.sName.rfind(':');
    const std::string sTail = nColon == std::string::npos ? e.sName : e.sName.substr(nColon + 1);
    const size_t nSlash = sTail.rfind('\\');
    const std::string sBase = nSlash == std::string::npos ? sTail : sTail.substr(nSlash + 1);
    uint32_t nKey = NameHash(sBase.c_str(), 3);
    if (e.nFlags & kFixKey) {
        nKey = (nKey + nPos) ^ nSize;
    }
    return nKey;
}

// The bytes a file occupies in the archive: plain, or a sector table plus sectors, each sector a
// zlib stream behind mask byte 2 when that is shorter than the sector and raw otherwise.
inline std::vector<uint8_t> StoreFile(const Entry & e, uint32_t nSector, uint32_t nPos) {
    const uint32_t nSize = (uint32_t)e.vData.size();
    std::vector<uint8_t> vStored;
    std::vector<uint32_t> aStart;
    if (e.nFlags & kCompress) {
        const uint32_t nCount = (nSize + nSector - 1) / nSector;
        vStored.resize((nCount + 1) * 4);
        ZlibRunEncoder z;
        for (uint32_t s = 0; s < nCount; s++) {
            const uint32_t nLen = std::min(nSector, nSize - s * nSector);
            std::vector<uint8_t> vPacked = z.Encode(&e.vData[s * nSector], nLen);
            vPacked.insert(vPacked.begin(), 0x02);
            Put32(vStored, s * 4, (uint32_t)vStored.size());
            aStart.push_back((uint32_t)vStored.size());
            if (vPacked.size() < nLen) {
                vStored.insert(vStored.end(), vPacked.begin(), vPacked.end());
            } else {
                vStored.insert(vStored.end(), e.vData.begin() + s * nSector, e.vData.begin() + s * nSector + nLen);
            }
        }
        Put32(vStored, nCount * 4, (uint32_t)vStored.size());
        aStart.push_back((uint32_t)vStored.size());
        if (e.nFlags & kEncrypted) {
            const uint32_t nKey = FileKey(e, nPos, nSize);
            for (uint32_t s = 0; s + 1 < aStart.size(); s++) {
                Encrypt(&vStored[aStart[s]], aStart[s + 1] - aStart[s], nKey + s);
            }
            Encrypt(vStored.data(), (nCount + 1) * 4, nKey - 1);
        }
        return vStored;
    }
    vStored = e.vData;
    if (e.nFlags & kEncrypted) {
        const uint32_t nKey = FileKey(e, nPos, nSize);
        for (uint32_t s = 0; s * nSector < vStored.size(); s++) {
            const uint32_t nLen = (uint32_t)std::min<size_t>(nSector, vStored.size() - s * nSector);
            Encrypt(&vStored[s * nSector], nLen, nKey + s);
        }
    }
    return vStored;
}

// A version-0 archive: a 32-byte header, the files, the hash table, the block table, and then the
// one entry with nPresent set, cut short. File positions are relative to the header.
inline std::vector<uint8_t> BuildMpq(const std::vector<Entry> & vEntries, uint32_t nHashSize = 16, uint16_t nShift = 0) {
    const uint32_t nSector = 0x200u << nShift;
    const uint32_t nBlocks = (uint32_t)vEntries.size();
    std::vector<uint8_t> img(32, 0);
    std::vector<uint32_t> aBlock(nBlocks * 4, 0);
    std::vector<uint32_t> aHash(nHashSize * 4, 0xFFFFFFFF);
    size_t nTail = (size_t)-1;
    std::vector<uint8_t> vTail;
    for (uint32_t i = 0; i < nBlocks; i++) {
        const Entry & e = vEntries[i];
        if (e.nPresent) {
            nTail = i;
            continue;
        }
        const uint32_t nPos = (uint32_t)img.size();
        const std::vector<uint8_t> vStored = StoreFile(e, nSector, nPos);
        img.insert(img.end(), vStored.begin(), vStored.end());
        aBlock[i * 4 + 0] = nPos;
        aBlock[i * 4 + 1] = (uint32_t)vStored.size();
        aBlock[i * 4 + 2] = (uint32_t)e.vData.size();
        aBlock[i * 4 + 3] = e.nFlags;
    }
    const uint32_t nHashPos = (uint32_t)img.size();
    const uint32_t nBlockPos = nHashPos + nHashSize * 16;
    const uint32_t nTailPos = nBlockPos + nBlocks * 16;
    if (nTail != (size_t)-1) {
        const Entry & e = vEntries[nTail];
        vTail = StoreFile(e, nSector, nTailPos);
        aBlock[nTail * 4 + 0] = nTailPos;
        aBlock[nTail * 4 + 1] = (uint32_t)vTail.size();
        aBlock[nTail * 4 + 2] = (uint32_t)e.vData.size();
        aBlock[nTail * 4 + 3] = e.nFlags;
        vTail.resize(e.nPresent);
    }
    for (uint32_t i = 0; i < nBlocks; i++) {
        const Entry & e = vEntries[i];
        const char * sz = e.sName.c_str();
        uint32_t nSlot = NameHash(sz, 0) & (nHashSize - 1);
        while (aHash[nSlot * 4 + 3] != 0xFFFFFFFF) {
            nSlot = (nSlot + 1) & (nHashSize - 1);
        }
        aHash[nSlot * 4 + 0] = NameHash(sz, 1);
        aHash[nSlot * 4 + 1] = NameHash(sz, 2);
        aHash[nSlot * 4 + 2] = (uint32_t)e.nLocale | ((uint32_t)e.nPlatform << 16);
        aHash[nSlot * 4 + 3] = e.bDeleted ? 0xFFFFFFFE : i;
    }
    std::vector<uint8_t> vHash(nHashSize * 16), vBlock(nBlocks * 16);
    memcpy(vHash.data(), aHash.data(), vHash.size());
    if (!vBlock.empty()) {
        memcpy(vBlock.data(), aBlock.data(), vBlock.size());
    }
    Encrypt(vHash.data(), (uint32_t)vHash.size(), NameHash("(hash table)", 3));
    Encrypt(vBlock.data(), (uint32_t)vBlock.size(), NameHash("(block table)", 3));
    img.insert(img.end(), vHash.begin(), vHash.end());
    img.insert(img.end(), vBlock.begin(), vBlock.end());
    img.insert(img.end(), vTail.begin(), vTail.end());
    Put32(img, 0, 0x1A51504D);  // "MPQ\x1a"
    Put32(img, 4, 32);
    Put32(img, 8, (uint32_t)img.size());
    Put32(img, 12, (uint32_t)nShift << 16);  // format version 0
    Put32(img, 16, nHashPos);
    Put32(img, 20, nBlockPos);
    Put32(img, 24, nHashSize);
    Put32(img, 28, nBlocks);
    return img;
}

inline bool WriteFile(const std::string & sPath, const std::vector<uint8_t> & v) {
    FILE * f = fopen(sPath.c_str(), "wb");
    if (!f) {
        return false;
    }
    const bool bOk = fwrite(v.data(), 1, v.size(), f) == v.size();
    fclose(f);
    return bOk;
}

// A RIFF WAVE file: 'fmt ', an optional chunk to skip, then 'data'.
inline std::vector<uint8_t> Wave(uint16_t nChannels, uint32_t nRate, uint16_t nBits, const std::vector<uint8_t> & vPcm, bool bSkipChunk, bool bDataChunk = true) {
    std::vector<uint8_t> v;
    const uint16_t nAlign = (uint16_t)(nChannels * nBits / 8);
    Append32(v, 0x46464952);  // RIFF
    Append32(v, 0);
    Append32(v, 0x45564157);  // WAVE
    Append32(v, 0x20746d66);  // 'fmt '
    Append32(v, 16);
    Append16(v, 1);  // PCM
    Append16(v, nChannels);
    Append32(v, nRate);
    Append32(v, nRate * nAlign);
    Append16(v, nAlign);
    Append16(v, nBits);
    if (bSkipChunk) {
        Append32(v, 0x5453494c);  // LIST
        Append32(v, 6);
        for (int i = 0; i < 6; i++) {
            v.push_back((uint8_t)('a' + i));
        }
    }
    if (bDataChunk) {
        Append32(v, 0x61746164);  // data
        Append32(v, (uint32_t)vPcm.size());
        v.insert(v.end(), vPcm.begin(), vPcm.end());
    }
    Put32(v, 4, (uint32_t)v.size() - 8);
    return v;
}

}  // namespace cmp4_mpq
