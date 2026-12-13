// Round-trip test only. No game or game data are required.
#include "Source/Storm/3rdparty/PKWARE/implode.h"
#include "Source/Storm/3rdparty/PKWARE/explode.h"
#include <stdio.h>
#include <string.h>

namespace pk = Storm::_3rdparty::PKWARE;

struct Stream {
    const uint8_t* input;
    uint32_t left;
    uint8_t* output;
    uint32_t size;
    uint32_t capacity;
    uint32_t reads;
    uint32_t writes;
    uint32_t chunk;
    bool overflow;
};

static uint32_t read_block(void* p, uint32_t* bytes, void* arg) {
    Stream* s = (Stream*)arg;
    ++s->reads;
    uint32_t n = *bytes < s->left ? *bytes : s->left;
    if (n > s->chunk) {
        n = s->chunk;
    }
    memcpy(p, s->input, n);
    s->left -= n;
    s->input += n;
    return n;
}

static void write_block(void* p, uint32_t* bytes, void* arg) {
    Stream* s = (Stream*)arg;
    ++s->writes;
    if (*bytes > s->capacity - s->size) {
        s->overflow = true;
        return;
    }
    memcpy(s->output + s->size, p, *bytes);
    s->size += *bytes;
}

static TCmpStruct compressor;
static TDcmpStruct decoder;
static uint8_t plain[65536];
static uint8_t encoded[2 * sizeof(plain) + 2048];
static uint8_t decoded[sizeof(plain)];

static void generate(unsigned pattern) {
    uint32_t seed = 127;
    const char text[] = "Over the winter hills and all along the coast,\r\n";
    for (unsigned i = 0; i < sizeof(plain); ++i) {
        seed = seed * 1664525u + 1013904223u;
        switch (pattern) {
        case 0: plain[i] = (uint8_t)i; break;
        case 1: plain[i] = (uint8_t)(seed >> 24); break;
        case 2: plain[i] = (uint8_t)text[i % (sizeof(text) - 1)]; break;
        case 3: plain[i] = 0; break;
        case 4: plain[i] = (uint8_t)(i < 1024 || i % 113 == 0 ? seed >> 24 : plain[i - 1024]); break;
        case 5: plain[i] = (uint8_t)((i / 37) ^ (i >> 8)); break;
        }
    }
}

// Check the hash buckets independently. The implementation accumulates
// the bucket ends and fills the array backwards. Here, derive the starts
// and append the offsets in ascending input order.
static bool check_buckets() {
    const unsigned sizes[] = {1, 2, 7, 255, 256, 515, 516, 1024, 2048, 4096, 4612, 8192, 8707};
    const unsigned starts[] = {0, 1, 516, 4096};
    uint16_t counts[_countof(compressor.phash_to_index)];
    for (unsigned pattern = 0; pattern < 6; ++pattern) {
        generate(pattern);
        for (unsigned i = 0; i < _countof(starts); ++i) {
            const unsigned begin = starts[i];
            for (unsigned j = 0; j < _countof(sizes); ++j) {
                const unsigned n = sizes[j];
                const unsigned end = begin + n;
                // The last pair includes the byte at end.
                if (end >= sizeof(compressor.work_buff)) continue;

                memset(counts, 0, sizeof(counts));
                memset(&compressor, 0xA5, sizeof(compressor));
                memcpy(compressor.work_buff, plain, sizeof(compressor.work_buff));
                pk::implode::SortBuffer(&compressor, compressor.work_buff + begin, compressor.work_buff + end);
                if (compressor.phash_to_index_end != 0xA5A5 || compressor.phash_offs[n] != 0xA5A5 ||
                    memcmp(compressor.work_buff, plain, sizeof(compressor.work_buff))) {
                    return false;
                }
                for (unsigned k = begin; k < end; ++k) {
                    ++counts[4 * plain[k] + 5 * plain[k + 1]];
                }
                uint16_t first = 0;
                for (unsigned k = 0; k < _countof(counts); ++k) {
                    if (compressor.phash_to_index[k] != first) return false;
                    const uint16_t next = first + counts[k];
                    counts[k] = first;
                    first = next;
                }
                for (unsigned k = begin; k < end; ++k) {
                    unsigned hash = 4 * plain[k] + 5 * plain[k + 1];
                    if (compressor.phash_offs[counts[hash]++] != k) return false;
                }
            }
        }
    }
    return true;
}

// The writer finishes an empty stream before entering its match search.
// The decoder rejects initial reads of four bytes or less.
static bool check_headers(FILE* log) {
    for (unsigned mode = 0; mode < 2; ++mode) {
        for (unsigned dict = 1024; dict <= 4096; dict *= 2) {
            memset(&compressor, 0, sizeof(compressor));
            Stream stream = {plain, 0, encoded, 0, sizeof(encoded), 0, 0, 4096, false};
            if (pk::implode::implode(read_block, write_block, &compressor, &stream, &mode, &dict) != 0 ||
                stream.overflow || stream.size != 4 || stream.reads != 1 || stream.writes != 1 ||
                fwrite(encoded, 1, stream.size, log) != stream.size) {
                return false;
            }
        }
    }
    unsigned type = 0;
    unsigned dict = 512;
    Stream src = {plain, 0, encoded, 0, sizeof(encoded), 0, 0, 4096, false};
    if (pk::implode::implode(read_block, write_block, &compressor, &src, &type, &dict) != 1) {
        return false;
    }
    type = 2;
    dict = 4096;
    if (pk::implode::implode(read_block, write_block, &compressor, &src, &type, &dict) != 2 ||
        src.reads || src.writes) {
        return false;
    }

    const unsigned cases[][4] = {
        // Bytes supplied, compression mode, dictionary bits, expected status.
        {0, 0, 4, 3}, {1, 0, 4, 3}, {2, 0, 4, 3}, {3, 0, 4, 3}, {4, 0, 4, 3},
        {5, 0, 3, 1}, {5, 1, 7, 1}, {5, 2, 4, 2}, {5, 255, 6, 2}
    };
    for (unsigned j = 0; j < _countof(cases); ++j) {
        const unsigned* c = cases[j];
        const uint8_t header[5] = {(uint8_t)c[1], (uint8_t)c[2], 0, 0, 0};
        memset(&decoder, 0, sizeof(decoder));
        Stream input = {header, c[0], decoded, 0, sizeof(decoded), 0, 0, 4096, false};
        if (pk::explode::explode(read_block, write_block, &decoder, &input) != c[3] ||
            input.reads != 1 || input.writes != 0) {
            return false;
        }
    }
    return true;
}

// Test both private copies. The dictionary slide copies to a lower
// address and the two ranges can overlap by up to 0x204 bytes.
static bool check_windows() {
    static uint8_t input[0x2400];
    static uint8_t expected[sizeof(input)];
    static uint8_t actual[sizeof(input)];
    for (unsigned i = 0; i < sizeof(input); ++i) {
        input[i] = (uint8_t)(i * 197 + i / 31);
    }
    const uint8_t fills[] = {0, 1, 0x80, 0xFF};
    for (unsigned offset = 0; offset < 8; ++offset) {
        for (unsigned n = 0; n <= 256; ++n) {
            const unsigned size = 288;
            for (unsigned gap = 0; gap < 8; ++gap) {
                memcpy(expected, input, size);
                memmove(expected + offset, expected + offset + gap, n);
                memcpy(actual, input, size);
                uint32_t* dest = (uint32_t*)(actual + offset);
                uint32_t* src = (uint32_t*)(actual + offset + gap);
                pk::explode::lmemcpy(dest, src, n);
                if (memcmp(actual, expected, size)) return false;
                memcpy(actual, input, size);
                pk::implode::lmemcpy(dest, src, n);
                if (memcmp(actual, expected, size)) return false;
            }
            for (unsigned j = 0; j < _countof(fills); ++j) {
                memcpy(expected, input, size);
                memset(expected + offset, fills[j], n);
                memcpy(actual, input, size);
                pk::implode::lmemset((uint32_t*)(actual + offset), fills[j], n);
                if (memcmp(actual, expected, size)) return false;
            }
        }
    }
    memcpy(expected, input, sizeof(input));
    memmove(expected, expected + 0x1000, 0x1204);
    memcpy(actual, input, sizeof(input));
    pk::implode::lmemcpy((uint32_t*)actual, (uint32_t*)(actual + 0x1000), 0x1204);
    return !memcmp(actual, expected, sizeof(input));
}

// For every output entry the lowest index that covers it wins. Check
// this independently of the backward traversal in GenDecodeTabs.
static bool check_decode_tables() {
    uint8_t widths[256], bases[256], output[258];
    for (unsigned i = 0; i < 256; ++i) {
        widths[i] = (uint8_t)(1 + (i * 5) % 8);
        bases[i] = (uint8_t)(199 * i + 27);
    }
    for (unsigned count = 0; count <= 256; ++count) {
        memset(output, 0xCC, sizeof(output));
        pk::explode::GenDecodeTabs(count, widths, bases, (char*)output + 1);
        for (unsigned code = 0; code < 256; ++code) {
            uint8_t expected = 0xCC;
            for (unsigned j = 0; j < count; ++j) {
                if (code >= bases[j] && (code - bases[j]) % (1u << widths[j]) == 0) {
                    expected = (uint8_t)j;
                    break;
                }
            }
            if (output[code + 1] != expected) return false;
        }
        if (output[0] != 0xCC || output[257] != 0xCC) return false;
    }
    return true;
}

int main() {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    const unsigned sizes[] = {1, 2, 3, 4, 7, 8, 9, 15, 16, 63, 64, 127, 255, 256, 257, 512, 515,
                              516, 517, 1023, 1024, 1025, 1535, 1536, 2047, 2048, 2049, 3071, 3072,
                              4095, 4096, 4097, 4608, 8191, 8192, 8193, 16384, 32769, 65535};
    FILE* log = fopen("streams.bin", "wb");
    if (!log) return 1;
    if (!check_buckets()) {
        puts("compression bucket test failed");
        fclose(log);
        return 9;
    }
    if (!check_decode_tables()) {
        puts("decode table test failed");
        fclose(log);
        return 8;
    }
    if (!check_windows()) {
        puts("copy or fill test failed");
        fclose(log);
        return 7;
    }
    if (!check_headers(log)) {
        printf("empty stream or header test failed\n");
        fclose(log);
        return 6;
    }
    unsigned count = 0;
    for (unsigned pattern = 0; pattern < 6; ++pattern) {
        generate(pattern);
        for (unsigned mode = 0; mode <= 1; ++mode) {
            for (unsigned dict = 1024; dict <= 4096; dict *= 2) {
                for (unsigned j = 0; j < _countof(sizes); ++j) {
                    unsigned n = sizes[j];
                    unsigned chunk = j % 2 ? 71 : 4096;
                    memset(&compressor, 0, sizeof(compressor));
                    memset(&decoder, 0, sizeof(decoder));
                    Stream src = {plain, n, encoded, 0, sizeof(encoded), 0, 0, chunk, false};
                    Stream dst = {encoded, 0, decoded, 0, sizeof(decoded), 0, 0, chunk, false};
                    unsigned result = pk::implode::implode(read_block, write_block, &compressor, &src, &mode, &dict);
                    if (result || src.left || src.overflow) {
                        printf("encode failure %u %u %u %u %u %u\n", pattern, mode, dict, n, result, src.left);
                        return 2;
                    }
                    dst.left = src.size;
                    result = pk::explode::explode(read_block, write_block, &decoder, &dst);
                    if (result || dst.overflow || dst.size != n || memcmp(plain, decoded, n)) {
                        printf("decode failure %u %u %u %u %u %u %u\n", pattern, mode, dict, n, result, src.size, dst.size);
                        return 3;
                    }
                    const unsigned meta[] = {pattern, mode, dict, n, src.size, src.reads, src.writes, dst.reads, dst.writes};
                    if (fwrite(meta,sizeof(meta),1,log)!=1 || fwrite(encoded, 1, src.size, log) != src.size) return 4;
                    ++count;
                }
            }
        }
    }
    if (fclose(log)) return 5;
    printf("%u compression and decompression cases passed\n", count);
    return 0;
}
